#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <harmonyrl/ingest.hpp>
#include <harmonyrl/sheet.hpp>

#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// A lead sheet read from a file, and where Save writes it.
class Document {
public:
	Document(SheetImport imported, std::filesystem::path source);

	const LeadSheet& sheet() const { return sheet_; }
	const std::filesystem::path& source() const { return source_; }
	/// What reading the file left out or changed.
	const std::vector<std::string>& notices() const { return notices_; }
	/// Where Save writes, once a path was chosen.
	const std::optional<std::filesystem::path>& save_path() const { return save_path_; }

	/// Writes the sheet to `path` as its suffix says, and keeps `path` for Save.
	Expected<void> save(const std::filesystem::path& path);
	/// Writes the sheet to `path` as its suffix says.
	Expected<void> write(const std::filesystem::path& path) const;

private:
	LeadSheet sheet_;
	std::filesystem::path source_;
	std::vector<std::string> notices_;
	std::optional<std::filesystem::path> save_path_;
};

} // namespace harmonyrl::standalone
