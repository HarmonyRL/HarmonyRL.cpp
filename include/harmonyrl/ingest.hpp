#pragma once

#include <optional>
#include <span>
#include <vector>

#include "harmonyrl/error.hpp"
#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/meter.hpp"

namespace harmonyrl {

/// `values` 8th notes rounded to the nearest 1/48, so triplets and quintuplets stay exact.
Fraction snap(Fraction value);

/// The x/4 or x/8 meter with the bar length of a written time signature, such as 4/4 for 2/2.
Result<Meter> meter_from_ratio(int numerator, int denominator);

/// Beats per minute of `meter`, a dotted quarter in x/8, from quarter notes per minute.
int beat_tempo_from_quarter(double quarter_bpm, const Meter& meter);

/// A melody of `notes` with overlaps resolved in favor of the higher note.
Result<Melody>
build_melody(std::vector<Note> notes, Meter meter, std::vector<KeySpan> keys, int length, std::optional<int> tempo);

/// The major or minor key whose scale holds most of `notes`, among the 2 that fit a key signature if given.
Key estimate_key(std::span<const Note> notes, std::optional<int> signature_tonic = {});

} // namespace harmonyrl
