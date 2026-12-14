#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <harmonyrl/harmonyrl.hpp>
#include <visage/graphics.h>
#include <visage/ui.h>
#include <visage/widgets.h>

#include "core/expected.hpp"
#include "ui/candidate_list.hpp"

namespace harmonyrl::standalone {

/// The side panel: the model, how it generates and for which bars, and the candidates it generated.
class Panel : public visage::Frame {
public:
	static constexpr float WIDTH = 280;

	explicit Panel(const visage::Font& font);

	/// Lists `models` by folder name, with `current` chosen if one is.
	void set_models(const std::vector<std::filesystem::path>& models, std::optional<std::size_t> current);
	void set_status(std::string status);
	void set_temperature(float temperature);
	/// Offers to regenerate `bars`.
	void set_selection(const std::optional<BarRange>& bars);
	/// Lists candidates by `names` with `shown` chosen, or hides the list if there are none.
	void set_candidates(std::vector<std::string> names, std::size_t shown);
	/// Lets models be chosen, and chords generated.
	void allow(bool models, bool generation);

	/// The options typed in, or which of them is wrong.
	Expected<SheetOptions> options() const;

	void resized() override;
	void draw(visage::Canvas& canvas) override;

	/// Called with the index of the model chosen in the list.
	std::function<void(std::size_t)> on_model;
	std::function<void()> on_add_model;
	std::function<void()> on_download;
	std::function<void()> on_generate;
	std::function<void()> on_regenerate;
	/// Called with the index of the candidate chosen in the list.
	std::function<void(std::size_t)> on_candidate;
	std::function<void()> on_keep;
	std::function<void()> on_discard;

private:
	void show_models();

	visage::Font font_;
	std::vector<std::string> names_;
	std::string status_;
	std::optional<BarRange> bars_;
	bool can_generate_ = false;
	visage::UiButton model_button_;
	visage::UiButton add_button_;
	visage::UiButton download_button_;
	visage::TextEditor temperature_;
	visage::TextEditor candidates_;
	visage::TextEditor seed_;
	visage::UiButton regenerate_button_;
	visage::UiButton generate_button_;
	visage::ScrollableFrame scroll_;
	CandidateList list_;
	visage::UiButton discard_button_;
	visage::UiButton keep_button_;
};

} // namespace harmonyrl::standalone
