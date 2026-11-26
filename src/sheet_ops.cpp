#include "sheet_ops.hpp"

#include <algorithm>
#include <expected>
#include <format>

#include "harmonyrl/fraction.hpp"
#include "schema/validate.hpp"

namespace harmonyrl::detail {

std::vector<ChordEvent> merge_repeats(std::span<const ChordEvent> events, const Melody& melody) {
	const auto bar = melody.meter.bar_eighths();
	std::vector<ChordEvent> merged;
	auto start = 0;
	auto position = 0;

	for (const auto& event : events) {
		if (!merged.empty() && event.chord && event.chord == merged.back().chord && position % bar != 0
			&& melody.key_at(position) == melody.key_at(start)
			&& merged.back().duration + event.duration <= MAX_DURATION)
			merged.back().duration += event.duration;
		else {
			merged.push_back(event);
			start = position;
		}

		position += event.duration;
	}

	return merged;
}

std::vector<ChordEvent> cut(std::span<const ChordEvent> events, int start, int end) {
	std::vector<ChordEvent> result;
	auto position = 0;

	for (const auto& event : events) {
		const auto low = std::max(position, start);
		const auto high = std::min(position + event.duration, end);
		if (low < high)
			result.push_back({event.chord, high - low});

		position += event.duration;
	}

	return result;
}

std::vector<ChordEvent>
splice(std::span<const ChordEvent> events, int start, int end, std::span<const ChordEvent> middle) {
	std::vector<int> onsets{0};
	for (const auto& event : events)
		onsets.push_back(onsets.back() + event.duration);

	auto pieces = cut(events, 0, start);
	pieces.insert(pieces.end(), middle.begin(), middle.end());
	const auto after = cut(events, end, onsets.back());
	pieces.insert(pieces.end(), after.begin(), after.end());

	std::vector<ChordEvent> spliced;
	auto position = 0;

	for (const auto& event : pieces) {
		const auto at_edge = position == start || position == end;
		if (!spliced.empty() && at_edge && !std::ranges::contains(onsets, position)
			&& event.chord == spliced.back().chord && spliced.back().duration + event.duration <= MAX_DURATION)
			spliced.back().duration += event.duration;
		else
			spliced.push_back(event);

		position += event.duration;
	}

	return spliced;
}

Melody slice(const Melody& melody, int start, int end) {
	const Fraction low{start};
	const Fraction high{end};
	Melody sliced{
		.notes = {},
		.meter = melody.meter,
		.keys = {{0, melody.key_at(start)}},
		.section = melody.section,
		.tempo = melody.tempo,
		.length = end - start,
	};

	for (const auto& note : melody.notes) {
		if (note.onset >= high || note.offset() <= low)
			continue;

		const auto onset = std::max(note.onset, low);
		sliced.notes.push_back({onset - low, std::min(note.offset(), high) - onset, note.pitch});
	}

	for (const auto& span : melody.keys)
		if (start < span.start && span.start < end)
			sliced.keys.push_back({span.start - start, span.key});

	return sliced;
}

int bar_count(const Melody& melody) {
	const auto bar = melody.meter.bar_eighths();
	return (melody.length + bar - 1) / bar;
}

Result<void> check_bars(const BarRange& bars, int count) {
	if (bars.start < 0 || bars.start >= bars.stop || bars.stop > count)
		return invalid(
			std::format("bars must be a nonempty range within 0..{}, got {}..{}", count, bars.start, bars.stop)
		);

	return {};
}

Result<std::pair<int, int>> bar_span(const Melody& melody, const std::optional<BarRange>& bars) {
	if (!bars)
		return std::pair{0, melody.length};

	if (auto valid = check_bars(*bars, bar_count(melody)); !valid)
		return std::unexpected(valid.error());

	const auto bar = melody.meter.bar_eighths();
	return std::pair{bars->start * bar, std::min(bars->stop * bar, melody.length)};
}

std::vector<ChordEvent> unchosen(int length) {
	std::vector<ChordEvent> events;

	for (auto start = 0; start < length; start += MAX_DURATION)
		events.push_back({RawChord{.root = 1, .type = 5}, std::min(MAX_DURATION, length - start)});

	return events;
}

std::vector<std::optional<ChordPitchClasses>> sounding(const Melody& melody, std::span<const ChordEvent> events) {
	std::vector<std::optional<ChordPitchClasses>> result;
	auto position = 0;

	for (const auto& event : events) {
		std::optional<ChordPitchClasses> value;
		if (event.chord)
			value = chord_pitch_classes(*event.chord, melody.key_at(position));

		result.insert(result.end(), event.duration, value);
		position += event.duration;
	}

	return result;
}

} // namespace harmonyrl::detail
