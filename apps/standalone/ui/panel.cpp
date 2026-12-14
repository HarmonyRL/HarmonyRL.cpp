#include "ui/panel.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <expected>
#include <format>
#include <istream>
#include <memory>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

constexpr float PADDING = 16;
constexpr float HEADING = 24;
constexpr float ROW = 32;
constexpr float GAP = 8;
/// Width of the names of the fields.
constexpr float LABEL = 104;

constexpr float MIN_TEMPERATURE = 0.05f;
constexpr float MAX_TEMPERATURE = 2;

constexpr unsigned BACKGROUND = 0xfff8f9fa;
constexpr unsigned BORDER = 0xffdadce0;
constexpr unsigned HEADING_TEXT = 0xff5f6368;
constexpr unsigned TEXT = 0xff202124;

void set_active(visage::UiButton& button, bool active) {
	button.setActive(active);
	// Visage draws a button's new state only when asked to.
	button.redraw();
}

/// The whole number that all of `text` spells.
template <class T>
std::optional<T> whole_number(std::string_view text) {
	T number;
	const auto end = text.data() + text.size();
	const auto [rest, error] = std::from_chars(text.data(), end, number);

	if (error != std::errc{} || rest != end)
		return std::nullopt;
	return number;
}

/// The number that all of `text` spells.
std::optional<float> number(const std::string& text) {
	// Apple's libc++ reads no float with std::from_chars.
	std::istringstream stream{text};
	float value;

	if (!(stream >> value) || !(stream >> std::ws).eof())
		return std::nullopt;
	return value;
}

std::string bars_name(const BarRange& bars) {
	if (bars.stop - bars.start == 1)
		return std::format("bar {}", bars.stop);
	return std::format("bars {}\u2013{}", bars.start + 1, bars.stop);
}

} // namespace

Panel::Panel(const visage::Font& font)
	: font_(font), model_button_("No model", font), add_button_("Add model folder\u2026", font),
	  download_button_("Download\u2026", font), regenerate_button_("Regenerate bars", font),
	  generate_button_("Generate whole sheet", font), list_(font), discard_button_("Discard", font),
	  keep_button_("Keep", font) {
	model_button_.onToggle() = [this](visage::Button*, bool) { show_models(); };
	add_button_.onToggle() = [this](visage::Button*, bool) { on_add_model(); };
	download_button_.onToggle() = [this](visage::Button*, bool) { on_download(); };
	regenerate_button_.onToggle() = [this](visage::Button*, bool) { on_regenerate(); };
	generate_button_.onToggle() = [this](visage::Button*, bool) { on_generate(); };
	list_.on_choose = [this](std::size_t index) { on_candidate(index); };
	discard_button_.onToggle() = [this](visage::Button*, bool) { on_discard(); };
	keep_button_.onToggle() = [this](visage::Button*, bool) { on_keep(); };
	keep_button_.setActionButton();

	for (auto* button : {&model_button_, &add_button_, &download_button_, &regenerate_button_, &generate_button_}) {
		button->drawBorderWhenInactive(true);
		addChild(button);
	}

	for (auto* field : {&temperature_, &candidates_, &seed_}) {
		field->setFont(font);
		field->setTextFieldEntry();
		addChild(field);
	}
	candidates_.setText("3");
	seed_.setDefaultText("Random");

	scroll_.addScrolledChild(list_);
	addChild(scroll_, false);
	addChild(discard_button_, false);
	addChild(keep_button_, false);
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
}

void Panel::set_status(std::string status) {
	status_ = std::move(status);
	redraw();
}

void Panel::set_temperature(float temperature) {
	temperature_.setText(std::format("{}", temperature));
	temperature_.redraw();
}

void Panel::set_selection(const std::optional<BarRange>& bars) {
	bars_ = bars;
	regenerate_button_.setText("Regenerate " + (bars ? bars_name(*bars) : "bars"));
	set_active(regenerate_button_, can_generate_ && bars_);
	redraw();
}

void Panel::set_candidates(std::vector<std::string> names, std::size_t shown) {
	const auto visible = !names.empty();

	list_.set_names(std::move(names), shown);
	scroll_.setYPosition(0);
	scroll_.setVisible(visible);
	discard_button_.setVisible(visible);
	keep_button_.setVisible(visible);

	resized();
	redraw();
}

