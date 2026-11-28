#pragma once

#include <filesystem>

#include "harmonyrl/error.hpp"
#include "harmonyrl/ingest.hpp"

namespace harmonyrl::detail {

/// The lead sheet of a MusicXML file, 1 part per meter or rehearsal mark, its melody from 1 part.
Result<SheetImport> lead_sheet_from_musicxml(const std::filesystem::path& path, const ReadOptions& options);

} // namespace harmonyrl::detail
