#include "harmonyrl/ingest.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <utility>

#include "schema/pitch_class.hpp"
#include "schema/validate.hpp"

namespace harmonyrl {

namespace {

constexpr std::int64_t SNAP_STEPS = 48;

/// Krumhansl and Kessler's ratings of how well each pitch class above the tonic fits a major and a minor key.
constexpr std::array<double, 12> MAJOR_PROFILE{6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
constexpr std::array<double, 12> MINOR_PROFILE{6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};

/// Correlation of the time spent on each pitch class with the profile of `key`.
double key_fit(const std::array<double, 12>& durations, const Key& key) {
	const auto& profile = key.mode == Mode::major ? MAJOR_PROFILE : MINOR_PROFILE;
	std::array<double, 12> ratings;

	for (auto pc = 0; pc < 12; pc++)
		ratings[pc] = profile[detail::pitch_class(pc - key.tonic)];

	const auto mean = [](const std::array<double, 12>& values) {
		return std::ranges::fold_left(values, 0.0, std::plus{}) / 12;
	};
	const auto x_mean = mean(durations);
	const auto y_mean = mean(ratings);

	auto xy = 0.0;
	auto xx = 0.0;
	auto yy = 0.0;

	for (auto pc = 0; pc < 12; pc++) {
		xy += (durations[pc] - x_mean) * (ratings[pc] - y_mean);
		xx += (durations[pc] - x_mean) * (durations[pc] - x_mean);
		yy += (ratings[pc] - y_mean) * (ratings[pc] - y_mean);
	}

	return xx == 0 ? 0 : xy / std::sqrt(xx * yy);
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

	std::array<double, 12> durations{};
	for (const auto& note : notes)
		durations[detail::pitch_class(note.pitch)] += note.duration.to_double();

	std::vector<Key> candidates;
	if (signature_tonic)
		candidates = {{*signature_tonic, Mode::major}, {detail::pitch_class(*signature_tonic + 9), Mode::minor}};
	else
		for (auto tonic = 0; tonic < 12; tonic++)
			candidates.insert(candidates.end(), {{tonic, Mode::major}, {tonic, Mode::minor}});

	return *std::ranges::max_element(candidates, std::less{}, [&](const Key& key) { return key_fit(durations, key); });
}

} // namespace harmonyrl
