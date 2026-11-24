#pragma once

#include <optional>
#include <string>
#include <vector>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/melody.hpp"

namespace harmonyrl {

/// A stretch of a lead sheet with 1 meter and section, lasting whole bars.
struct SheetPart {
	Melody melody;
	/// Chords covering the melody exactly, or none chosen yet.
	std::optional<std::vector<ChordEvent>> chords;

	bool operator==(const SheetPart&) const = default;
};

/// Parts of a melody in time order.
struct LeadSheet {
	std::vector<SheetPart> parts;
	std::optional<std::string> title;

	bool operator==(const LeadSheet&) const = default;
};

} // namespace harmonyrl
