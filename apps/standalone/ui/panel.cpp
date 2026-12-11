#include "ui/panel.hpp"

#include <memory>
#include <utility>

#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

constexpr float PADDING = 16;
constexpr float HEADING = 24;
constexpr float ROW = 32;
constexpr float GAP = 8;

constexpr unsigned BACKGROUND = 0xfff8f9fa;
constexpr unsigned BORDER = 0xffdadce0;
constexpr unsigned HEADING_TEXT = 0xff5f6368;
constexpr unsigned TEXT = 0xff202124;

} // namespace

Panel::Panel(const visage::Font& font)
	: font_(font), model_button_("No model", font), add_button_("Add model folder\u2026", font) {
	model_button_.onToggle() = [this](visage::Button*, bool) { show_models(); };
	add_button_.onToggle() = [this](visage::Button*, bool) { on_add_model(); };
	model_button_.drawBorderWhenInactive(true);
	add_button_.drawBorderWhenInactive(true);
	model_button_.setActive(false);

	addChild(model_button_);
	addChild(add_button_);
}

void Panel::set_models(const std::vector<std::filesystem::path>& models, std::optional<std::size_t> current) {
	names_.clear();
	for (const auto& model : models)
		names_.push_back(utf8(model.filename()));

	model_button_.setText(
		current              ? names_[*current] + " \u25be"
			: names_.empty() ? "No model"
							 : "Choose a model \u25be"
	);
	model_button_.setActive(!names_.empty());
}

void Panel::set_status(std::string status) {
	status_ = std::move(status);
	redraw();
}

void Panel::set_busy(bool busy) {
	model_button_.setActive(!busy && !names_.empty());
	add_button_.setActive(!busy);
	// Visage draws a button's new state only when asked to.
	model_button_.redraw();
	add_button_.redraw();
}

void Panel::resized() {
	const auto x = PADDING;
	const auto w = width() - 2 * PADDING;

	model_button_.setBounds(x, PADDING + HEADING, w, ROW);
	add_button_.setBounds(x, model_button_.bottom() + ROW + GAP, w, ROW);
}

void Panel::draw(visage::Canvas& canvas) {
	canvas.setColor(BACKGROUND);
	canvas.fill(0, 0, width(), height());
	canvas.setColor(BORDER);
	canvas.fill(0, 0, 1, height());

	canvas.setColor(HEADING_TEXT);
	canvas.text("MODEL", font_, visage::Font::kLeft, PADDING, PADDING, width() - 2 * PADDING, HEADING);
	canvas.setColor(TEXT);
	canvas.text(
		status_, font_, visage::Font::kLeft, PADDING, model_button_.bottom() + GAP / 2, width() - 2 * PADDING, ROW
	);
}

void Panel::show_models() {
	visage::PopupMenu menu;
	for (std::size_t i = 0; i < names_.size(); i++)
		menu.addOption(static_cast<int>(i), names_[i]);
	menu.onSelection() = [this](int index) { on_model(static_cast<std::size_t>(index)); };

	// Through the frame, as PopupMenu::show draws in a font without Korean.
	auto frame = std::make_unique<visage::PopupMenuFrame>(std::move(menu));
	auto* shown = frame.get();
	shown->setFont(font_);
	shown->show(std::move(frame), &model_button_);
}

} // namespace harmonyrl::standalone
