#include "ui/path_prompt.hpp"

#include <utility>

#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

constexpr float BOX_WIDTH = 560;
constexpr float BOX_HEIGHT = 148;
constexpr float PADDING = 16;
constexpr float ROW = 32;
constexpr float BUTTON_WIDTH = 96;

constexpr unsigned SHADE = 0x66000000;
constexpr unsigned BOX = 0xffffffff;
constexpr unsigned TEXT = 0xff202124;

} // namespace

PathPrompt::PathPrompt(const visage::Font& font) : font_(font), ok_("OK", font), cancel_("Cancel", font) {
	field_.setFont(font);
	field_.setTextFieldEntry();
	field_.onEnterKey() = [this] { finish(true); };
	field_.onEscapeKey() = [this] { finish(false); };

	ok_.setActionButton();
	ok_.onToggle() = [this](visage::Button*, bool) { finish(true); };
	cancel_.onToggle() = [this](visage::Button*, bool) { finish(false); };

	addChild(field_);
	addChild(ok_);
	addChild(cancel_);
}

void PathPrompt::ask(
	std::string question, const std::filesystem::path& suggested, std::function<void(std::filesystem::path)> answer
) {
	question_ = std::move(question);
	answer_ = std::move(answer);
	field_.setText(utf8(suggested));
	setVisible(true);
	field_.requestKeyboardFocus();
	redraw();
}

void PathPrompt::resized() {
	const auto x = (width() - BOX_WIDTH) / 2;
	const auto y = (height() - BOX_HEIGHT) / 2;
	const auto buttons = y + BOX_HEIGHT - PADDING - ROW;

	field_.setBounds(x + PADDING, y + PADDING + ROW, BOX_WIDTH - 2 * PADDING, ROW);
	ok_.setBounds(x + BOX_WIDTH - PADDING - BUTTON_WIDTH, buttons, BUTTON_WIDTH, ROW);
	cancel_.setBounds(x + BOX_WIDTH - 2 * (PADDING + BUTTON_WIDTH) + PADDING / 2, buttons, BUTTON_WIDTH, ROW);
}

void PathPrompt::draw(visage::Canvas& canvas) {
	const auto x = (width() - BOX_WIDTH) / 2;
	const auto y = (height() - BOX_HEIGHT) / 2;

	canvas.setColor(SHADE);
	canvas.fill(0, 0, width(), height());
	canvas.setColor(BOX);
	canvas.roundedRectangle(x, y, BOX_WIDTH, BOX_HEIGHT, 8);
	canvas.setColor(TEXT);
	canvas.text(question_, font_, visage::Font::kLeft, x + PADDING, y + PADDING, BOX_WIDTH - 2 * PADDING, ROW);
}

void PathPrompt::finish(bool accepted) {
	setVisible(false);
	const auto text = field_.text().toUtf8();

	if (accepted && !text.empty())
		answer_(path_of(text));
}

} // namespace harmonyrl::standalone
