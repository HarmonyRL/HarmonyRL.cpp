#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/sheet.hpp"

namespace harmonyrl {

/// A note to play, timed in 8th notes, with a General MIDI program and a MIDI velocity.
struct VoicedNote {
	Fraction onset;
	Fraction duration;
	int pitch;
	int program;
	int velocity;

	bool operator==(const VoicedNote&) const = default;
};

/// The notes of `melody` on a piano.
std::vector<VoicedNote> melody_notes(const Melody& melody);

/// A fixed voicing of each chord in `events` on a nylon guitar, the events covering `melody` exactly.
Result<std::vector<VoicedNote>> chord_notes(const Melody& melody, std::span<const ChordEvent> events);

/// Lead-sheet name of a valid `chord` in `key`.
std::string chord_name(const RawChord& chord, const Key& key);

/// Writes `sheet` as its suffix says: `.musicxml` or `.xml`, or `.mid` or `.midi` with a marker naming each chord.
Result<void> write_lead_sheet(const LeadSheet& sheet, const std::filesystem::path& path);

} // namespace harmonyrl
