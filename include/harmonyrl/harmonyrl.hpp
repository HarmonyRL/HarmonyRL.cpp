#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/models.hpp"
#include "harmonyrl/sheet.hpp"

namespace harmonyrl {

/// Most bars 1 `harmonize` call harmonizes.
inline constexpr int MAX_BARS = 32;

/// Most candidates 1 call returns.
inline constexpr int MAX_CANDIDATES = 16;

/// Most bars of chords already chosen that a window of a long part repeats as context.
inline constexpr int MAX_OVERLAP = 8;

/// Defaults that the options of a call override.
struct GenerationConfig {
	float temperature = 1.0f;
	/// Drafts per candidate when filling bars, of which 1 is kept by how well it leads into the chords after.
	int pool = 8;
	/// Repeats of earlier results allowed before a call returns fewer candidates than asked.
	int max_duplicates = 1;
};

/// Bars `start` up to but not including `stop`, counted from 0.
struct BarRange {
	int start;
	int stop;
};

/// Options of `HarmonyRL::harmonize`.
struct HarmonizeOptions {
	/// Chords to keep outside `bars`. Without them the whole melody is harmonized.
	std::optional<std::vector<ChordEvent>> chords = {};
	/// Bars to fill within `chords`, all of them if not given.
	std::optional<BarRange> bars = {};
	int candidates = 1;
	std::optional<std::uint64_t> seed = {};
	std::optional<float> temperature = {};
	std::optional<int> pool = {};
	std::optional<int> max_duplicates = {};
};

/// Options of `HarmonyRL::harmonize_sheet`.
struct SheetOptions {
	/// Bars to fill, counted across the parts from 0, all of them if not given.
	std::optional<BarRange> bars = {};
	int candidates = 1;
	std::optional<std::uint64_t> seed = {};
	/// Bars before and after each window of a long part that it reads as context.
	int overlap = 4;
	std::optional<float> temperature = {};
	std::optional<int> pool = {};
	std::optional<int> max_duplicates = {};
};

/// A chord policy with the settings it generates with by default.
class HarmonyRL {
public:
	/// Opens a model directory: its ONNX graphs, config.json, and generation_config.json if there is one.
	static Result<HarmonyRL> from_pretrained(const std::filesystem::path& directory);

	/// Up to `candidates` harmonizations of `melody`, whole or only `bars` within `chords`.
	Result<std::vector<std::vector<ChordEvent>>>
	harmonize(const Melody& melody, const HarmonizeOptions& options = {}) const;

	/// Up to `candidates` different harmonizations of `sheet`, whole or only `bars`.
	Result<std::vector<LeadSheet>> harmonize_sheet(const LeadSheet& sheet, const SheetOptions& options = {}) const;

	/// Settings for the options a call leaves out, checked when a call uses them.
	GenerationConfig generation_config;

private:
	HarmonyRL(models::ChordPolicy policy, GenerationConfig generation_config);

	models::ChordPolicy policy_;
};

} // namespace harmonyrl
