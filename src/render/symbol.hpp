#pragma once

#include <array>
#include <bitset>
#include <string>
#include <vector>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/key.hpp"

namespace harmonyrl::detail {

/// How a chord is named above its root: a kind, then the tones altered or added to it, in the order they are written.
struct SuffixPlan {
	std::string kind;
	std::vector<std::string> modifications;
};

/// Sharps, or flats when negative, in the key signature of `key`.
int key_sharps(const Key& key);

/// Name of each pitch class, spelled from the scale of `key` and then by the direction of its signature.
std::array<std::string, 12> pitch_names(const Key& key);

/// The key whose scale spells `chord`: its borrowed mode, or the major key of the degree an applied chord targets.
Key spelling_key(const RawChord& chord, const Key& key);

/// Pitch class of the root of a valid `chord` in `key`.
int root_pitch_class(const RawChord& chord, const Key& key);

/// The kind and modifications of a chord with tones `intervals` semitones above its root.
SuffixPlan suffix_plan(const std::bitset<12>& intervals);

} // namespace harmonyrl::detail
