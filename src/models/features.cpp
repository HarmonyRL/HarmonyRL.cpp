#include "models/features.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>

#include <nlohmann/json.hpp>

#include "harmonyrl/fraction.hpp"
#include "schema/pitch_class.hpp"
#include "schema/validate.hpp"

namespace harmonyrl::detail {

namespace {

constexpr int BAR_POSITIONS = 24;
constexpr int MAX_BEATS_PER_BAR = 16;
constexpr int TEMPO_BUCKETS = 16;

std::int64_t tempo_bucket(int tempo, int beat_unit) {
	const auto eighths_per_minute = tempo * (beat_unit == 8 ? 3.0 : 2.0);
	const auto bucket = static_cast<int>(std::nearbyint(4 * std::log2(eighths_per_minute / 64)));

	return std::clamp(bucket, 0, TEMPO_BUCKETS - 1);
}
} // namespace

MelodyFeatures melody_features(const Melody& melody) {
	const auto length = static_cast<std::size_t>(melody.length);
	const auto& meter = melody.meter;

	MelodyFeatures features{
		.pitch_classes = std::vector<float>(length * 12),
		.onset = std::vector<std::int64_t>(length),
		.octave = std::vector<std::int64_t>(length),
		.bar_position = std::vector<std::int64_t>(length),
		.beat_strength = std::vector<std::int64_t>(length),
		.mode = std::vector<std::int64_t>(length),
		.key_start = std::vector<std::int64_t>(length),
		.beats_per_bar = std::min(meter.beats_per_bar, MAX_BEATS_PER_BAR),
		.beat_unit = meter.beat_unit == 4 ? 0 : 1,
		.section = melody.section ? static_cast<std::int64_t>(*melody.section) + 1 : 0,
		.tempo = melody.tempo ? tempo_bucket(*melody.tempo, meter.beat_unit) + 1 : 0,
	};

	for (int frame = 0; frame < melody.length; frame++) {
		features.bar_position[frame] = std::min(frame % meter.bar_eighths(), BAR_POSITIONS - 1);
		features.beat_strength[frame] = meter.beat_strength(frame);
		features.mode[frame] = static_cast<std::int64_t>(melody.key_at(frame).mode);
	}

	for (const auto& span : melody.keys)
		features.key_start[span.start] = 1;

	std::vector<float> longest(length);
	for (const auto& note : melody.notes) {
		features.onset[note.onset.floor()] = 1;

		for (auto frame = note.onset.floor(); frame < note.offset().ceil(); frame++) {
			const auto overlap = std::min(note.offset(), Fraction{frame + 1}) - std::max(note.onset, Fraction{frame});
			const auto amount = static_cast<float>(overlap.to_double());
			const auto pitch_class = detail::pitch_class(note.pitch - melody.key_at(frame).tonic);
			features.pitch_classes[frame * 12 + pitch_class] += amount;

			if (amount > longest[frame]) {
				longest[frame] = amount;
				features.octave[frame] = note.pitch / 12 + 1;
			}
		}
	}

	return features;
}

Result<EventTargets> prefix_targets(const Melody& melody, std::span<const ChordEvent> events, bool restrict_no_chord) {
	EventTargets targets;
	for (std::size_t h = 0; h < HEAD_COUNT; h++)
		targets.masks[h].assign(events.size() * head_size(static_cast<Head>(h)), true);

	const auto limit = no_chord_limit(melody);
	auto start = 0;
	auto previous_no_chord = false;

	for (std::size_t i = 0; i < events.size(); i++) {
		if (start >= melody.length)
			return invalid(
				std::format("event {} starts at {}, not within the melody's {} 8th notes", i, start, melody.length)
			);

		std::optional<int> no_chord_room;
		if (restrict_no_chord)
			no_chord_room = i == 0 ? limit : 0;

		const auto values = values_of(events[i]);
		for (std::size_t h = 0; h < HEAD_COUNT; h++) {
			if (values[h] == IGNORE)
				continue;

			const auto head = static_cast<Head>(h);
			const auto mask = allowed(head, values, previous_no_chord, melody.length - start, no_chord_room);

			if (!mask[values[h]]) {
				const auto value = head_values_json()[head_name(head)][values[h]].dump();
				return invalid(std::format("event {} has masked {} {}", i, head_name(head), value));
			}

			std::ranges::copy(mask, targets.masks[h].begin() + i * mask.size());
		}

		targets.starts.push_back(start);
		targets.values.push_back(values);

		previous_no_chord = !events[i].chord;
		start += events[i].duration;
	}

	return targets;
}

} // namespace harmonyrl::detail
