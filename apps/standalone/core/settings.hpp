#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// Model folders the user added, and the one last loaded.
struct Settings {
	std::vector<std::filesystem::path> models;
	std::optional<std::filesystem::path> last_model;
};

/// Folder of the settings file: `%APPDATA%/HarmonyRL`, `~/Library/Application Support/HarmonyRL`, or
/// `$XDG_CONFIG_HOME/harmonyrl` (`~/.config/harmonyrl` without it).
Expected<std::filesystem::path> config_dir();

/// The saved settings, empty if none were saved yet.
Expected<Settings> load_settings();

/// Saves `settings` for `load_settings`.
Expected<void> save_settings(const Settings& settings);

} // namespace harmonyrl::standalone