void Panel::allow(bool models, bool generation) {
	can_generate_ = generation;
	set_active(model_button_, models && !names_.empty());
	set_active(add_button_, models);
	set_active(download_button_, models);
	set_active(generate_button_, generation);
	set_active(regenerate_button_, generation && bars_);
}

Expected<SheetOptions> Panel::options() const {
	const auto temperature = number(temperature_.text().toUtf8());
	if (!temperature || *temperature < MIN_TEMPERATURE || *temperature > MAX_TEMPERATURE)
		return std::unexpected(
			std::format("Temperature must be a number from {} to {}", MIN_TEMPERATURE, MAX_TEMPERATURE)
		);

	const auto candidates = whole_number<int>(candidates_.text().toUtf8());
	if (!candidates || *candidates < 1 || *candidates > MAX_CANDIDATES)
		return std::unexpected(std::format("Candidates must be a whole number from 1 to {}", MAX_CANDIDATES));

	const auto text = seed_.text().toUtf8();
	const auto seed = whole_number<std::uint64_t>(text);
	if (!seed && !text.empty())
		return std::unexpected("Seed must be a whole number, or left empty for a random one");

	return SheetOptions{.candidates = *candidates, .seed = seed, .temperature = temperature};
}

void Panel::resized() {
	const auto x = PADDING;
	const auto w = width() - 2 * PADDING;

	model_button_.setBounds(x, PADDING + HEADING, w, ROW);
	add_button_.setBounds(x, model_button_.bottom() + ROW + GAP, w, ROW);
	download_button_.setBounds(x, add_button_.bottom() + GAP, w, ROW);

	auto y = download_button_.bottom() + PADDING + HEADING;
	for (auto* field : {&temperature_, &candidates_, &seed_}) {
		field->setBounds(x + LABEL, y, w - LABEL, ROW);
		y = field->bottom() + GAP;
	}

	regenerate_button_.setBounds(x, seed_.bottom() + PADDING + HEADING, w, ROW);
	generate_button_.setBounds(x, regenerate_button_.bottom() + GAP, w, ROW);

	const auto half = (w - GAP) / 2;
	const auto buttons = height() - PADDING - ROW;
	const auto top = generate_button_.bottom() + PADDING + HEADING;

	discard_button_.setBounds(x, buttons, half, ROW);
	keep_button_.setBounds(x + half + GAP, buttons, half, ROW);
	scroll_.setBounds(x, top, w, std::max(buttons - GAP - top, 0.0f));
	list_.setBounds(0, 0, w, list_.rows_height());
}

void Panel::draw(visage::Canvas& canvas) {
	const auto w = width() - 2 * PADDING;

	canvas.setColor(BACKGROUND);
	canvas.fill(0, 0, width(), height());
	canvas.setColor(BORDER);
	canvas.fill(0, 0, 1, height());

	const auto heading = [&](const std::string& name, const visage::Frame& below) {
		canvas.setColor(HEADING_TEXT);
		canvas.text(name, font_, visage::Font::kLeft, PADDING, below.y() - HEADING, w, HEADING);
	};
	const auto label = [&](const std::string& name, const visage::Frame& field) {
		canvas.setColor(TEXT);
		canvas.text(name, font_, visage::Font::kLeft, PADDING, field.y(), LABEL, ROW);
	};

	heading("MODEL", model_button_);
	canvas.setColor(TEXT);
	canvas.text(status_, font_, visage::Font::kLeft, PADDING, model_button_.bottom() + GAP / 2, w, ROW);

	heading("GENERATION", temperature_);
	label("Temperature", temperature_);
	label("Candidates", candidates_);
	label("Seed", seed_);

	heading("SELECTION", regenerate_button_);
	canvas.setColor(TEXT);
	canvas.text(
		bars_ ? bars_name(*bars_) : "Click or drag over bars", font_, visage::Font::kRight, PADDING,
		regenerate_button_.y() - HEADING, w, HEADING
	);

	if (scroll_.isVisible())
		heading("CANDIDATES", scroll_);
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
