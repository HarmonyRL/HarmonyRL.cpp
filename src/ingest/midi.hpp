#pragma once

#include <filesystem>

#include "harmonyrl/error.hpp"
#include "harmonyrl/ingest.hpp"

namespace harmonyrl::detail {

/// The lead sheet of a MIDI file, 1 part per time signature, its melody from 1 instrument.
Result<SheetImport> lead_sheet_from_midi(const std::filesystem::path& path, const ReadOptions& options);

} // namespace harmonyrl::detail
