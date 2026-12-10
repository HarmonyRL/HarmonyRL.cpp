#pragma once

#include <filesystem>
#include <memory>

#include <visage/app.h>
#include <visage/graphics.h>
#include <visage/ui.h>

#include "engraving.hpp"
#include "expected.hpp"
#include "sheet_view.hpp"

namespace harmonyrl::standalone {

/// The app window, showing a lead sheet in a scrolling view.
class MainEditor : public visage::ApplicationWindow {
public:
	/// An editor with the font and Verovio data in `resources`.
	static Expected<std::unique_ptr<MainEditor>> create(const std::filesystem::path& resources);

	/// Reads `file` and shows its lead sheet.
	Expected<void> open(const std::filesystem::path& file);

	void resized() override;
	void draw(visage::Canvas& canvas) override;

private:
	MainEditor(Engraver engraver, visage::Font font);

	Engraver engraver_;
	visage::ScrollableFrame scroll_;
	SheetView sheet_;
};

} // namespace harmonyrl::standalone
