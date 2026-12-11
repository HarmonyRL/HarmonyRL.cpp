#pragma once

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
#include "ui/sheet_view.hpp"

namespace harmonyrl::standalone {

/// The app window.
class MainEditor : public visage::ApplicationWindow {
public:
	/// An editor with the font and Verovio data in `resources`.
	static Expected<std::unique_ptr<MainEditor>> create(const std::filesystem::path& resources);

	/// Reads `file` and shows its lead sheet, or says in the message line why it cannot.
	void open(const std::filesystem::path& file);

	void resized() override;
	void draw(visage::Canvas& canvas) override;
	bool receivesDragDropFiles() override { return true; }
	void dropFiles(const std::vector<std::string>& paths) override;

private:
	/// A loaded model and the folder it came from.
	struct Model {
		std::filesystem::path folder;
		HarmonyRL harmonizer;
	};

	MainEditor(Engraver engraver, visage::Font font);

	void choose_and_open();
	void save();
	void export_midi();

	void add_model();
	/// Loads the model in `folder` on the worker, and adds it to the settings once it loads.
	void load_model(std::filesystem::path folder);
	void show_model_state();
	void set_busy(bool busy);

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
	PathPrompt prompt_;
	// Last, so that it waits for its job before the rest goes.
	Worker worker_;
};

} // namespace harmonyrl::standalone
