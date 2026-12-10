#pragma once

#include <optional>
#include <vector>

#include "harmonyrl/key.hpp"

namespace harmonyrl {

/// Longest chord event in 8th notes.
inline constexpr int MAX_DURATION = 128;

/// An altered chord tone, in the order Python sorts their names ("#11" < "#5" < ... < "b9").
enum class Alteration {
	sharp11,
	sharp5,
	sharp9,
	flat13,
	flat5,
	flat9,
};

/// A chord with all its attributes, relative to the local key.
struct RawChord {
	/// Scale degree 1-7, or the degree an applied chord targets.
	int root;
	/// 5, 7, 9, 11, or 13.
	int type;
	int inversion = 0;
	/// Function degree of an applied chord (5 for V/, 7 for viio/), or 0.
	int applied = 0;
	std::optional<Mode> borrowed = {};
	/// Sorted, without repeats, like every list below.
	std::vector<int> adds = {};
	std::vector<int> omits = {};
	std::vector<Alteration> alterations = {};
	std::vector<int> suspensions = {};

	bool operator==(const RawChord&) const = default;
};

/// A chord held for `duration` 8th notes, or no chord when `chord` is empty.
struct ChordEvent {
	std::optional<RawChord> chord;
	int duration;

	bool operator==(const ChordEvent&) const = default;
};

} // namespace harmonyrl
