#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// The models on Hugging Face, each `CloudHolic/harmonyrl-<name>`.
inline constexpr std::array<std::string_view, 3> MODEL_NAMES{"base", "smooth", "chromatic"};

/// How much of a file of a model has come.
struct Progress {
	std::string file;
	std::uint64_t received = 0;
	/// 0 while unknown.
	std::uint64_t total = 0;
};

/// The folder in `models_dir` that `download_model` puts model `name` in.
std::filesystem::path model_folder(const std::filesystem::path& models_dir, std::string_view name);

/// Downloads model `name` with the access `token` to its `model_folder`, replacing any model there, and gives that
/// folder. Calls `progress` as the files come, and stops if it returns false.
Expected<std::filesystem::path> download_model(
	std::string_view name, const std::string& token, const std::filesystem::path& models_dir,
	const std::function<bool(const Progress&)>& progress
);

} // namespace harmonyrl::standalone
