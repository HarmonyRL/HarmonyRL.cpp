#include "main_editor.hpp"

#include <expected>
#include <fstream>
#include <ios>
#include <sstream>
#include <string>
#include <utility>

#include <harmonyrl/ingest.hpp>

namespace harmonyrl::standalone {

namespace {

constexpr float FONT_SIZE = 14;
constexpr unsigned BACKGROUND = 0xffffffff;

Expected<visage::Font> load_font(const std::filesystem::path& path) {
	std::ostringstream data;
	if (!(data << std::ifstream{path, std::ios::binary}.rdbuf())) {
		const auto name = path.u8string();
		return std::unexpected("cannot read the font " + std::string{name.begin(), name.end()});
	}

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

	auto font = load_font(resources / "NotoSansKR.ttf");
	if (!font)
		return std::unexpected(font.error());

	return std::unique_ptr<MainEditor>{new MainEditor{std::move(*engraver), std::move(*font)}};
}

MainEditor::MainEditor(Engraver engraver, visage::Font font) : engraver_(std::move(engraver)), sheet_(std::move(font)) {
	addChild(scroll_);
	scroll_.addScrolledChild(sheet_);
}

Expected<void> MainEditor::open(const std::filesystem::path& file) {
	const auto imported = read_lead_sheet(file);
	if (!imported)
		return std::unexpected(imported.error().message);

	auto lines = engraver_.engrave(imported->sheet);
	if (!lines)
		return std::unexpected(lines.error());

	if (auto shown = sheet_.set_sheet(imported->sheet, std::move(*lines)); !shown)
		return shown;

	resized();

	return {};
}

void MainEditor::resized() {
	scroll_.setBounds(0, 0, width(), height());
	sheet_.setBounds(0, 0, width(), sheet_.height_for(width()));
}

void MainEditor::draw(visage::Canvas& canvas) {
	canvas.setColor(BACKGROUND);
	canvas.fill(0, 0, width(), height());
}

} // namespace harmonyrl::standalone
