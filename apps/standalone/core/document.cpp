#include "core/document.hpp"

#include <expected>
#include <format>
#include <utility>

#include <harmonyrl/render.hpp>

namespace harmonyrl::standalone {

std::string chord_names(const LeadSheet& sheet, const BarRange& bars) {
	std::string names;
	const auto add = [&](const std::string& name) { names += names.empty() ? name : " " + name; };

	auto bar = 0;
	for (const auto& part : sheet.parts) {
		const auto& melody = part.melody;
		const auto length = melody.meter.bar_eighths();

		for (auto start = 0; start < melody.length; start += length, bar++) {
			if (bar < bars.start || bar >= bars.stop)
				continue;
			if (bar > bars.start)
				add("|");
			if (!part.chords)
				continue;

			auto at = 0;
			for (const auto& event : *part.chords) {
				if (at < start + length && at + event.duration > start)
					add(event.chord ? chord_name(*event.chord, melody.key_at(at)) : "N.C.");

				at += event.duration;
			}
		}
	}

	return names;
}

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

void Document::offer(std::vector<LeadSheet> candidates) {
	candidates_ = std::move(candidates);
	shown_ = candidates_.empty() ? 0 : 1;
}

void Document::keep() {
	if (shown_sheet() != sheet_) {
		sheet_ = std::move(candidates_[shown_ - 1]);
		dirty_ = true;
	}

	discard();
}

void Document::discard() {
	candidates_.clear();
	shown_ = 0;
}

Expected<void> Document::save(const std::filesystem::path& path) {
	if (auto written = write(path); !written)
		return written;

	save_path_ = path;
	dirty_ = false;

	return {};
}

Expected<void> Document::write(const std::filesystem::path& path) const {
	if (auto written = write_lead_sheet(sheet_, path); !written)
		return std::unexpected(written.error().message);

	return {};
}

} // namespace harmonyrl::standalone
