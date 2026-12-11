#include "core/paths.hpp"

namespace harmonyrl::standalone {

std::string utf8(const std::filesystem::path& path) {
	const auto text = path.u8string();
	return {reinterpret_cast<const char*>(text.data()), text.size()};
}

std::filesystem::path path_of(std::string_view text) {
	return std::u8string{reinterpret_cast<const char8_t*>(text.data()), text.size()};
}

} // namespace harmonyrl::standalone
