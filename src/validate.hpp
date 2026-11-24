#pragma once

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/sheet.hpp"

namespace harmonyrl::detail {

/// Checks the rules the Python types check when they are created.
Result<void> validate(const RawChord& chord);
Result<void> validate(const ChordEvent& event);
Result<void> validate(const Melody& melody);
Result<void> validate(const SheetPart& part);
Result<void> validate(const LeadSheet& sheet);

} // namespace harmonyrl::detail
