#pragma once

#include <filesystem>

#include "harmonyrl/error.hpp"
#include "harmonyrl/sheet.hpp"

namespace harmonyrl::detail {

/// Writes a valid `sheet` as a MIDI file at the tempo of its 1st part, with a marker naming each chord.
Result<void> write_midi(const LeadSheet& sheet, const std::filesystem::path& path);

} // namespace harmonyrl::detail
