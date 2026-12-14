#pragma once

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <visage/app.h>
#include <visage/graphics.h>
#include <visage/ui.h>
#include <visage/widgets.h>

#include <harmonyrl/harmonyrl.hpp>

#include "core/dialogs.hpp"
#include "core/document.hpp"
#include "core/engraving.hpp"
#include "core/expected.hpp"
#include "core/settings.hpp"
#include "core/worker.hpp"
#include "ui/panel.hpp"
#include "ui/path_prompt.hpp"
#include "ui/save_prompt.hpp"
#include "ui/setup_view.hpp"
#include "ui/sheet_view.hpp"

namespace harmonyrl::standalone {

/// The app window.
class MainEditor : public visage::ApplicationWindow {
public:
	/// An editor with the font and Verovio data in `resources`.
	static Expected<std::unique_ptr<MainEditor>> create(const std::filesystem::path& resources);
	/// Stops a download that goes on.
	~MainEditor() override;

	/// Reads `file` and shows its lead sheet, or says in the message line why it cannot.
	void open(const std::filesystem::path& file);

	void resized() override;
	void draw(visage::Canvas& canvas) override;
	bool receivesDragDropFiles() override { return true; }
	void dropFiles(const std::vector<std::string>& paths) override;
	bool keyPress(const visage::KeyEvent& e) override;

private:
	/// A loaded model and the folder it came from.
	struct Model {
		std::filesystem::path folder;
		HarmonyRL harmonizer;
	};

	MainEditor(Engraver engraver, visage::Font font);

	void choose_and_open();
	/// Saves the sheet, then calls `then` if it was saved.
	void save(std::function<void()> then);
	void export_midi();
	/// Calls `then` once there are no changes to lose, asking whether to save any.
	void without_changes(std::function<void()> then);
	/// Whether the window may close now; if not, asks about the changes to be lost.
	bool may_close();

	/// Generates chords on the worker for `bars`, or for the whole sheet, and offers the candidates.
	void generate(std::optional<BarRange> bars);
	void show_candidate(std::size_t index);
	void keep_candidate();
	void discard_candidates();
	/// Shows the chords of the document, after they changed.
	void show_chords();

	void add_model();
	/// Downloads the model `name` with `token` on the worker, then loads it.
	void download(std::string name, std::string token);
	/// Loads the model in `folder` on the worker, and adds it to the settings once it loads.
	void load_model(std::filesystem::path folder);
	void show_model_state();
	/// Brings the title and the buttons up to date.
	void update_controls();

	/// Passes on the path `chosen` in a file dialog, or one typed in answer to `question` if no dialog opened,
	/// which must not name an existing file if `new_file`.
	void with_path(
		const Chosen& chosen, std::string question, const std::filesystem::path& suggested, bool new_file,
		std::function<void(std::filesystem::path)> then
	);
	void show_messages(std::vector<std::string> messages);
	void* native_window() const;

	Engraver engraver_;
	visage::Font font_;
	std::optional<Document> document_;
	std::string summary_;
	std::vector<std::string> messages_;
	visage::UiButton open_button_;
	visage::UiButton save_button_;
	visage::UiButton export_button_;
	visage::ScrollableFrame scroll_;
	SheetView sheet_;
	Settings settings_;
	std::optional<Model> model_;
	Panel panel_;
	SetupView setup_;
	PathPrompt prompt_;
	SavePrompt save_prompt_;
	bool closing_ = false;
	/// Read by the worker, to stop a download.
	std::atomic<bool> stop_download_ = false;
	// Last, so that it waits for its job before the rest goes.
	Worker worker_;
};

} // namespace harmonyrl::standalone
