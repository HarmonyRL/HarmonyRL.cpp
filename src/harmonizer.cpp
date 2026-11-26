#include "harmonyrl/harmonyrl.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <expected>
#include <format>
#include <functional>
#include <iterator>
#include <random>
#include <span>
#include <utility>

#include "models/config.hpp"
#include "models/features.hpp"
#include "models/random.hpp"
#include "schema/validate.hpp"
#include "sheet_ops.hpp"

namespace harmonyrl {

namespace {

using Harmonization = std::vector<ChordEvent>;

template <class Options>
Result<GenerationConfig> resolve(GenerationConfig config, const Options& options) {
	if (options.temperature)
		config.temperature = *options.temperature;
	if (options.pool)
		config.pool = *options.pool;
	if (options.max_duplicates)
		config.max_duplicates = *options.max_duplicates;

	if (auto valid = detail::validate(config); !valid)
		return std::unexpected(valid.error());

	return config;
}

Result<void> check_candidates(int candidates) {
	if (candidates < 1 || candidates > MAX_CANDIDATES)
		return detail::invalid(std::format("candidates must be 1-{}, got {}", MAX_CANDIDATES, candidates));

	return {};
}

Result<void> check_chords(const Melody& melody, std::span<const ChordEvent> chords, bool restrict_no_chord) {
	auto total = 0;
	for (const auto& event : chords) {
		if (auto valid = detail::validate(event); !valid)
			return valid;

		total += event.duration;
	}

	if (total != melody.length)
		return detail::invalid(std::format("chords must cover the melody's {} 8th notes exactly", melody.length));

	if (auto targets = detail::prefix_targets(melody, chords, restrict_no_chord); !targets)
		return detail::invalid(std::format("chords the policy cannot follow: {}", targets.error().message));

	return {};
}

/// Results of `draw` until `candidates` differ or `max_duplicates` repeat earlier one.
template <class T, class Draw>
Result<std::vector<T>> distinct(Draw draw, int candidates, int max_duplicates) {
	std::vector<T> found;
	auto duplicates = 0;

	while (std::ssize(found) < candidates && duplicates < max_duplicates) {
		auto drawn = draw(candidates - static_cast<int>(found.size()));
		if (!drawn)
			return std::unexpected(drawn.error());

		for (auto& result : *drawn) {
			if (std::ranges::contains(found, result))
				duplicates++;
			else
				found.push_back(std::move(result));
		}
	}

	return found;
}

Harmonization
joined(std::span<const ChordEvent> before, std::span<const ChordEvent> middle, std::span<const ChordEvent> after) {
	Harmonization events(before.begin(), before.end());
	events.insert(events.end(), middle.begin(), middle.end());
	events.insert(events.end(), after.begin(), after.end());

	return events;
}

/// `count` drafts of the chords from `start` to `stop`, each picked from its own pool.
Result<std::vector<Harmonization>> refill(
	const models::ChordPolicy& policy, const Melody& melody, std::span<const ChordEvent> before,
	std::span<const ChordEvent> after, int start, int stop, int count, const GenerationConfig& config,
	std::mt19937_64 rng
) {
	const auto size = count * config.pool;
	const auto drafts = policy.generate(melody, before, size, {.temperature = config.temperature}, rng);
	if (!drafts)
		return std::unexpected(drafts.error());

	std::vector<Harmonization> middles;
	for (const auto& draft : *drafts)
		middles.push_back(detail::cut(draft, start, stop));

	std::vector<float> weights(middles.size(), 0.0f);

	// The policy reads left to right, so the chords after the bars weigh each draft instead.
	if (!after.empty()) {
		std::vector<Harmonization> unique;
		std::vector<std::size_t> index;

		for (const auto& middle : middles) {
			const auto found = std::ranges::find(unique, middle);
			index.push_back(static_cast<std::size_t>(std::distance(unique.begin(), found)));
			if (found == unique.end())
				unique.push_back(middle);
		}

		std::vector<Harmonization> with_after;
		std::vector<Harmonization> without_after;

		for (const auto& middle : unique) {
			with_after.push_back(joined(before, middle, after));
			without_after.push_back(joined(before, middle, {}));
		}

		const auto fit = policy.log_probs(melody, with_after);
		if (!fit)
			return std::unexpected(fit.error());

		const auto lead = policy.log_probs(melody, without_after);
		if (!lead)
			return std::unexpected(lead.error());

		for (std::size_t i = 0; i < middles.size(); i++)
			weights[i] = static_cast<float>((*fit)[index[i]] - (*lead)[index[i]]);
	}

	std::vector<Harmonization> picked;
	const auto pool = static_cast<std::size_t>(config.pool);

	for (std::size_t row = 0; row < static_cast<std::size_t>(count); row++) {
		const auto pick = detail::sample(std::span(weights).subspan(row * pool, pool), 1.0f, rng);
		picked.push_back(std::move(middles[row * pool + static_cast<std::size_t>(pick)]));
	}

	return picked;
}

/// Whether each of `results` sounds as `chords` do outside `start` to `stop`.
[[maybe_unused]] bool keeps_outside(
	const Melody& melody, std::span<const ChordEvent> chords, std::span<const Harmonization> results, int start,
	int stop
) {
	const auto kept = detail::sounding(melody, chords);

	return std::ranges::all_of(results, [&](const auto& events) {
		const auto sounding = detail::sounding(melody, events);
		return std::ranges::equal(sounding.begin(), sounding.begin() + start, kept.begin(), kept.begin() + start)
			&& std::ranges::equal(sounding.begin() + stop, sounding.end(), kept.begin() + stop, kept.end());
	});
}

/// Chords of `melody` with bars `low` to `high` filled again, in windows of at most `MAX_BARS` bars that start
/// `overlap` bars before the bars they fill.
Result<Harmonization> fill(
	const HarmonyRL& harmonyrl, const Melody& melody, const std::optional<Harmonization>& chords, int low, int high,
	int overlap, std::mt19937_64& draws, HarmonizeOptions options
) {
	const auto bar = melody.meter.bar_eighths();
	const auto count = detail::bar_count(melody);
	auto current = chords ? *chords : detail::unchosen(melody.length);
	const auto step = MAX_BARS - 2 * overlap;
	auto position = low;

	while (position < high) {
		const auto stop = std::min(high, position + step);
		const auto start = std::max(0, position - overlap);
		auto end = stop;
		if (stop == high && chords)
			end = std::min({count, high + overlap, start + MAX_BARS});

		const auto window_start = start * bar;
		const auto window_end = std::min(end * bar, melody.length);
		options.chords = detail::cut(current, window_start, window_end);
		options.bars = BarRange{position - start, stop - start};
		options.seed = draws();

		const auto drawn = harmonyrl.harmonize(detail::slice(melody, window_start, window_end), options);
		if (!drawn)
			return std::unexpected(drawn.error());

		current = detail::splice(current, window_start, window_end, drawn->front());
		position = stop;
	}

	return detail::merge_repeats(current, melody);
}

/// 1 harmonization of `sheet`, whole or only `bars`.
Result<LeadSheet> attempt(
	const HarmonyRL& harmonyrl, const LeadSheet& sheet, std::span<const int> counts,
	const std::optional<BarRange>& bars, int overlap, std::mt19937_64& draws, const HarmonizeOptions& options
) {
	std::vector<SheetPart> parts;
	auto first = 0;

	for (std::size_t i = 0; i < sheet.parts.size(); i++) {
		const auto& part = sheet.parts[i];
		const auto count = counts[i];
		const auto low = std::max(bars ? bars->start - first : 0, 0);
		const auto high = std::min(bars ? bars->stop - first : count, count);

		if (low >= high) {
			parts.push_back(part);
		} else {
			const auto chords = bars ? part.chords : std::nullopt;
			if (!chords && (low != 0 || high != count))
				return detail::invalid(
					std::format(
						"the part at bars {}-{} has no chords to keep, so it can only be filled whole", first,
						first + count - 1
					)
				);

			auto filled = fill(harmonyrl, part.melody, chords, low, high, overlap, draws, options);
			if (!filled)
				return std::unexpected(filled.error());

			parts.push_back({.melody = part.melody, .chords = std::move(*filled)});
		}

		first += count;
	}

	return LeadSheet{.parts = std::move(parts), .title = sheet.title};
}

} // namespace

Result<HarmonyRL> HarmonyRL::from_pretrained(const std::filesystem::path& directory) {
	auto policy = models::ChordPolicy::from_pretrained(directory);
	if (!policy)
		return std::unexpected(policy.error());

	const auto config = detail::read_generation_config(directory);
	if (!config)
		return std::unexpected(config.error());

	return HarmonyRL{std::move(*policy), *config};
}

HarmonyRL::HarmonyRL(models::ChordPolicy policy, GenerationConfig generation_config)
	: generation_config(generation_config), policy_(std::move(policy)) {}

Result<std::vector<Harmonization>> HarmonyRL::harmonize(const Melody& melody, const HarmonizeOptions& options) const {
	if (auto valid = detail::validate(melody); !valid)
		return std::unexpected(valid.error());

	const auto config = resolve(generation_config, options);
	if (!config)
		return std::unexpected(config.error());

	if (const auto bars = detail::bar_count(melody); bars > MAX_BARS)
		return detail::invalid(std::format("the melody has {} bars, more than {}", bars, MAX_BARS));
	if (auto valid = check_candidates(options.candidates); !valid)
		return std::unexpected(valid.error());

	std::mt19937_64 rng{options.seed ? *options.seed : std::random_device{}()};

	if (!options.chords) {
		const auto draw_whole = [&](int count) -> Result<std::vector<Harmonization>> {
			auto drafts = policy_.generate(melody, {}, count, {.temperature = config->temperature}, rng);
			if (!drafts)
				return std::unexpected(drafts.error());

			for (auto& draft : *drafts)
				draft = detail::merge_repeats(draft, melody);

			return drafts;
		};

		return distinct<Harmonization>(draw_whole, options.candidates, config->max_duplicates);
	}

	const auto& chords = *options.chords;
	if (auto valid = check_chords(melody, chords, policy_.config().restrict_no_chord); !valid)
		return std::unexpected(valid.error());

	const auto span = detail::bar_span(melody, options.bars);
	if (!span)
		return std::unexpected(span.error());

	const auto [start, stop] = *span;
	const auto before = detail::cut(chords, 0, start);
	const auto after = detail::cut(chords, stop, melody.length);

	const auto draw_bars = [&](int count) -> Result<std::vector<Harmonization>> {
		auto middles = refill(policy_, melody, before, after, start, stop, count, *config, rng);
		if (!middles)
			return std::unexpected(middles.error());

		for (auto& middle : *middles)
			middle = detail::merge_repeats(joined(before, middle, after), melody);

		return middles;
	};

	auto results = distinct<Harmonization>(draw_bars, options.candidates, config->max_duplicates);
	assert(!results || keeps_outside(melody, chords, *results, start, stop));

	return results;
}

Result<std::vector<LeadSheet>> HarmonyRL::harmonize_sheet(const LeadSheet& sheet, const SheetOptions& options) const {
	if (auto valid = detail::validate(sheet); !valid)
		return std::unexpected(valid.error());

	const auto config = resolve(generation_config, options);
	if (!config)
		return std::unexpected(config.error());

	if (auto valid = check_candidates(options.candidates); !valid)
		return std::unexpected(valid.error());
	if (options.overlap < 0 || options.overlap > MAX_OVERLAP)
		return detail::invalid(std::format("overlap must be 0-{}, got {}", MAX_OVERLAP, options.overlap));

	std::vector<int> counts;
	for (const auto& part : sheet.parts)
		counts.push_back(detail::bar_count(part.melody));

	if (options.bars)
		if (auto valid = detail::check_bars(*options.bars, std::ranges::fold_left(counts, 0, std::plus{})); !valid)
			return std::unexpected(valid.error());

	const HarmonizeOptions overrides{
		.temperature = options.temperature,
		.pool = options.pool,
		.max_duplicates = options.max_duplicates,
	};
	const auto seed = options.seed ? *options.seed : std::random_device{}();
	std::uint64_t attempts = 0;

	const auto draw = [&](int count) -> Result<std::vector<LeadSheet>> {
		std::vector<LeadSheet> drawn;

		for (auto i = 0; i < count; i++, attempts++) {
			std::mt19937_64 draws{detail::derive_seed(seed, attempts)};
			auto result = attempt(*this, sheet, counts, options.bars, options.overlap, draws, overrides);
			if (!result)
				return std::unexpected(result.error());

			drawn.push_back(std::move(*result));
		}

		return drawn;
	};

	return distinct<LeadSheet>(draw, options.candidates, config->max_duplicates);
}

} // namespace harmonyrl
