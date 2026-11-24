#pragma once

#include <span>

namespace harmonyrl {

/// A time signature. `beat_unit` is the denominator and must be 4 or 8.
struct Meter {
	int beats_per_bar;
	int beat_unit;

	/// 8th notes in 1 beat.
	int eighths_per_beat() const;
	/// 8th notes in 1 bar.
	int bar_eighths() const;
	/// Strong beats as 0-based beat indices within a bar.
	std::span<const int> strong_beats() const;
	/// Metric weight of an 8th-note position from a barline: 3 downbeat, 2 strong, 1 beat, 0 off.
	int beat_strength(int position) const;

	bool operator==(const Meter&) const = default;
};

} // namespace harmonyrl
