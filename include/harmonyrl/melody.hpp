#pragma once

#include <optional>
#include <vector>

#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/meter.hpp"

namespace harmonyrl {

/// A melody note with times in 8th notes and a MIDI pitch.
struct Note {
	Fraction onset;
	Fraction duration;
	int pitch;

	/// End of the note in 8th notes.
	Fraction offset() const { return onset + duration; }

	bool operator==(const Note&) const = default;
};

/// Song section of a melody.
enum class Section {
	intro,
	verse,
	pre_chorus,
	chorus,
	bridge,
	instrumental,
	outro,
};

/// A monophonic melody, timed in 8th notes from a barline at 0, with what a model reads besides.
struct Melody {
	/// Sorted and not overlapping.
	std::vector<Note> notes;
	Meter meter;
	/// The 1st starts at 0, the rest in increasing order.
	std::vector<KeySpan> keys;
	std::optional<Section> section;
	/// Beats per minute.
	std::optional<int> tempo;
	/// Length in 8th notes.
	int length;

	/// Key in effect at `position` 8th notes.
	Key key_at(Fraction position) const;

	bool operator==(const Melody&) const = default;
};

} // namespace harmonyrl
