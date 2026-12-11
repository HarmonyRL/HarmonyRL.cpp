#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// The path chosen in a file dialog, none if it was canceled, or why the dialog could not open.
using Chosen = Expected<std::optional<std::filesystem::path>>;

/// Asks for a MIDI or MusicXML file to open, over the native window `parent`.
Chosen open_dialog(void* parent);

/// Asks for a folder, over the native window `parent`.
Chosen folder_dialog(void* parent);

/// Asks where to write a file of `type` (such as "MIDI"), suggesting `suggested`, whose suffix gives the filter.
Chosen save_dialog(void* parent, const std::string& type, const std::filesystem::path& suggested);

} // namespace harmonyrl::standalone
