#pragma once

#include <filesystem>
#include <functional>
#include <string>

#include <visage/graphics.h>
#include <visage/ui.h>
#include <visage/widgets.h>

namespace harmonyrl::standalone {

/// A box over the window for typing a path, for where no file dialog opens.
class PathPrompt : public visage::Frame {
public:
	explicit PathPrompt(const visage::Font& font);

	/// Shows `question` with `suggested` typed in, and gives `answer` the path on OK.
	void
	ask(std::string question, const std::filesystem::path& suggested,
		std::function<void(std::filesystem::path)> answer);

	void resized() override;
	void draw(visage::Canvas& canvas) override;

private:
	void finish(bool accepted);

	visage::Font font_;
	std::string question_;
	std::function<void(std::filesystem::path)> answer_;
	visage::TextEditor field_;
	visage::UiButton ok_;
	visage::UiButton cancel_;
};

} // namespace harmonyrl::standalone
