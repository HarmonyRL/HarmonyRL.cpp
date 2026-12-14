#include "ui/main_editor.hpp"

#include <algorithm>
#include <chrono>
#include <expected>
#include <format>
#include <fstream>
#include <ios>
#include <sstream>
#include <system_error>
#include <utility>

#include <harmonyrl/error.hpp>
#include <harmonyrl/ingest.hpp>
#include <harmonyrl/sheet.hpp>
#include <visage/utils.h>

#include "core/download.hpp"
#include "core/labels.hpp"
#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

constexpr float FONT_SIZE = 14;
constexpr float TOOLBAR = 44;
constexpr float PADDING = 8;
constexpr float BUTTON_HEIGHT = 28;
constexpr float MESSAGE_ROW = 22;
constexpr std::size_t MESSAGE_ROWS = 4;
/// Between updates of a download, which curl reports many times a second.
constexpr auto PROGRESS_INTERVAL = std::chrono::milliseconds{100};

constexpr unsigned BACKGROUND = 0xffffffff;
constexpr unsigned BAR = 0xfff1f3f4;
constexpr unsigned BORDER = 0xffdadce0;
constexpr unsigned TEXT = 0xff202124;
constexpr unsigned MESSAGE_BACKGROUND = 0xfffff8e1;

void set_active(visage::UiButton& button, bool active) {
	button.setActive(active);
	// Visage draws a button's new state only when asked to.
	button.redraw();
}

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

} // namespace

Expected<std::unique_ptr<MainEditor>> MainEditor::create(const std::filesystem::path& resources) {
	auto engraver = Engraver::create(resources);
	if (!engraver)
		return std::unexpected(engraver.error());

	auto font = load_font(resources / "NotoSansKR.otf");
	if (!font)
		return std::unexpected(font.error());

	return std::unique_ptr<MainEditor>{new MainEditor{std::move(*engraver), std::move(*font)}};
}

MainEditor::MainEditor(Engraver engraver, visage::Font font)
	: engraver_(std::move(engraver)), font_(font), open_button_("Open", font), save_button_("Save", font),
	  export_button_("Export MIDI", font), sheet_(font), panel_(font), setup_(font), prompt_(font), save_prompt_(font) {
	setTitle("HarmonyRL");
	// Takes the keys that no text field does.
	setAcceptsKeystrokes(true);
	onCloseRequested() = [this] { return may_close(); };

	open_button_.onToggle() = [this](visage::Button*, bool) { without_changes([this] { choose_and_open(); }); };
	save_button_.onToggle() = [this](visage::Button*, bool) { save([] {}); };
	export_button_.onToggle() = [this](visage::Button*, bool) { export_midi(); };
	for (auto* button : {&open_button_, &save_button_, &export_button_})
		button->drawBorderWhenInactive(true);

	addChild(open_button_);
	addChild(save_button_);
	addChild(export_button_);
	addChild(scroll_);
	scroll_.addScrolledChild(sheet_);
	addChild(panel_);
	addChild(setup_, false);
	addChild(prompt_, false);
	addChild(save_prompt_, false);

	panel_.on_model = [this](std::size_t index) { load_model(settings_.models[index]); };
	panel_.on_add_model = [this] { add_model(); };
	panel_.on_download = [this] { setup_.show(models_dir()); };
	panel_.on_generate = [this] { generate({}); };
	panel_.on_regenerate = [this] { generate(sheet_.selection()); };
	panel_.on_candidate = [this](std::size_t index) { show_candidate(index); };
	panel_.on_keep = [this] { keep_candidate(); };
	panel_.on_discard = [this] { discard_candidates(); };

	setup_.on_folder = [this] { add_model(); };
	setup_.on_download = [this](std::string name, std::string token) { download(std::move(name), std::move(token)); };
	setup_.on_cancel = [this] { stop_download_ = true; };

	sheet_.on_selection = [this](const auto& bars) { panel_.set_selection(bars); };

	if (auto loaded = load_settings())
		settings_ = std::move(*loaded);
	else
		show_messages({loaded.error()});

	show_model_state();
	if (settings_.last_model)
		load_model(*settings_.last_model);
	if (settings_.models.empty())
		setup_.show(models_dir());
}

MainEditor::~MainEditor() {
	stop_download_ = true;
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
	panel_.set_candidates({}, 0);
	update_controls();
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
	setup_.setBounds(0, 0, width(), height());
	prompt_.setBounds(0, 0, width(), height());
	save_prompt_.setBounds(0, 0, width(), height());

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
	if (setup_.isVisible() || prompt_.isVisible() || save_prompt_.isVisible() || worker_.busy())
		return;

	without_changes([this, file = path_of(paths.front())] { open(file); });
}

bool MainEditor::keyPress(const visage::KeyEvent& e) {
	if (e.keyCode() != visage::KeyCode::Escape)
		return false;

	sheet_.clear_selection();

	return true;
}

void MainEditor::choose_and_open() {
	with_path(open_dialog(native_window()), "Path of the file to open", {}, false, [this](auto path) { open(path); });
}

