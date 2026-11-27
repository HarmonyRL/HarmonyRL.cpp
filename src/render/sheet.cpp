#include "harmonyrl/render.hpp"

#include <format>

#include "render/midi.hpp"
#include "schema/validate.hpp"

namespace harmonyrl {

Result<void> write_lead_sheet(const LeadSheet& sheet, const std::filesystem::path& path) {
	if (auto valid = detail::validate(sheet); !valid)
		return valid;

	const auto extension = path.extension().u8string();
	std::string suffix(extension.begin(), extension.end());

	for (auto& letter : suffix)
		if (letter >= 'A' && letter <= 'Z')
			letter += 'a' - 'A';

	if (suffix == ".mid" || suffix == ".midi")
		return detail::write_midi(sheet, path);

	return detail::file_error(std::format("unsupported file type '{}'", suffix));
}

} // namespace harmonyrl
