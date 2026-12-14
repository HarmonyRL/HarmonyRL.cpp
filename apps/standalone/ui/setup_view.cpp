#include "ui/setup_view.hpp"

#include <format>
#include <string_view>
#include <system_error>
#include <utility>

#include <visage/utils.h>

#include "core/labels.hpp"
#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

constexpr float BOX_WIDTH = 800;
constexpr float BOX_HEIGHT = 640;
constexpr float PADDING = 24;
constexpr float CARD_PADDING = 16;
constexpr float GAP = 16;
constexpr float TITLE = 32;
constexpr float HEADING = 24;
constexpr float LINE = 20;
constexpr float ROW = 32;
constexpr float CHOICE = 48;
constexpr float CHOICE_GAP = 6;
constexpr float BAR = 6;
constexpr float BUTTON_WIDTH = 104;

constexpr float CARDS_TOP = PADDING + TITLE + LINE + GAP;
constexpr float CARD_HEIGHT = BOX_HEIGHT - CARDS_TOP - GAP - ROW - PADDING;
constexpr float FOLDER_WIDTH = 280;
/// Wide enough for the address of a model page on 1 line.
constexpr float DOWNLOAD_WIDTH = BOX_WIDTH - 2 * PADDING - GAP - FOLDER_WIDTH;
constexpr float INNER_WIDTH = DOWNLOAD_WIDTH - 2 * CARD_PADDING;

constexpr unsigned SHADE = 0x66000000;
constexpr unsigned BOX = 0xffffffff;
constexpr unsigned BORDER = 0xffdadce0;
constexpr unsigned TEXT = 0xff202124;
constexpr unsigned MUTED = 0xff5f6368;
constexpr unsigned CHOSEN = 0xffe8f0fe;
constexpr unsigned ACCENT = 0xff1a73e8;
constexpr unsigned DONE = 0xff188038;

/// What each of `MODEL_NAMES` writes.
constexpr std::array<std::string_view, MODEL_NAMES.size()> STYLES{
	"Close to the training data", "Consonant progressions that resolve",
	"Rich reharmonization, many chords outside the key"
};

void set_active(visage::UiButton& button, bool active) {
	button.setActive(active);
	// Visage draws a button's new state only when asked to.
	button.redraw();
}

/// `text` without the spaces and line breaks around it.
std::string trimmed(const std::string& text) {
	const auto start = text.find_first_not_of(" \t\r\n");
	if (start == std::string::npos)
		return {};

	return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

} // namespace

SetupView::SetupView(const visage::Font& font)
	: font_(font), title_font_(font.withSize(22)), note_({}, font, visage::Font::kTopLeft, true),
	  status_({}, font, visage::Font::kTopLeft, true), folder_("Open folder\u2026", font), download_("Download", font),
	  close_("Close", font) {
	// Takes the Escape key.
	setAcceptsKeystrokes(true);

	token_.setFont(font);
	token_.setTextFieldEntry();
	token_.setPassword();
	token_.setDefaultText("hf_\u2026");
	token_.onEscapeKey() = [this] { dismiss(); };

	download_.setActionButton();
	folder_.onToggle() = [this](visage::Button*, bool) { on_folder(); };
	download_.onToggle() = [this](visage::Button*, bool) {
		on_download(std::string{MODEL_NAMES[chosen_]}, trimmed(token_.text().toUtf8()));
	};
	close_.onToggle() = [this](visage::Button*, bool) { dismiss(); };
	for (auto* button : {&folder_, &download_, &close_})
		button->drawBorderWhenInactive(true);

	addChild(folder_);
	addChild(token_);
	addChild(download_);
	addChild(close_);
}

void SetupView::show(Expected<std::filesystem::path> models_dir) {
	models_dir_ = std::move(models_dir);
	set_status({});
	show_choice();
	setVisible(true);
	requestKeyboardFocus();
}

void SetupView::set_status(std::string status, std::optional<float> done) {
	status_.setText(status);
	done_ = done;
	redraw();
}

void SetupView::show_progress(const Progress& progress) {
	if (progress.total == 0)
		return set_status(progress_of(progress));

	set_status(progress_of(progress), static_cast<float>(progress.received) / static_cast<float>(progress.total));
}

void SetupView::allow(bool idle) {
	idle_ = idle;
	set_active(folder_, idle);
	set_active(download_, idle);
	redraw();
}

void SetupView::set_downloading(bool downloading) {
	downloading_ = downloading;
	close_.setText(downloading ? "Cancel" : "Close");
	close_.redraw();
	show_choice();
}

void SetupView::resized() {
	const auto cards = box_y() + CARDS_TOP;
	const auto x = download_x();

	folder_.setBounds(
		box_x() + PADDING + CARD_PADDING, cards + CARD_HEIGHT - CARD_PADDING - ROW, FOLDER_WIDTH - 2 * CARD_PADDING, ROW
	);
	token_.setBounds(x, choice_y(MODEL_NAMES.size()) + GAP + LINE, INNER_WIDTH, ROW);
	download_.setBounds(x, token_.bottom() + 2 * GAP + 2 * LINE, INNER_WIDTH, ROW);
	close_.setBounds(
		box_x() + BOX_WIDTH - PADDING - BUTTON_WIDTH, box_y() + BOX_HEIGHT - PADDING - ROW, BUTTON_WIDTH, ROW
	);
}

