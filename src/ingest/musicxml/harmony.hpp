#pragma once

#include <bitset>
#include <optional>
#include <string>
#include <vector>

#include <mx/api/Diagnostics.h>
#include <mx/api/PartData.h>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"

namespace harmonyrl::detail::musicxml {

/// What a chord symbol sounds: the pitch classes of its root and bass, and its tones above the root.
struct ChordSound {
	int root;
	int bass;
	std::bitset<12> intervals;
	/// How the root and, if the symbol names one, the bass are spelled.
	std::string root_name;
	std::optional<std::string> bass_name;
};

/// A chord symbol at the 8th note it starts on, a no-chord symbol when `sound` is empty.
struct ChordSymbol {
	int at;
	std::optional<ChordSound> sound;
};

/// The chord events of 1 part, none when no chord symbol sounds in it, and where its approximated symbols start.
struct PartChords {
	std::optional<std::vector<ChordEvent>> events;
	std::vector<int> inexact;
};

/// A file error when mx has read a chord symbol as another, which it does for an unknown kind or degree.
Result<void> check_chord_symbols(const mx::api::Diagnostics& diagnostics);

/// The chord symbols of `part` in time order, the last of several on 1 8th note winning.
Result<std::vector<ChordSymbol>> chord_symbols(
	const mx::api::PartData& part, const std::vector<Fraction>& starts, Fraction pickup, int ticks_per_quarter
);

/// Chord events from `start` to `end`, the symbol sounding at `start` carried over.
PartChords part_chords(const std::vector<ChordSymbol>& symbols, int start, int end, const Key& key);

} // namespace harmonyrl::detail::musicxml
