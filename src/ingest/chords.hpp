#pragma once

#include <bitset>
#include <optional>
#include <string_view>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/key.hpp"

namespace harmonyrl::detail {

/// A chord of the vocabulary, and whether it sounds the chord symbol it stands for exactly.
struct SymbolChord {
	RawChord chord;
	bool exact;
};

/// The chord of the vocabulary closest to `intervals` above `root` over `bass`, as pitch classes, in `key`, spelled
/// `root_name` over `bass_name` if one is.
SymbolChord chord_from_sound(
	int root, int bass, std::bitset<12> intervals, const Key& key, std::string_view root_name,
	std::optional<std::string_view> bass_name
);

} // namespace harmonyrl::detail
