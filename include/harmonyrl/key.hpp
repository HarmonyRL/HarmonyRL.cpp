#pragma once

#include <array>

namespace harmonyrl {

/// Scale of a key or of a borrowed chord.
enum class Mode {
	major,
	minor,
	dorian,
	phrygian,
	lydian,
	mixolydian,
	locrian,
	harmonic_minor,
	phrygian_dominant,
};

/// 7 semitone offsets of `mode` from its tonic.
std::array<int, 7> scale(Mode mode);

/// A tonic pitch class (0 = C) and a mode.
struct Key {
	int tonic;
	Mode mode;

	bool operator==(const Key&) const = default;
};

/// A key that holds from `start` 8th notes until the next span begins.
struct KeySpan {
	int start;
	Key key;

	bool operator==(const KeySpan&) const = default;
};

} // namespace harmonyrl
