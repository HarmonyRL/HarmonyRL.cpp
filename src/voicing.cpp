#include "harmonyrl/render.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <expected>
#include <format>
#include <numeric>
#include <optional>
#include <utility>

#include "harmonyrl/pitch.hpp"
#include "validate.hpp"

namespace harmonyrl {

namespace {

constexpr int MELODY_PROGRAM = 0;
constexpr int CHORD_PROGRAM = 24;
constexpr int MELODY_VELOCITY = 90;
constexpr int CHORD_VELOCITY = 70;

/// Lowest MIDI note of an upper voice, C3, which keeps the upper voices clear of the bass.
constexpr int UPPER_FLOOR = 48;
/// Highest candidate note of an upper voice, B5.
constexpr int UPPER_CEILING = 83;

/// Lowest allowed lower note of 2 notes, by the interval up to the other in semitones; 0 for no limit.
constexpr std::array<int, 17> LOW_LIMITS{0, 52, 51, 48, 46, 46, 46, 34, 43, 42, 41, 41, 0, 40, 39, 36, 34};

bool within_limits(std::span<const int> notes) {
	// Pairs in voice order, not pitch order.
	for (std::size_t i = 0; i < notes.size(); i++)
		for (auto j = i + 1; j < notes.size(); j++) {
			const auto interval = notes[j] - notes[i];
			if (interval >= 0 && interval < std::ssize(LOW_LIMITS) && notes[i] < LOW_LIMITS[interval])
				return false;
		}

	return true;
}

std::vector<int> voice(int bass, const std::vector<int>& uppers) {
	std::vector<int> notes;
	notes.reserve(uppers.size() + 1);
	notes.push_back(bass);

	std::optional<std::pair<int, std::vector<int>>> best;

	const auto place = [&](this const auto& self, std::size_t index) -> void {
		if (index == uppers.size()) {
			if (!within_limits(notes))
				return;

			std::pair candidate{std::accumulate(notes.begin() + 1, notes.end(), 0), notes};
			if (!best || candidate < *best)
				best = std::move(candidate);

			return;
		}

		for (auto pitch = UPPER_FLOOR + uppers[index]; pitch <= UPPER_CEILING; pitch += 12) {
			notes.push_back(pitch);
			self(index + 1);
			notes.pop_back();
		}
	};

	place(0);
	assert(best);
	return best->second;
}

std::vector<int> voice_chord(const ChordPitchClasses& chord) {
	std::vector<int> uppers;

	for (auto pc = 0; pc < 12; pc++)
		if (chord.pitch_classes[pc] && pc != chord.bass)
			uppers.push_back(pc);

	if (chord.bass > 4)
		return voice(chord.bass + 24, uppers);

	// A bass of C to E sits an octave up unless the lower one lets the upper voices sit lower.
	auto high = voice(chord.bass + 36, uppers);
	auto low = voice(chord.bass + 24, uppers);
	const auto uppers_sum = [](const std::vector<int>& notes) {
		return std::accumulate(notes.begin() + 1, notes.end(), 0);
	};

	return uppers_sum(low) < uppers_sum(high) ? low : high;
}

} // namespace

std::vector<VoicedNote> melody_notes(const Melody& melody) {
	std::vector<VoicedNote> notes;

	for (const auto& note : melody.notes)
		notes.push_back({note.onset, note.duration, note.pitch, MELODY_PROGRAM, MELODY_VELOCITY});

	return notes;
}

Result<std::vector<VoicedNote>> chord_notes(const Melody& melody, std::span<const ChordEvent> events) {
	if (auto valid = detail::validate(melody); !valid)
		return std::unexpected(std::move(valid).error());

	auto total = 0;
	for (const auto& event : events) {
		if (auto valid = detail::validate(event); !valid)
			return std::unexpected(std::move(valid).error());

		total += event.duration;
	}

	if (total != melody.length)
		return detail::invalid(std::format("event durations sum to {}, melody length is {}", total, melody.length));

	std::vector<VoicedNote> notes;
	auto position = 0;

	for (const auto& event : events) {
		if (event.chord)
			for (auto pitch : voice_chord(chord_pitch_classes(*event.chord, melody.key_at(position))))
				notes.push_back({position, event.duration, pitch, CHORD_PROGRAM, CHORD_VELOCITY});

		position += event.duration;
	}

	return notes;
}

} // namespace harmonyrl
