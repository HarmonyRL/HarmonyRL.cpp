#pragma once

#include <bitset>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/key.hpp"

namespace harmonyrl::detail {

/// A chord of the vocabulary, and whether it sounds the chord symbol it stands for exactly.
struct SymbolChord {
	RawChord chord;
	bool exact;
};

/// The chord of the vocabulary closest to `intervals` above `root` over `bass`, as pitch classes, in `key`.
SymbolChord chord_from_sound(int root, int bass, std::bitset<12> intervals, const Key& key);

} // namespace harmonyrl::detail
