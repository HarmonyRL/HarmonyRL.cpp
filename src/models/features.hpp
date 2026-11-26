#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/melody.hpp"
#include "schema/vocab.hpp"

namespace harmonyrl::detail {

/// Encoder inputs of 1 melody, 1 frame per 8th note, in the order and types the graph takes.
struct MelodyFeatures {
	/// Frames x 12: how long each pitch class, counted from the local tonic, sounds in each frame.
	std::vector<float> pitch_classes;
	std::vector<std::int64_t> onset;
	std::vector<std::int64_t> octave;
	std::vector<std::int64_t> bar_position;
	std::vector<std::int64_t> beat_strength;
	std::vector<std::int64_t> mode;
	std::vector<std::int64_t> key_start;
	std::int64_t beats_per_bar;
	std::int64_t beat_unit;
	std::int64_t section;
	std::int64_t tempo;
};

/// Frame features of a valid `melody`.
MelodyFeatures melody_features(const Melody& melody);

/// Decoder inputs for the opening events of a harmonization, and the masks they were chosen under.
struct EventTargets {
	/// Start of each event in 8th notes.
	std::vector<std::int64_t> starts;
	std::vector<ChordValues> values;
	/// Per head, events x `head_size(head)`.
	std::array<std::vector<bool>, HEAD_COUNT> masks;
};

/// Targets of valid `events`, the opening events of a harmonization of `melody`.
Result<EventTargets> prefix_targets(const Melody& melody, std::span<const ChordEvent> events, bool restrict_no_chord);

} // namespace harmonyrl::detail
