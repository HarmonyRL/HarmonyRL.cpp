#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include <visage/graphics.h>
#include <visage/ui.h>
#include <visage/widgets.h>

#include "core/download.hpp"
#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// A box over the window for getting a model, from a folder or from Hugging Face.
class SetupView : public visage::Frame {
public:
	explicit SetupView(const visage::Font& font);

	/// Shows the box, for downloads to `models_dir` or with why there can be none.
	void show(Expected<std::filesystem::path> models_dir);
	/// Says how the download goes, with the part of the file done if known.
	void set_status(std::string status, std::optional<float> done = std::nullopt);
	void show_progress(const Progress& progress);
	/// Lets a folder be chosen and a download start.
	void allow(bool idle);
	/// Turns Close into Cancel while a download goes on, and marks the model downloaded after it.
	void set_downloading(bool downloading);

	void resized() override;
	void draw(visage::Canvas& canvas) override;
	void mouseDown(const visage::MouseEvent& e) override;
	bool keyPress(const visage::KeyEvent& e) override;

	std::function<void()> on_folder;
	/// Called with the name of the model chosen and the token typed in.
	std::function<void(std::string, std::string)> on_download;
	std::function<void()> on_cancel;

private:
	float box_x() const;
	float box_y() const;
	/// Left of the download half of the box.
	float download_x() const;
	float choice_y(std::size_t index) const;
	/// Brings the marks of the models downloaded, the download button and the note under the token up to date.
	void show_choice();
	/// Hides the box, or stops the download if one goes on.
	void dismiss();

	visage::Font font_;
	visage::Font title_font_;
	Expected<std::filesystem::path> models_dir_;
	std::size_t chosen_ = 0;
	std::array<bool, MODEL_NAMES.size()> downloaded_{};
	std::optional<float> done_;
	bool idle_ = true;
	bool downloading_ = false;
	visage::Text note_;
	visage::Text status_;
	visage::UiButton folder_;
	visage::TextEditor token_;
	visage::UiButton download_;
	visage::UiButton close_;
};

} // namespace harmonyrl::standalone
