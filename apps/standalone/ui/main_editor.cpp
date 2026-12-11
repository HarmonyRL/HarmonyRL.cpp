#include "ui/main_editor.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <format>
#include <fstream>
#include <ios>
#include <sstream>
#include <system_error>
#include <utility>

#include <harmonyrl/chord.hpp>
#include <harmonyrl/error.hpp>
#include <harmonyrl/ingest.hpp>
#include <harmonyrl/key.hpp>
#include <harmonyrl/render.hpp>

#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

constexpr float FONT_SIZE = 14;
constexpr float TOOLBAR = 44;
constexpr float PADDING = 8;
constexpr float BUTTON_HEIGHT = 28;
constexpr float MESSAGE_ROW = 22;
constexpr std::size_t MESSAGE_ROWS = 4;

constexpr unsigned BACKGROUND = 0xffffffff;
constexpr unsigned BAR = 0xfff1f3f4;
constexpr unsigned BORDER = 0xffdadce0;
constexpr unsigned TEXT = 0xff202124;
constexpr unsigned MESSAGE_BACKGROUND = 0xfffff8e1;

Expected<visage::Font> load_font(const std::filesystem::path& path) {
	std::ostringstream data;
	if (!(data << std::ifstream{path, std::ios::binary}.rdbuf()))
		return std::unexpected("cannot read the font " + utf8(path));

	// Visage keeps its own copy of the data.
	const auto bytes = data.str();

	return visage::Font(
		FONT_SIZE, reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<int>(bytes.size())
	);
}

/// Name of `key`, which a file gives as major or minor, its tonic spelled as chord names spell it.
std::string key_name(const Key& key) {
	const auto tonic = chord_name({.root = 1, .type = 5}, key);
	const auto letters = tonic.size() > 1 && (tonic[1] == 'b' || tonic[1] == '#') ? 2 : 1;

	return tonic.substr(0, letters) + (key.mode == Mode::minor ? " minor" : " major");
}

/// The file name, 1st key and meter, and length of `document`.
std::string summary_of(const Document& document) {
	const auto& sheet = document.sheet();
	const auto& first = sheet.parts.front().melody;

	auto bars = 0;
	for (const auto& part : sheet.parts)
		bars += part.melody.length / part.melody.meter.bar_eighths();

	return std::format(
		"{} \u00b7 {} \u00b7 {}/{} \u00b7 {} bars", utf8(document.source().filename()),
		key_name(first.keys.front().key), first.meter.beats_per_bar, first.meter.beat_unit, bars
	);
}

} // namespace

Expected<std::unique_ptr<MainEditor>> MainEditor::create(const std::filesystem::path& resources) {
	auto engraver = Engraver::create(resources);
	if (!engraver)
		return std::unexpected(engraver.error());

	auto font = load_font(resources / "NotoSansKR.ttf");
	if (!font)
		return std::unexpected(font.error());

	return std::unique_ptr<MainEditor>{new MainEditor{std::move(*engraver), std::move(*font)}};
}

MainEditor::MainEditor(Engraver engraver, visage::Font font)
	: engraver_(std::move(engraver)), font_(font), open_button_("Open", font), save_button_("Save", font),
	  export_button_("Export MIDI", font), sheet_(font), panel_(font), prompt_(font) {
	setTitle("HarmonyRL");

	open_button_.onToggle() = [this](visage::Button*, bool) { choose_and_open(); };
	save_button_.onToggle() = [this](visage::Button*, bool) { save(); };
	export_button_.onToggle() = [this](visage::Button*, bool) { export_midi(); };
	for (auto* button : {&open_button_, &save_button_, &export_button_})
		button->drawBorderWhenInactive(true);
	save_button_.setActive(false);
	export_button_.setActive(false);

	addChild(open_button_);
	addChild(save_button_);
	addChild(export_button_);
	addChild(scroll_);
	scroll_.addScrolledChild(sheet_);
	addChild(panel_);
	addChild(prompt_, false);

	panel_.on_model = [this](std::size_t index) { load_model(settings_.models[index]); };
	panel_.on_add_model = [this] { add_model(); };

	if (auto loaded = load_settings())
		settings_ = std::move(*loaded);
	else
		show_messages({loaded.error()});

	show_model_state();
	if (settings_.last_model)
		load_model(*settings_.last_model);
}

