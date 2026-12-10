#pragma once

#include <filesystem>
#include <memory>
#include <random>
#include <span>
#include <vector>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/melody.hpp"

namespace harmonyrl::models {

/// Settings in config.json that change how a policy is run.
struct PolicyConfig {
	/// No chord only as the 1st event, within the pickup bar of the melody.
	bool restrict_no_chord = false;
};

/// How `ChordPolicy::generate` picks each value.
struct GenerateOptions {
	float temperature = 1.0f;
	/// Picks the most likely value instead of sampling.
	bool greedy = false;
};

/// The policy pi(chord events | melody), run from the ONNX graphs of a model directory.
class ChordPolicy {
public:
	/// Opens encoder.onnx, decoder.onnx, heads.onnx, and config.json in `directory`.
	static Result<ChordPolicy> from_pretrained(const std::filesystem::path& directory);

	ChordPolicy(ChordPolicy&&) noexcept;
	ChordPolicy& operator=(ChordPolicy&&) noexcept;
	~ChordPolicy();

	const PolicyConfig& config() const { return config_; }

	/// `count` harmonizations of `melody` that open with `prefix`, chosen head by head under the action masks.
	Result<std::vector<std::vector<ChordEvent>>> generate(
		const Melody& melody, std::span<const ChordEvent> prefix, int count, const GenerateOptions& options,
		std::mt19937_64& rng
	) const;

	/// Sum of the event log probabilities of each of `harmonizations` of `melody`.
	Result<std::vector<double>>
	log_probs(const Melody& melody, std::span<const std::vector<ChordEvent>> harmonizations) const;

private:
	struct Graphs;

	ChordPolicy(PolicyConfig config, std::unique_ptr<const Graphs> graphs);

	PolicyConfig config_;
	std::unique_ptr<const Graphs> graphs_;
};

} // namespace harmonyrl::models
