#pragma once

#include <functional>
#include <string>

#include <visage/graphics.h>
#include <visage/ui.h>
#include <visage/widgets.h>

namespace harmonyrl::standalone {

/// A box over the window asking whether to save before going on.
class SavePrompt : public visage::Frame {
public:
	explicit SavePrompt(const visage::Font& font);

	/// Shows `question`, and calls `answer` with whether to save unless it is canceled.
	void ask(std::string question, std::function<void(bool)> answer);

	void resized() override;
	void draw(visage::Canvas& canvas) override;
	bool keyPress(const visage::KeyEvent& e) override;

private:
	visage::Font font_;
	std::string question_;
	std::function<void(bool)> answer_;
	visage::UiButton save_;
	visage::UiButton drop_;
	visage::UiButton cancel_;
};

} // namespace harmonyrl::standalone
