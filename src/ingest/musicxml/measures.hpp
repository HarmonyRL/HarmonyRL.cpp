#pragma once

#include <array>
#include <optional>
#include <vector>

#include <mx/api/MeasureData.h>
#include <mx/api/PartData.h>
#include <mx/api/TimeChoice.h>

#include "harmonyrl/fraction.hpp"
#include "harmonyrl/melody.hpp"

namespace harmonyrl::detail::musicxml {

/// Pitch class of each step from C to B.
inline constexpr std::array<int, 7> STEP_PITCH_CLASSES{0, 2, 4, 5, 7, 9, 11};

/// A note, or the highest note of a chord, in ticks from the start of its measure.
struct Sound {
	int position;
	int duration;
	int pitch;
	bool grace;
	/// The pitch continues a tie from an earlier note.
	bool tied;
};

/// A time signature as 1 fraction.
struct Signature {
	int beats;
	int beat_type;
};

/// The notes and chords of `measure` in staff order, then voice order, then as written, grace notes included.
std::vector<Sound> measure_sounds(const mx::api::MeasureData& measure);

/// The time signature a measure states as 1 fraction, a composite one such as 3+2/8 or 3/8+2/4 summed.
std::optional<Signature> stated_signature(const mx::api::TimeChoice& time);

/// Start of each measure of `part` in 8th notes from the 1st barline, and the end of the last.
std::vector<Fraction> measure_starts(const mx::api::PartData& part, int ticks_per_quarter);

/// Rest in 8th notes before an incomplete 1st measure, so that 0 is a barline.
Fraction pickup_eighths(const mx::api::PartData& part, const std::vector<Fraction>& starts);

/// The notes of `part` in 8th notes from the barline before its pickup, ties joined.
std::vector<Note>
read_notes(const mx::api::PartData& part, const std::vector<Fraction>& starts, Fraction pickup, int ticks_per_quarter);

} // namespace harmonyrl::detail::musicxml
