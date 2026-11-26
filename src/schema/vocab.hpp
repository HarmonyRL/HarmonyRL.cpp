#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/melody.hpp"

namespace harmonyrl::detail {

/// Output heads of the policy, in the order it predicts them.
enum class Head {
	root,
	applied,
	borrowed,
	type,
	suspensions,
	adds,
	omits,
	alterations,
	inversion,
	duration,
};

inline constexpr std::size_t HEAD_COUNT = 10;

/// Stands for a head that is not predicted, as the graphs read it.
inline constexpr std::int64_t IGNORE = -100;

/// Value index of each head for 1 chord event, or IGNORE.
using ChordValues = std::array<std::int64_t, HEAD_COUNT>;

/// Name of `head` in config.json and in error messages.
const char* head_name(Head head);

/// Number of values `head` can take.
int head_size(Head head);

/// Value indices of a valid `event`. A no-chord event has IGNORE for every chord head.
ChordValues values_of(const ChordEvent& event);

/// The event that `values` stand for.
ChordEvent event_of(const ChordValues& values);

/// Mask over the values of `head`, given the heads `chosen` so far for this event.
std::vector<bool>
allowed(Head head, const ChordValues& chosen, bool previous_no_chord, int remaining, std::optional<int> no_chord_room);

/// 8th notes from the start that no chord may cover, when `melody` opens with a pickup bar.
int no_chord_limit(const Melody& melody);

/// The vocabulary as config.json stores it, to check a model against this code.
nlohmann::json head_values_json();

} // namespace harmonyrl::detail
