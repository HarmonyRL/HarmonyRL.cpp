#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <harmonyrl/fraction.hpp>
#include <harmonyrl/harmonyrl.hpp>
#include <harmonyrl/melody.hpp>
#include <harmonyrl/sheet.hpp>
#include <visage/graphics.h>
#include <visage/ui.h>
#include <visage/utils.h>

#include "core/engraving.hpp"
#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// A lead sheet drawn line by line: chord names, the staff Verovio engraved, and a piano roll of the melody and chords.
class SheetView : public visage::Frame {
public:
	/// A view drawing its text in `font`.
	explicit SheetView(visage::Font font);

	/// Shows `sheet`, whose melody `lines` engrave, with no bars selected.
	Expected<void> set_sheet(const LeadSheet& sheet, std::vector<EngravedLine> lines);

	/// Shows the chords of `sheet`, which has the melody already shown, marking those that differ from `current`.
	Expected<void> show_chords(const LeadSheet& sheet, const LeadSheet& current);

	const std::optional<BarRange>& selection() const { return selection_; }
	void clear_selection();

	/// Height of the drawn sheet at `width`.
	float height_for(float width) const;

	void draw(visage::Canvas& canvas) override;
	void mouseDown(const visage::MouseEvent& e) override;
	void mouseDrag(const visage::MouseEvent& e) override;

	/// Called with the bars selected, when they change.
	std::function<void(const std::optional<BarRange>&)> on_selection;

private:
	/// A note of the piano roll, in 8th notes from the start of the sheet.
	struct RollNote {
		Fraction onset;
		Fraction offset;
		int pitch;
		/// Whether it is of a chord that differs from the current one.
		bool changed = false;
	};

	/// A chord name at `onset` 8th notes from the start of the sheet.
	struct ChordLabel {
		Fraction onset;
		std::string name;
		/// Whether it differs from the current chord.
		bool changed;
	};

	struct Chords {
		std::vector<ChordLabel> labels;
		std::vector<RollNote> notes;
	};

	static Expected<Chords> chords_of(const LeadSheet& sheet, const LeadSheet& current);
	/// Makes room in the piano roll for `notes`.
	void widen_roll(const std::vector<RollNote>& notes);

	/// The bar drawn at `point`, counted from 0 across the parts.
	std::optional<int> bar_at(visage::Point point) const;
	/// Selects the bars between the one first picked and `bar`.
	void select_to(int bar);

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
	std::vector<RollNote> melody_;
	Chords chords_;
	int lowest_ = 0;
	int highest_ = 0;

	std::optional<BarRange> selection_;
	/// The bar first pi8cked of the selected ones.
	int anchor_ = 0;
	bool dragging_ = false;
};

} // namespace harmonyrl::standalone