void SetupView::draw(visage::Canvas& canvas) {
	const auto x = box_x();
	const auto y = box_y();
	const auto cards = y + CARDS_TOP;
	const auto folder_x = x + PADDING + CARD_PADDING;
	const auto right = download_x();

	canvas.setColor(SHADE);
	canvas.fill(0, 0, width(), height());
	canvas.setColor(BOX);
	canvas.roundedRectangle(x, y, BOX_WIDTH, BOX_HEIGHT, 10);

	canvas.setColor(TEXT);
	canvas.text("Set up a model", title_font_, visage::Font::kLeft, x + PADDING, y + PADDING, BOX_WIDTH, TITLE);
	canvas.setColor(MUTED);
	canvas.text(
		"Writing chords needs one of the 3 models. Open a model folder you have, or download one.", font_,
		visage::Font::kLeft, x + PADDING, y + PADDING + TITLE, BOX_WIDTH - 2 * PADDING, LINE
	);

	canvas.setColor(BORDER);
	canvas.roundedRectangleBorder(x + PADDING, cards, FOLDER_WIDTH, CARD_HEIGHT, 8, 1);
	canvas.roundedRectangleBorder(right - CARD_PADDING, cards, DOWNLOAD_WIDTH, CARD_HEIGHT, 8, 1);

	const auto heading_y = cards + CARD_PADDING;
	canvas.setColor(TEXT);
	canvas.text("Use a model folder", font_, visage::Font::kLeft, folder_x, heading_y, FOLDER_WIDTH, HEADING);
	canvas.text("Download from Hugging Face", font_, visage::Font::kLeft, right, heading_y, INNER_WIDTH, HEADING);
	canvas.setColor(MUTED);
	canvas.text(
		"With config.json and the ONNX files.", font_, visage::Font::kLeft, folder_x, heading_y + HEADING, FOLDER_WIDTH,
		LINE
	);

	for (std::size_t i = 0; i < MODEL_NAMES.size(); i++) {
		const auto top = choice_y(i);
		if (i == chosen_) {
			canvas.setColor(CHOSEN);
			canvas.roundedRectangle(right, top, INNER_WIDTH, CHOICE, 6);
		}
		canvas.setColor(i == chosen_ ? ACCENT : BORDER);
		canvas.roundedRectangleBorder(right, top, INNER_WIDTH, CHOICE, 6, 1);

		canvas.setColor(TEXT);
		canvas.text(
			std::format("harmonyrl-{}", MODEL_NAMES[i]), font_, visage::Font::kLeft, right + 12, top + 4,
			INNER_WIDTH - 24, LINE
		);
		if (downloaded_[i]) {
			canvas.setColor(DONE);
			canvas.text("\u2713 Downloaded", font_, visage::Font::kRight, right + 12, top + 4, INNER_WIDTH - 24, LINE);
		}
		canvas.setColor(MUTED);
		canvas.text(
			std::string{STYLES[i]}, font_, visage::Font::kLeft, right + 12, top + 4 + LINE, INNER_WIDTH - 24, LINE
		);
	}

	canvas.setColor(TEXT);
	canvas.text("Access token", font_, visage::Font::kLeft, right, token_.y() - LINE, INNER_WIDTH, LINE);
	canvas.setColor(MUTED);
	canvas.text(&note_, right, token_.bottom() + GAP / 2, INNER_WIDTH, 2 * LINE);

	const auto bar_y = download_.bottom() + GAP;
	if (done_) {
		canvas.setColor(BORDER);
		canvas.roundedRectangle(right, bar_y, INNER_WIDTH, BAR, BAR / 2);
		canvas.setColor(ACCENT);
		canvas.roundedRectangle(right, bar_y, INNER_WIDTH * *done_, BAR, BAR / 2);
	}
	canvas.setColor(TEXT);
	canvas.text(&status_, right, bar_y + BAR + GAP / 2, INNER_WIDTH, 3 * LINE);
}

void SetupView::mouseDown(const visage::MouseEvent& e) {
	if (!idle_ || e.position.x < download_x() || e.position.x >= download_x() + INNER_WIDTH)
		return;

	for (std::size_t i = 0; i < MODEL_NAMES.size(); i++)
		if (e.position.y >= choice_y(i) && e.position.y < choice_y(i) + CHOICE) {
			chosen_ = i;
			show_choice();
		}
}

bool SetupView::keyPress(const visage::KeyEvent& e) {
	if (e.keyCode() == visage::KeyCode::Escape)
		dismiss();

	return true;
}

float SetupView::box_x() const {
	return (width() - BOX_WIDTH) / 2;
}

float SetupView::box_y() const {
	return (height() - BOX_HEIGHT) / 2;
}

float SetupView::download_x() const {
	return box_x() + PADDING + FOLDER_WIDTH + GAP + CARD_PADDING;
}

float SetupView::choice_y(std::size_t index) const {
	return box_y() + CARDS_TOP + CARD_PADDING + HEADING + GAP / 2 + static_cast<float>(index) * (CHOICE + CHOICE_GAP);
}

void SetupView::show_choice() {
	if (!models_dir_) {
		download_.setText("Download");
		note_.setText(models_dir_.error());
		return redraw();
	}

	for (std::size_t i = 0; i < MODEL_NAMES.size(); i++) {
		std::error_code error;
		downloaded_[i] = std::filesystem::exists(model_folder(*models_dir_, MODEL_NAMES[i]), error);
	}

	download_.setText(downloaded_[chosen_] ? "Download again" : "Download");
	note_.setText("Saved to " + utf8(*models_dir_));
	redraw();
}

void SetupView::dismiss() {
	if (downloading_)
		on_cancel();
	else
		setVisible(false);
}

} // namespace harmonyrl::standalone
