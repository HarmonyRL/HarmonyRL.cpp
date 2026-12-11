#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <visage/graphics.h>
#include <visage/ui.h>
#include <visage/widgets.h>

namespace harmonyrl::standalone {

/// The side panel: which model generates, and whether it is ready.
class Panel : public visage::Frame {
public:
	static constexpr float WIDTH = 280;

	explicit Panel(const visage::Font& font);

	/// Lists `models` by folder name, with `current` chosen if one is.
	void set_models(const std::vector<std::filesystem::path>& models, std::optional<std::size_t> current);
	void set_status(std::string status);
	/// Keeps the buttons from being pressed while `busy`.
	void set_busy(bool busy);

	void resized() override;
	void draw(visage::Canvas& canvas) override;

	/// Called with the index of the model chosen in the list.
	std::function<void(std::size_t)> on_model;
	std::function<void()> on_add_model;

private:
	void show_models();

	visage::Font font_;
	std::vector<std::string> names_;
	std::string status_;
	visage::UiButton model_button_;
	visage::UiButton add_button_;
};

} // namespace harmonyrl::standalone
