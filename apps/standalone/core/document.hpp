#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <harmonyrl/harmonyrl.hpp>
#include <harmonyrl/ingest.hpp>
#include <harmonyrl/sheet.hpp>

#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// Names of the chords sounding in `bars` of `sheet`, the bars apart by |.
std::string chord_names(const LeadSheet& sheet, const BarRange& bars);

/// A lead sheet.
class Document {
public:
	Document(SheetImport imported, std::filesystem::path source);

	const LeadSheet& sheet() const { return sheet_; }
	const std::filesystem::path& source() const { return source_; }
	/// What reading the file left out or changed.
	const std::vector<std::string>& notices() const { return notices_; }
	/// Where Save writes, once a path was chosen.
	const std::optional<std::filesystem::path>& save_path() const { return save_path_; }
	/// Whether the sheet changed since it was read or saved.
	bool dirty() const { return dirty_; }

	/// Takes `candidates` in place of any earlier ones, and shows the 1st.
	void offer(std::vector<LeadSheet> candidates);
	const std::vector<LeadSheet>& candidates() const { return candidates_; }
	/// Shows candidate `index`, counted from 1, or the sheet itself if 0.
	void show(std::size_t index) { shown_ = index; }
	std::size_t shown() const { return shown_; }
	const LeadSheet& shown_sheet() const { return shown_ == 0 ? sheet_ : candidates_[shown_ - 1]; }
	/// Replaces the sheet with thee one shown, and drops the candidates.
	void keep();
	/// Drops the candidates.
	void discard();

	/// Writes the sheet to `path` as its suffix says, and keeps `path` for Save.
	Expected<void> save(const std::filesystem::path& path);
	/// Writes the sheet to `path` as its suffix says.
	Expected<void> write(const std::filesystem::path& path) const;

private:
	LeadSheet sheet_;
	std::filesystem::path source_;
	std::vector<std::string> notices_;
	std::optional<std::filesystem::path> save_path_;

	bool dirty_ = false;
	std::vector<LeadSheet> candidates_;
	std::size_t shown_ = 0;
};

} // namespace harmonyrl::standalone
