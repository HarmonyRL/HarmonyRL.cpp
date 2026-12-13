#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <visage/graphics.h>
#include <visage/ui.h>

namespace harmonyrl::standalone {

/// Rows of names to choose 1 of.
class CandidateList : public visage::Frame {
public:
	explicit CandidateList(const visage::Font& font);

	void set_names(std::vector<std::string> names, std::size_t chosen);
	/// Height of all the rows.
	float rows_height() const;

	void draw(visage::Canvas& canvas) override;
	void mouseDown(const visage::MouseEvent& e) override;

	/// Called with the index of the row chosen.
	std::function<void(std::size_t)> on_choose;

private:
	visage::Font font_;
	std::vector<std::string> names_;
	std::size_t chosen_ = 0;
};

} // namespace harmonyrl::standalone
