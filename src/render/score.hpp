#pragma once

#include <filesystem>

#include "harmonyrl/error.hpp"
#include "harmonyrl/sheet.hpp"

namespace harmonyrl::detail {

/// Writes a valid `sheet` as a MusicXML lead sheet: its parts on 1 staff, with chord symbols above.
Result<void> write_score(const LeadSheet& sheet, const std::filesystem::path& path);

} // namespace harmonyrl::detail
