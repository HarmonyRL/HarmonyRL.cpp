#include "schema/validate.hpp"

#include <algorithm>
#include <format>
#include <functional>
#include <initializer_list>
#include <utility>
#include <vector>

namespace harmonyrl::detail {

std::unexpected<Error> invalid(std::string message) {
	return std::unexpected(Error{ErrorCode::invalid_argument, std::move(message)});
}

std::unexpected<Error> file_error(std::string message) {
	return std::unexpected(Error{ErrorCode::file, std::move(message)});
}

namespace {

template <class T>
bool sorted_without_repeats(const std::vector<T>& values) {
	return std::ranges::adjacent_find(values, std::ranges::greater_equal{}) == values.end();
}

bool drawn_from(const std::vector<int>& values, std::initializer_list<int> allowed) {
	return std::ranges::all_of(values, [&](int value) { return std::ranges::contains(allowed, value); });
}

Result<void> validate(const Note& note) {
	if (note.onset < 0)
		return invalid("onset must be non-negative");
	if (note.duration <= 0)
		return invalid("duration must be positive");
	if (note.pitch < 0 || note.pitch > 127)
		return invalid(std::format("pitch must be a MIDI number 0-127, got {}", note.pitch));
	return {};
}

} // namespace

Result<void> validate(const Meter& meter) {
	if (meter.beats_per_bar < 1)
		return invalid(std::format("beats_per_bar must be positive, got {}", meter.beats_per_bar));
	if (meter.beat_unit != 4 && meter.beat_unit != 8)
		return invalid(std::format("beat_unit must be 4 or 8, got {}", meter.beat_unit));
	return {};
}

Result<void> validate(const RawChord& chord) {
	if (chord.root < 1 || chord.root > 7)
		return invalid(std::format("root must be a scale degree 1-7, got {}", chord.root));
	if (!std::ranges::contains(std::initializer_list{5, 7, 9, 11, 13}, chord.type))
		return invalid(std::format("type must be one of 5, 7, 9, 11, 13, got {}", chord.type));

	const auto max_inversion = chord.type == 5 ? 2 : 3;
	if (chord.inversion < 0 || chord.inversion > max_inversion)
		return invalid(
			std::format("inversion must be 0-{} for type {}, got {}", max_inversion, chord.type, chord.inversion)
		);

	if (chord.applied < 0 || chord.applied > 7)
		return invalid(std::format("applied must be 0 or a scale degree 1-7, got {}", chord.applied));
	if (!drawn_from(chord.adds, {4, 6, 9}))
		return invalid("adds must be drawn from 4, 6, 9");
	if (!drawn_from(chord.omits, {3, 5}))
		return invalid("omits must be drawn from 3, 5");
	if (!drawn_from(chord.suspensions, {2, 4}))
		return invalid("suspensions must be drawn from 2, 4");

	if (!sorted_without_repeats(chord.adds) || !sorted_without_repeats(chord.omits)
		|| !sorted_without_repeats(chord.alterations) || !sorted_without_repeats(chord.suspensions))
		return invalid("adds, omits, alterations, and suspensions must be sorted without repeats");

	return {};
}

Result<void> validate(const ChordEvent& event) {
	if (event.duration < 1 || event.duration > MAX_DURATION)
		return invalid(std::format("duration must be 1-{}, got {}", MAX_DURATION, event.duration));
	if (event.chord)
		return validate(*event.chord);
	return {};
}

Result<void> validate(const Melody& melody) {
	if (auto meter = validate(melody.meter); !meter)
		return meter;
	if (melody.length < 1)
		return invalid(std::format("length must be positive, got {}", melody.length));
	if (melody.tempo && *melody.tempo < 1)
		return invalid(std::format("tempo must be positive, got {}", *melody.tempo));

	if (melody.keys.empty() || melody.keys.front().start != 0)
		return invalid("keys must start at position 0");
	for (const auto& span : melody.keys)
		if (span.key.tonic < 0 || span.key.tonic > 11)
			return invalid(std::format("tonic must be a pitch class in 0..11, got {}", span.key.tonic));

	const auto key_order =
		std::ranges::adjacent_find(melody.keys, [](const auto& a, const auto& b) { return a.start >= b.start; });
	if (key_order != melody.keys.end() || melody.keys.back().start >= melody.length)
		return invalid("key starts must increase within the melody");

	for (const auto& note : melody.notes)
		if (auto valid = validate(note); !valid)
			return valid;

	const auto overlap =
		std::ranges::adjacent_find(melody.notes, [](const auto& a, const auto& b) { return a.offset() > b.onset; });
	if (overlap != melody.notes.end())
		return invalid("notes must be sorted and must not overlap");
	if (!melody.notes.empty() && melody.notes.back().offset() > melody.length)
		return invalid(std::format("notes must end within length {}", melody.length));

	return {};
}

Result<void> validate(const SheetPart& part) {
	if (auto melody = validate(part.melody); !melody)
		return melody;

	const auto bar = part.melody.meter.bar_eighths();
	if (part.melody.length % bar != 0)
		return invalid(
			std::format("a part must last whole bars, got {} 8th notes in bars of {}", part.melody.length, bar)
		);

	if (!part.chords)
		return {};

	auto total = 0;
	for (const auto& event : *part.chords) {
		if (auto valid = validate(event); !valid)
			return valid;
		total += event.duration;
	}
	if (total != part.melody.length)
		return invalid(std::format("chords must cover the melody's {} 8th notes exactly", part.melody.length));

	return {};
}

Result<void> validate(const LeadSheet& sheet) {
	if (sheet.parts.empty())
		return invalid("a lead sheet needs at least 1 part");
	for (const auto& part : sheet.parts)
		if (auto valid = validate(part); !valid)
			return valid;
	return {};
}

Result<void> validate(const GenerationConfig& config) {
	if (!(config.temperature > 0))
		return invalid(std::format("temperature must be positive, got {}", config.temperature));
	if (config.pool < 1)
		return invalid(std::format("pool must be at least 1, got {}", config.pool));
	if (config.max_duplicates < 1)
		return invalid(std::format("max_duplicates must be at least 1, got {}", config.max_duplicates));

	return {};
}

} // namespace harmonyrl::detail