void MainEditor::open(const std::filesystem::path& file) {
	const auto failed = [&](const std::string& reason) {
		show_messages({std::format("Cannot open {}: {}", utf8(file.filename()), reason)});
	};

	auto imported = read_lead_sheet(file);
	if (!imported)
		return failed(imported.error().message);

	auto lines = engraver_.engrave(imported->sheet);
	if (!lines)
		return failed(lines.error());

	if (auto shown = sheet_.set_sheet(imported->sheet, std::move(*lines)); !shown)
		return failed(shown.error());

	document_.emplace(std::move(*imported), file);
	summary_ = summary_of(*document_);
	setTitle("HarmonyRL \u2014 " + utf8(file.filename()));
	// Visage draws a button's new state only when asked to.
	for (auto* button : {&save_button_, &export_button_}) {
		button->setActive(true);
		button->redraw();
	}
	show_messages(document_->notices());
}

void MainEditor::resized() {
	const auto rows = static_cast<float>(std::min(messages_.size(), MESSAGE_ROWS));
	const auto messages = rows * MESSAGE_ROW + (rows > 0 ? 2 * PADDING : 0);
	const auto button_y = (TOOLBAR - BUTTON_HEIGHT) / 2;

	open_button_.setBounds(PADDING, button_y, 72, BUTTON_HEIGHT);
	save_button_.setBounds(open_button_.right() + PADDING, button_y, 72, BUTTON_HEIGHT);
	export_button_.setBounds(save_button_.right() + PADDING, button_y, 112, BUTTON_HEIGHT);

	const auto sheet_width = width() - Panel::WIDTH;

	scroll_.setBounds(0, TOOLBAR, sheet_width, height() - TOOLBAR - messages);
	sheet_.setBounds(0, 0, sheet_width, sheet_.height_for(sheet_width));
	panel_.setBounds(sheet_width, TOOLBAR, Panel::WIDTH, height() - TOOLBAR - messages);
	prompt_.setBounds(0, 0, width(), height());
	redraw();
}

void MainEditor::draw(visage::Canvas& canvas) {
	canvas.setColor(BACKGROUND);
	canvas.fill(0, 0, width(), height());
	canvas.setColor(BAR);
	canvas.fill(0, 0, width(), TOOLBAR);
	canvas.setColor(BORDER);
	canvas.fill(0, TOOLBAR - 1, width(), 1);

	const auto text_x = export_button_.right() + 2 * PADDING;
	canvas.setColor(TEXT);
	canvas.text(summary_, font_, visage::Font::kLeft, text_x, 0, width() - text_x - PADDING, TOOLBAR);

	if (messages_.empty())
		return;

	const auto top = scroll_.bottom();
	canvas.setColor(MESSAGE_BACKGROUND);
	canvas.fill(0, top, width(), height() - top);
	canvas.setColor(BORDER);
	canvas.fill(0, top, width(), 1);
	canvas.setColor(TEXT);

	for (std::size_t i = 0; i < std::min(messages_.size(), MESSAGE_ROWS); i++) {
		const auto overflow = i + 1 == MESSAGE_ROWS && messages_.size() > MESSAGE_ROWS;
		const auto line = overflow ? std::format("and {} more", messages_.size() - i) : messages_[i];
		const auto y = top + PADDING + static_cast<float>(i) * MESSAGE_ROW;
		canvas.text(line, font_, visage::Font::kLeft, 2 * PADDING, y, width() - 4 * PADDING, MESSAGE_ROW);
	}
}

void MainEditor::dropFiles(const std::vector<std::string>& paths) {
	if (!prompt_.isVisible() && !worker_.busy())
		open(path_of(paths.front()));
}

