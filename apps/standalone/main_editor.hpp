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

#include "dialogs.hpp"
#include "document.hpp"
#include "engraving.hpp"
#include "expected.hpp"
#include "path_prompt.hpp"
#include "sheet_view.hpp"

namespace harmonyrl::standalone {

/// The app window: a toolbar, a lead sheet in a scrolling view, and a message line.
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
	MainEditor(Engraver engraver, visage::Font font);

	void choose_and_open();
	void save();
	void export_midi();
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
	PathPrompt prompt_;
};

} // namespace harmonyrl::standalone
