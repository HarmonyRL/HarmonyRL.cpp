#include "core/document.hpp"

#include <expected>
#include <format>
#include <utility>

#include <harmonyrl/render.hpp>

namespace harmonyrl::standalone {

Document::Document(SheetImport imported, std::filesystem::path source)
	: sheet_(std::move(imported.sheet)), source_(std::move(source)), notices_(std::move(imported.warnings)) {
	if (imported.approximated.empty())
		return;

	std::string bars;
	for (const auto bar : imported.approximated)
		bars += std::format("{}{}", bars.empty() ? "" : ", ", bar + 1);

	notices_.push_back(
		std::format(
			"{} {}: chord symbols rounded to the nearest chord the model knows",
			imported.approximated.size() == 1 ? "Bar" : "Bars", bars
		)
	);
}

Expected<void> Document::save(const std::filesystem::path& path) {
	if (auto written = write(path); !written)
		return written;

	save_path_ = path;

	return {};
}

Expected<void> Document::write(const std::filesystem::path& path) const {
	if (auto written = write_lead_sheet(sheet_, path); !written)
		return std::unexpected(written.error().message);

	return {};
}

} // namespace harmonyrl::standalone
