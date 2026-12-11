#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <harmonyrl/fraction.hpp>
#include <harmonyrl/melody.hpp>
#include <harmonyrl/sheet.hpp>
#include <visage/graphics.h>
#include <visage/ui.h>

#include "core/engraving.hpp"
#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// A lead sheet drawn line by line: chord names, the staff Verovio engraved, and a piano roll of the melody and chords.
class SheetView : public visage::Frame {
public:
	/// A view drawing its text in `font`.
	explicit SheetView(visage::Font font);

	/// Shows `sheet`, whose melody `lines` engrave.
	Expected<void> set_sheet(const LeadSheet& sheet, std::vector<EngravedLine> lines);

	/// Height of the drawn sheet at `width`.
	float height_for(float width) const;

	void draw(visage::Canvas& canvas) override;

private:
	/// A note of the piano roll, in 8th notes from the start of the sheet.
	struct RollNote {
		Fraction onset;
		Fraction offset;
		int pitch;
		bool chord;
	};

	/// A chord name at `onset` 8th notes from the start of the sheet.
	struct ChordLabel {
		Fraction onset;
		std::string name;
	};

	/// Scale that fits the longest line in `width`.
	float scale_at(float width) const;
	float header_height() const;
	float line_height(std::size_t index, float scale) const;
	float roll_height() const;
	/// The section named in front of line `index`, which starts a part.
	std::optional<Section> section_before(std::size_t index) const;

	visage::Font font_;
	std::optional<std::string> title_;
	std::optional<int> tempo_;
	std::vector<std::optional<Section>> sections_;
	std::vector<EngravedLine> lines_;
	std::vector<visage::Svg> staves_;
	std::vector<RollNote> notes_;
	std::vector<ChordLabel> labels_;
	int lowest_ = 0;
	int highest_ = 0;
};

} // namespace harmonyrl::standalone