void MainEditor::save(std::function<void()> then) {
	const auto write = [this, then = std::move(then)](const std::filesystem::path& path) {
		if (auto saved = document_->save(path); !saved)
			return show_messages({"Cannot save: " + saved.error()});

		show_messages({"Saved to " + utf8(path)});
		update_controls();
		then();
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

void MainEditor::without_changes(std::function<void()> then) {
	if (!document_ || !document_->dirty())
		return then();

	save_prompt_.ask(
		std::format("Save the changes to {}?", utf8(document_->source().filename())),
		[this, then = std::move(then)](bool save_first) {
			if (save_first)
				save(then);
			else
				then();
		}
	);
}

bool MainEditor::may_close() {
	if (closing_ || !document_ || !document_->dirty())
		return true;

	without_changes([this] {
		closing_ = true;
		close();
	});

	return false;
}

void MainEditor::generate(std::optional<BarRange> bars) {
	auto options = panel_.options();
	if (!options)
		return show_messages({options.error()});
	options->bars = bars;

	discard_candidates();
	show_messages({});
	panel_.set_status("Generating\u2026");

	auto generated = std::make_shared<std::optional<Result<std::vector<LeadSheet>>>>();
	worker_.run(
		[&harmonizer = model_->harmonizer, sheet = document_->sheet(), options = *options, generated] {
			generated->emplace(harmonizer.harmonize_sheet(sheet, options));
		},
		[this, bars, generated] {
			show_model_state();

			auto& candidates = **generated;
			if (!candidates)
				return show_messages({"Cannot generate chords: " + candidates.error().message});

			document_->offer(std::move(*candidates));
			panel_.set_candidates(candidate_names(*document_, bars), document_->shown());
			show_chords();
		}
	);
	update_controls();
}

void MainEditor::show_candidate(std::size_t index) {
	document_->show(index);
	show_chords();
}

void MainEditor::keep_candidate() {
	document_->keep();
	panel_.set_candidates({}, 0);
	show_chords();
}

void MainEditor::discard_candidates() {
	document_->discard();
	panel_.set_candidates({}, 0);
	show_chords();
}

void MainEditor::show_chords() {
	if (auto shown = sheet_.show_chords(document_->shown_sheet(), document_->sheet()); !shown)
		show_messages({shown.error()});

	update_controls();
	resized();
}

void MainEditor::add_model() {
	with_path(folder_dialog(native_window()), "Path of the model folder", {}, false, [this](auto folder) {
		setup_.setVisible(false);
		load_model(std::move(folder));
	});
}

void MainEditor::download(std::string name, std::string token) {
	auto folder = models_dir();
	if (!folder)
		return setup_.set_status(folder.error());

	stop_download_ = false;
	setup_.set_downloading(true);
	setup_.set_status("Connecting to Hugging Face\u2026");

	auto downloaded = std::make_shared<std::optional<Expected<std::filesystem::path>>>();
	worker_.run(
		[this, name = std::move(name), token = std::move(token), folder = std::move(*folder), downloaded] {
			auto shown = std::chrono::steady_clock::time_point{};
			downloaded->emplace(download_model(name, token, folder, [&](const Progress& progress) {
				// Before any bytes come, the status still says it connects.
				if (const auto now = std::chrono::steady_clock::now();
					progress.received > 0 && now - shown >= PROGRESS_INTERVAL) {
					shown = now;
					worker_.post([this, progress] { setup_.show_progress(progress); });
				}

				return !stop_download_;
			}));
		},
		[this, downloaded] {
			setup_.set_downloading(false);

			if (auto& result = **downloaded; !result)
				setup_.set_status(result.error());
			else {
				// The box stays open for the other models.
				setup_.set_status(
					utf8(result->filename()) + " is downloaded. Download another model, or close this box to start."
				);
				load_model(std::move(*result));
			}

			update_controls();
		}
	);
	update_controls();
}

void MainEditor::load_model(std::filesystem::path folder) {
	folder = folder.lexically_normal();
	if (!folder.has_filename())
		folder = folder.parent_path();

	auto loaded = std::make_shared<std::optional<Result<HarmonyRL>>>();
	panel_.set_status("Loading " + utf8(folder.filename()) + "\u2026");

	worker_.run(
		[folder, loaded] { loaded->emplace(HarmonyRL::from_pretrained(folder)); },
		[this, folder, loaded] {
			if (auto& result = **loaded; !result)
				show_messages({std::format("Cannot load the model in {}: {}", utf8(folder), result.error().message)});
			else {
				model_.emplace(folder, std::move(*result));
				panel_.set_temperature(model_->harmonizer.generation_config.temperature);
				if (std::ranges::find(settings_.models, folder) == settings_.models.end())
					settings_.models.push_back(folder);
				settings_.last_model = folder;

				if (auto saved = save_settings(settings_); !saved)
					show_messages({saved.error()});
			}

			show_model_state();
		}
	);
	update_controls();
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
		panel_.set_status(settings_.models.empty() ? "Add or download a model to start" : "No model loaded");

	update_controls();
}

void MainEditor::update_controls() {
	const auto idle = !worker_.busy();
	// What is saved is always what the sheet shows.
	const auto savable = document_ && document_->shown() == 0;

	set_active(open_button_, idle);
	set_active(save_button_, savable);
	set_active(export_button_, savable);
	panel_.allow(idle, idle && document_ && model_);
	setup_.allow(idle);

	if (document_)
		setTitle(
			std::format(
				"{}HarmonyRL \u2014 {}", document_->dirty() ? "\u2022 " : "", utf8(document_->source().filename())
			)
		);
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
