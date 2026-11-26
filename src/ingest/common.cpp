#include "harmonyrl/ingest.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <format>
#include <utility>

#include "schema/pitch_class.hpp"
#include "schema/validate.hpp"

namespace harmonyrl {

namespace {

constexpr std::int64_t SNAP_STEPS = 48;

int scale_score(const std::array<int, 12>& counts, int tonic, Mode mode) {
	const auto steps = scale(mode);
	auto score = 0;

	for (auto pc = 0; pc < 12; pc++)
		if (std::ranges::contains(steps, detail::pitch_class(pc - tonic)))
			score += counts[pc];

	return score;
}

} // namespace

Fraction snap(Fraction value) {
	const auto scaled = Fraction{value.numerator() * SNAP_STEPS, value.denominator()};
	auto steps = scaled.floor();
	const auto rest = scaled - Fraction{steps};

	if (rest > Fraction{1, 2} || (rest == Fraction{1, 2} && steps % 2 != 0))
		steps++;

	return {steps, SNAP_STEPS};
}

Result<Meter> meter_from_ratio(int numerator, int denominator) {
	Meter meter;

	if (denominator == 1 || denominator == 2 || denominator == 4)
		meter = {numerator * (4 / denominator), 4};
	else if (denominator == 8)
		meter = {numerator, 8};
	else if (denominator == 16 && numerator % 2 == 0)
		meter = {numerator / 2, 8};
	else
		return detail::invalid(std::format("unsupported time signature {}/{}", numerator, denominator));

	if (auto valid = detail::validate(meter); !valid)
		return std::unexpected(std::move(valid).error());
	return meter;
}

int beat_tempo_from_quarter(double quarter_bpm, const Meter& meter) {
	const auto bpm = meter.beat_unit == 8 ? quarter_bpm * 2 / 3 : quarter_bpm;
	return std::max(1, static_cast<int>(std::nearbyint(bpm)));
}

Result<Melody>
build_melody(std::vector<Note> notes, Meter meter, std::vector<KeySpan> keys, int length, std::optional<int> tempo) {
	std::ranges::stable_sort(notes, [](const Note& a, const Note& b) {
		return std::pair{a.onset, -a.pitch} < std::pair{b.onset, -b.pitch};
	});

	std::vector<Note> cleaned;
	for (const auto& note : notes) {
		if (!cleaned.empty() && note.onset < cleaned.back().offset()) {
			if (note.pitch <= cleaned.back().pitch)
				continue;

			cleaned.back().duration = note.onset - cleaned.back().onset;
		}

		cleaned.push_back(note);
	}

	Melody melody{
		.notes = std::move(cleaned),
		.meter = meter,
		.keys = std::move(keys),
		.section = std::nullopt,
		.tempo = tempo,
		.length = length,
	};

	if (auto valid = detail::validate(melody); !valid)
		return std::unexpected(std::move(valid).error());

	return melody;
}

Key estimate_key(std::span<const Note> notes, std::optional<int> signature_tonic) {
	const Key fallback{signature_tonic.value_or(0), Mode::major};
	if (notes.empty())
		return fallback;

	std::array<int, 12> counts{};
	for (const auto& note : notes)
		counts[detail::pitch_class(note.pitch)]++;

	std::vector<Key> candidates;
	if (signature_tonic)
		candidates = {{*signature_tonic, Mode::major}, {detail::pitch_class(*signature_tonic + 9), Mode::minor}};
	else
		for (auto tonic = 0; tonic < 12; tonic++)
			candidates.insert(candidates.end(), {{tonic, Mode::major}, {tonic, Mode::minor}});

	// The first of the best, with the lower tonic winning a tie in score.
	auto chosen = fallback;
	std::optional<std::pair<int, int>> best;

	for (const auto& key : candidates) {
		const std::pair candidate{scale_score(counts, key.tonic, key.mode), -key.tonic};
		if (!best || candidate > *best) {
			best = candidate;
			chosen = key;
		}
	}

	return chosen;
}

} // namespace harmonyrl
