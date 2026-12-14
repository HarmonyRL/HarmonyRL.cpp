#include "core/labels.hpp"

#include <algorithm>
#include <cstdint>
#include <format>

#include <harmonyrl/chord.hpp>
#include <harmonyrl/key.hpp>
#include <harmonyrl/render.hpp>
#include <harmonyrl/sheet.hpp>

#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

/// Name of `key`, which a file gives as major or minor, its tonic spelled as chord names spell it.
std::string key_name(const Key& key) {
	const auto tonic = chord_name({.root = 1, .type = 5}, key);
	const auto letters = tonic.size() > 1 && (tonic[1] == 'b' || tonic[1] == '#') ? 2 : 1;

	return tonic.substr(0, letters) + (key.mode == Mode::minor ? " minor" : " major");
}

/// Names of the chords sounding in `bars` of `sheet`, the bars apart by |.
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

} // namespace

std::string summary_of(const Document& document) {
	const auto& sheet = document.sheet();
	const auto& first = sheet.parts.front().melody;

	auto bars = 0;
	for (const auto& part : sheet.parts)
		bars += part.melody.length / part.melody.meter.bar_eighths();

	return std::format(
		"{} \u00b7 {} \u00b7 {}/{} \u00b7 {} bars", utf8(document.source().filename()),
		key_name(first.keys.front().key), first.meter.beats_per_bar, first.meter.beat_unit, bars
	);
}

std::vector<std::string> candidate_names(const Document& document, const std::optional<BarRange>& bars) {
	const auto& sheet = document.sheet();
	const auto has_chords = std::ranges::any_of(sheet.parts, [](const auto& part) { return part.chords.has_value(); });

	std::vector<std::string> names{"Current"};
	if (!has_chords)
		names.front() += " (no chords)";
	else if (bars)
		names.front() += "  " + chord_names(sheet, *bars);

	for (const auto& candidate : document.candidates())
		names.push_back(
			bars ? std::format("{}  {}", names.size(), chord_names(candidate, *bars))
				 : std::format("Candidate {}", names.size())
		);

	return names;
}

std::string progress_of(const Progress& progress) {
	const auto megabytes = [](std::uint64_t bytes) { return static_cast<double>(bytes) / 1e6; };

	if (progress.total == 0)
		return std::format("Downloading {}: {:.1f} MB", progress.file, megabytes(progress.received));

	return std::format(
		"Downloading {}: {:.1f} of {:.1f} MB", progress.file, megabytes(progress.received), megabytes(progress.total)
	);
}

} // namespace harmonyrl::standalone
