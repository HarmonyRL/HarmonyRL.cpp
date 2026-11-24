#pragma once

#include <bitset>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/key.hpp"

namespace harmonyrl {

/// Bass pitch class and the pitch classes of a chord (0 = C).
struct ChordPitchClasses {
	int bass;
	std::bitset<12> pitch_classes;

	bool operator==(const ChordPitchClasses&) const = default;
};

/// Pitch classes of `chord` in `key`, stacked in 3rds as Hooktheory builds chords.
ChordPitchClasses chord_pitch_classes(const RawChord& chord, const Key& key);

} // namespace harmonyrl
