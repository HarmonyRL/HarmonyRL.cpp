#pragma once

#include <expected>
#include <string>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/harmonyrl.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/meter.hpp"
#include "harmonyrl/sheet.hpp"

namespace harmonyrl::detail {

/// An `invalid_argument` error with `message`.
std::unexpected<Error> invalid(std::string message);

/// A `file` error with `message`.
std::unexpected<Error> file_error(std::string message);

/// Checks the rules the Python types check when they are created.
Result<void> validate(const Meter& meter);
Result<void> validate(const RawChord& chord);
Result<void> validate(const ChordEvent& event);
Result<void> validate(const Melody& melody);
Result<void> validate(const SheetPart& part);
Result<void> validate(const LeadSheet& sheet);
Result<void> validate(const GenerationConfig& config);

} // namespace harmonyrl::detail
