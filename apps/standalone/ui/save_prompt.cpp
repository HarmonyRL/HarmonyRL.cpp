#include "ui/save_prompt.hpp"

#include <utility>

#include <visage/utils.h>

namespace harmonyrl::standalone {

namespace {

constexpr float BOX_WIDTH = 440;
constexpr float BOX_HEIGHT = 120;
constexpr float PADDING = 16;
constexpr float ROW = 32;
constexpr float BUTTON_WIDTH = 104;
constexpr float GAP = 8;

constexpr unsigned SHADE = 0x66000000;
constexpr unsigned BOX = 0xffffffff;
constexpr unsigned TEXT = 0xff202124;

} // namespace

SavePrompt::SavePrompt(const visage::Font& font)
	: font_(font), save_("Save", font), drop_("Don't save", font), cancel_("Cancel", font) {
	// Takes the Escape key.
	setAcceptsKeystrokes(true);

	save_.setActionButton();
	save_.onToggle() = [this](visage::Button*, bool) {
		setVisible(false);
		answer_(true);
	};
	drop_.onToggle() = [this](visage::Button*, bool) {
		setVisible(false);
		answer_(false);
	};
	cancel_.onToggle() = [this](visage::Button*, bool) { setVisible(false); };

	addChild(save_);
	addChild(drop_);
	addChild(cancel_);
}

void SavePrompt::ask(std::string question, std::function<void(bool)> answer) {
	question_ = std::move(question);
	answer_ = std::move(answer);
	setVisible(true);
	requestKeyboardFocus();
	redraw();
}

void SavePrompt::resized() {
	const auto right = (width() + BOX_WIDTH) / 2 - PADDING;
	const auto y = (height() + BOX_HEIGHT) / 2 - PADDING - ROW;

	save_.setBounds(right - BUTTON_WIDTH, y, BUTTON_WIDTH, ROW);
	drop_.setBounds(save_.x() - GAP - BUTTON_WIDTH, y, BUTTON_WIDTH, ROW);
	cancel_.setBounds(drop_.x() - GAP - BUTTON_WIDTH, y, BUTTON_WIDTH, ROW);
}

void SavePrompt::draw(visage::Canvas& canvas) {
	const auto x = (width() - BOX_WIDTH) / 2;
	const auto y = (height() - BOX_HEIGHT) / 2;

	canvas.setColor(SHADE);
	canvas.fill(0, 0, width(), height());
	canvas.setColor(BOX);
	canvas.roundedRectangle(x, y, BOX_WIDTH, BOX_HEIGHT, 8);
	canvas.setColor(TEXT);
	canvas.text(question_, font_, visage::Font::kLeft, x + PADDING, y + PADDING, BOX_WIDTH - 2 * PADDING, ROW);
}

bool SavePrompt::keyPress(const visage::KeyEvent& e) {
	if (e.keyCode() == visage::KeyCode::Escape)
		setVisible(false);

	return true;
}

} // namespace harmonyrl::standalone
