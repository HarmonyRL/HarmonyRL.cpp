#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace harmonyrl::standalone {

/// `path` in UTF-8.
std::string utf8(const std::filesystem::path& path);

/// The path that `text` names in UTF-8.
std::filesystem::path path_of(std::string_view text);

} // namespace harmonyrl::standalone
