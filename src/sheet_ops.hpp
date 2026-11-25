#pragma once

#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/harmonyrl.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/pitch.hpp"

namespace harmonyrl::detail {

/// `events` of `melody` with each chord repeated inside a bar held instead of struck again.
std::vector<ChordEvent> merge_repeats(std::span<const ChordEvent> events, const Melody& melody);

/// The part of `events` from `start` to `end` 8th notes, events cut at both ends.
std::vector<ChordEvent> cut(std::span<const ChordEvent> events, int start, int end);

/// `events` with `start` to `end` replaced by `middle`, a chord cut at an edge held again.
std::vector<ChordEvent>
splice(std::span<const ChordEvent> events, int start, int end, std::span<const ChordEvent> middle);

/// The part of `melody` from `start` to `end` 8th notes, notes cut at both ends.
Melody slice(const Melody& melody, int start, int end);

/// Bars of `melody`, counting a partial last bar.
int bar_count(const Melody& melody);

/// Fails unless `bars` is a nonempty range within `count` bars.
Result<void> check_bars(const BarRange& bars, int count);

/// 8th notes from the start of `bars` to their end, all of `melody` if not given.
Result<std::pair<int, int>> bar_span(const Melody& melody, const std::optional<BarRange>& bars);

/// Stand-ins for `length` 8th notes of chords not chosen yet, refilled before they could sound.
std::vector<ChordEvent> unchosen(int length);

/// What sounds in each 8th note of `events`, nothing where there is no chord.
std::vector<std::optional<ChordPitchClasses>> sounding(const Melody& melody, std::span<const ChordEvent> events);

} // namespace harmonyrl::detail
