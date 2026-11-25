#pragma once

#include <filesystem>

#include "harmonyrl/error.hpp"
#include "harmonyrl/harmonyrl.hpp"
#include "harmonyrl/models.hpp"

namespace harmonyrl::detail {

/// The config.json of a model in `directory`, if its vocabulary is the one of this code.
Result<models::PolicyConfig> read_policy_config(const std::filesystem::path& directory);

/// The generation_config.json of a model in `directory`, or the defaults if it has none.
Result<GenerationConfig> read_generation_config(const std::filesystem::path& directory);

} // namespace harmonyrl::detail
