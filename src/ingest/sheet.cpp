#include "harmonyrl/ingest.hpp"

#include <format>

#include "ingest/midi.hpp"
#include "ingest/musicxml.hpp"
#include "schema/validate.hpp"

namespace harmonyrl {

Result<SheetImport> read_lead_sheet(const std::filesystem::path& path, const ReadOptions& options) {
	const auto extension = path.extension().u8string();
	std::string suffix(extension.begin(), extension.end());

	for (auto& letter : suffix)
		if (letter >= 'A' && letter <= 'Z')
			letter += 'a' - 'A';

	if (suffix == ".musicxml" || suffix == ".xml")
		return detail::lead_sheet_from_musicxml(path, options);
	if (suffix == ".mid" || suffix == ".midi")
		return detail::lead_sheet_from_midi(path, options);

	return detail::file_error(std::format("unsupported file type '{}'", suffix));
}

} // namespace harmonyrl
