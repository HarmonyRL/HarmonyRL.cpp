#include "ui/candidate_list.hpp"

#include <utility>

namespace harmonyrl::standalone {

namespace {

constexpr float ROW = 28;
constexpr float MARK = 12;
constexpr float GAP = 8;

constexpr unsigned CHOSEN = 0xffe8f0fe;
constexpr unsigned MARK_COLOR = 0xff1a73e8;
constexpr unsigned TEXT = 0xff202124;

} // namespace

CandidateList::CandidateList(const visage::Font& font) : font_(font) {}

void CandidateList::set_names(std::vector<std::string> names, std::size_t chosen) {
	names_ = std::move(names);
	chosen_ = chosen;
	redraw();
}

float CandidateList::rows_height() const {
	return static_cast<float>(names_.size()) * ROW;
}

void CandidateList::draw(visage::Canvas& canvas) {
	for (std::size_t i = 0; i < names_.size(); i++) {
		const auto y = static_cast<float>(i) * ROW;

		if (i == chosen_) {
			canvas.setColor(CHOSEN);
			canvas.fill(0, y, width(), ROW);
		}

		canvas.setColor(MARK_COLOR);
		if (i == chosen_)
			canvas.circle(GAP, y + (ROW - MARK) / 2, MARK);
		else
			canvas.ring(GAP, y + (ROW - MARK) / 2, MARK, 1);

		const auto x = GAP + MARK + GAP;
		canvas.setColor(TEXT);
		canvas.text(names_[i], font_, visage::Font::kLeft, x, y, width() - x, ROW);
	}
}

void CandidateList::mouseDown(const visage::MouseEvent& e) {
	const auto row = static_cast<std::size_t>(e.position.y / ROW);
	if (!e.isLeftButton() || row >= names_.size())
		return;

	chosen_ = row;
	redraw();
	on_choose(row);
}

} // namespace harmonyrl::standalone
