#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "harmonyrl/error.hpp"
#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/meter.hpp"
#include "harmonyrl/sheet.hpp"

namespace harmonyrl {

/// `value` 8th notes rounded to the nearest 1/48, so triplets and quintuplets stay exact.
Fraction snap(Fraction value);

/// The x/4 or x/8 meter with the bar length of a written time signature, such as 4/4 for 2/2.
Result<Meter> meter_from_ratio(int numerator, int denominator);

/// Beats per minute of `meter`, a dotted quarter in x/8, from quarter notes per minute.
int beat_tempo_from_quarter(double quarter_bpm, const Meter& meter);

/// A melody of `notes` with overlaps resolved in favor of the higher note.
Result<Melody>
build_melody(std::vector<Note> notes, Meter meter, std::vector<KeySpan> keys, int length, std::optional<int> tempo);

/// The major or minor key that best fits how long `notes` sound on each pitch class, of a key signature's 2 if given.
Key estimate_key(std::span<const Note> notes, std::optional<int> signature_tonic = {});

/// A lead sheet read from a file, with the major key its 1st key signature names, if it has one.
struct SheetImport {
	LeadSheet sheet;
	std::optional<Key> declared_key = {};
	/// Bars, counted from 0, whose chord symbol the vocabulary only approximates.
	std::vector<int> approximated = {};
	/// What the file holds that the lead sheet leaves out, such as repeats.
	std::vector<std::string> warnings = {};
};

/// Options for `read_lead_sheet`.
struct ReadOptions {
	/// Part of the file to read the melody from, counted from 0, or the most melody-like one.
	std::optional<int> part = {};
	/// Key of every part, or one estimated from the melody.
	std::optional<Key> key = {};
};

/// The lead sheet in a file, read as its suffix says: `.musicxml`, `.xml`, `.mid` or `.midi`.
Result<SheetImport> read_lead_sheet(const std::filesystem::path& path, const ReadOptions& options = {});

} // namespace harmonyrl