void MainEditor::choose_and_open() {
	with_path(open_dialog(native_window()), "Path of the file to open", {}, false, [this](auto path) { open(path); });
}

void MainEditor::save() {
	const auto write = [this](const std::filesystem::path& path) {
		if (auto saved = document_->save(path); !saved)
			show_messages({"Cannot save: " + saved.error()});
		else
			show_messages({"Saved to " + utf8(path)});
	};

	if (const auto& path = document_->save_path())
		return write(*path);

	const auto& source = document_->source();
	auto suggested = source.parent_path() / source.stem();
	suggested += ".musicxml";

	with_path(save_dialog(native_window(), "MusicXML", suggested), "Path to save to", suggested, true, write);
}

void MainEditor::export_midi() {
	const auto write = [this](const std::filesystem::path& path) {
		if (auto written = document_->write(path); !written)
			show_messages({"Cannot export MIDI: " + written.error()});
		else
			show_messages({"Exported MIDI to " + utf8(path)});
	};

	const auto& source = document_->source();
	auto suggested = source.parent_path() / source.stem();
	suggested += ".mid";

	with_path(save_dialog(native_window(), "MIDI", suggested), "Path to export MIDI to", suggested, true, write);
}

void MainEditor::add_model() {
	with_path(folder_dialog(native_window()), "Path of the model folder", {}, false, [this](auto folder) {
		load_model(std::move(folder));
	});
}

void MainEditor::load_model(std::filesystem::path folder) {
	folder = folder.lexically_normal();
	if (!folder.has_filename())
		folder = folder.parent_path();

	auto loaded = std::make_shared<std::optional<Result<HarmonyRL>>>();
	set_busy(true);
	panel_.set_status("Loading " + utf8(folder.filename()) + "\u2026");

	worker_.run(
		[folder, loaded] { loaded->emplace(HarmonyRL::from_pretrained(folder)); },
		[this, folder, loaded] {
			set_busy(false);

			if (auto& result = **loaded; !result)
				show_messages({std::format("Cannot load the model in {}: {}", utf8(folder), result.error().message)});
			else {
				model_.emplace(folder, std::move(*result));
				if (std::ranges::find(settings_.models, folder) == settings_.models.end())
					settings_.models.push_back(folder);
				settings_.last_model = folder;

				if (auto saved = save_settings(settings_); !saved)
					show_messages({saved.error()});
			}

			show_model_state();
		}
	);
}

void MainEditor::show_model_state() {
	std::optional<std::size_t> current;
	if (model_)
		if (const auto at = std::ranges::find(settings_.models, model_->folder); at != settings_.models.end())
			current = static_cast<std::size_t>(at - settings_.models.begin());

	panel_.set_models(settings_.models, current);
	if (model_)
		panel_.set_status("Ready");
	else
		panel_.set_status(settings_.models.empty() ? "Add a folder with a model to start" : "No model loaded");
}

void MainEditor::set_busy(bool busy) {
	open_button_.setActive(!busy);
	open_button_.redraw();
	panel_.set_busy(busy);
}

void MainEditor::with_path(
	const Chosen& chosen, std::string question, const std::filesystem::path& suggested, bool new_file,
	std::function<void(std::filesystem::path)> then
) {
	if (chosen) {
		if (*chosen)
			then(**chosen);
		return;
	}

	show_messages({chosen.error()});
	prompt_.ask(std::move(question), suggested, [this, new_file, then = std::move(then)](std::filesystem::path path) {
		// No dialog asked whether to replace it.
		std::error_code error;
		if (new_file && std::filesystem::exists(path, error))
			return show_messages({utf8(path) + " already exists"});

		then(std::move(path));
	});
}

void MainEditor::show_messages(std::vector<std::string> messages) {
	messages_ = std::move(messages);
	resized();
}

void* MainEditor::native_window() const {
	return window() ? window()->nativeHandle() : nullptr;
}

} // namespace harmonyrl::standalone
