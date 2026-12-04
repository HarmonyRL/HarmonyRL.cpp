#include "ingest/musicxml.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <mx/api/ApiCommon.h>
#include <mx/api/Diagnostics.h>
#include <mx/api/MeasureData.h>
#include <mx/api/MusicXml.h>
#include <mx/api/PartData.h>
#include <mx/api/Result.h>
#include <mx/api/ScoreData.h>
#include <mx/api/StaffData.h>

#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/meter.hpp"
#include "harmonyrl/sheet.hpp"
#include "ingest/musicxml/harmony.hpp"
#include "ingest/musicxml/marks.hpp"
#include "ingest/musicxml/measures.hpp"
#include "schema/validate.hpp"

namespace harmonyrl::detail {

namespace {

namespace api = mx::api;

/// Titles that stand for none: the one a lead sheet without a title is written with, and music21's.
constexpr std::array<std::string_view, 2> PLACEHOLDER_TITLES{"HarmonyRL Result", "Music21 Fragment"};

constexpr std::string_view REPEAT_WARNING = "repeats, endings, and jumps are ignored: the melody is read once as "
											"written, and the output has no repeat signs";

/// Mean pitch and count of the notes of `part`, a chord counting as its highest note.
std::pair<double, std::size_t> melody_key(const api::PartData& part) {
	auto sum = 0.0;
	std::size_t count = 0;

	for (const auto& measure : part.measures)
		for (const auto& sound : musicxml::measure_sounds(measure)) {
			sum += sound.pitch;
			count++;
		}

	return {count == 0 ? 0.0 : sum / static_cast<double>(count), count};
}

Result<std::size_t> select_part(const api::ScoreData& score, std::optional<int> part) {
	const auto count = std::ssize(score.parts);
	if (part) {
		if (*part < 0 || *part >= count)
			return file_error(std::format("part {} out of range (0-{})", *part, count - 1));

		return static_cast<std::size_t>(*part);
	}

	std::size_t best = 0;
	auto best_key = melody_key(score.parts.front());

	for (std::size_t index = 1; index < score.parts.size(); index++) {
		const auto key = melody_key(score.parts[index]);
		if (key > best_key) {
			best = index;
			best_key = key;
		}
	}

	return best;
}

bool has_repeats(const api::ScoreData& score) {
	for (const auto& part : score.parts)
		for (const auto& measure : part.measures) {
			for (const auto& barline : measure.barlines)
				if (barline.repeat || barline.ending)
					return true;

			for (const auto& staff : measure.staves)
				for (const auto& direction : staff.directions) {
					for (const auto& type : direction.directionTypes)
						if (type.isSegno() || type.isCoda())
							return true;

					const auto& sound = direction.soundData;
					if (direction.isSoundDataSpecified
						&& (sound.dacapo == api::Bool::yes || !sound.segno.empty() || !sound.dalsegno.empty()
							|| !sound.coda.empty() || !sound.tocoda.empty() || !sound.fine.empty()))
						return true;
				}
		}

	return false;
}

std::optional<std::string> title(const api::ScoreData& score) {
	const auto& text = score.workTitle.empty() ? score.movementTitle : score.workTitle;

	if (text.empty() || std::ranges::contains(PLACEHOLDER_TITLES, text))
		return std::nullopt;

	return text;
}

} // namespace

Result<SheetImport> lead_sheet_from_musicxml(const std::filesystem::path& path, const ReadOptions& options) {
	std::ifstream file{path, std::ios::binary};
	if (!file)
		return file_error("cannot open the MusicXML file");

	// Read in full first: the XML parser sizes its buffer by seeking, which a directory answers with nonsense.
	std::string text;
	try {
		text.assign(std::istreambuf_iterator<char>{file}, {});
	} catch (const std::ios_base::failure& error) {
		return file_error(std::format("cannot read the MusicXML file: {}", error.what()));
	}

	std::istringstream stream{std::move(text)};
	api::Diagnostics diagnostics;
	auto document = api::MusicXml::fromStream(stream, diagnostics);
	if (!document)
		return file_error(std::format("cannot read the MusicXML file: {}", api::formatError(document.error())));

	const auto read = api::getScore(document.value(), diagnostics);
	if (!read)
		return file_error(std::format("cannot read the MusicXML file: {}", api::formatError(read.error())));
	if (auto checked = musicxml::check_chord_symbols(diagnostics); !checked)
		return std::unexpected(std::move(checked).error());

	const auto& score = read.value();
	if (score.parts.empty())
		return file_error("no parts in the MusicXML");
	if (score.ticksPerQuarter <= 0)
		return file_error("no divisions in the MusicXML");

	const auto chosen = select_part(score, options.part);
	if (!chosen)
		return std::unexpected(chosen.error());

	const auto& part = score.parts[*chosen];
	const auto starts = musicxml::measure_starts(part, score.ticksPerQuarter);
	const auto pickup = musicxml::pickup_eighths(part, starts);
	const auto notes = musicxml::read_notes(part, starts, pickup, score.ticksPerQuarter);
	const auto declared = musicxml::declared_key(score, part);
	const auto given = options.key ? options.key : musicxml::stated_key(score, part);
	const auto key =
		given ? *given : estimate_key(notes, declared.transform([](const Key& found) { return found.tonic; }));

	const auto part_list = musicxml::part_starts(part, starts, pickup);
	if (!part_list)
		return std::unexpected(part_list.error());

	const auto written_end = pickup + starts.back();
	const auto marks = musicxml::tempos(score, pickup);
	const auto symbols = musicxml::chord_symbols(part, starts, pickup, score.ticksPerQuarter);
	if (!symbols)
		return std::unexpected(symbols.error());

	std::vector<SheetPart> parts;
	std::vector<int> approximated;
	auto first_bar = 0;

	for (std::size_t index = 0; index < part_list->size(); index++) {
		const auto& [start, meter, section] = (*part_list)[index];
		const auto bar = meter.bar_eighths();
		auto end = 0;
		if (index + 1 < part_list->size())
			end = (*part_list)[index + 1].start;
		else {
			auto last = written_end;
			for (const auto& note : notes)
				last = std::max(last, note.offset());

			const auto rest = last - start;
			end = start + static_cast<int>(Fraction{rest.numerator(), rest.denominator() * bar}.ceil()) * bar;
		}

		std::vector<Note> part_notes;
		for (const auto& note : notes)
			if (start <= note.onset && note.onset < end)
				part_notes.push_back(
					{note.onset - start, std::min(note.offset(), Fraction{end}) - note.onset, note.pitch}
				);

		auto melody = build_melody(
			std::move(part_notes), meter, {KeySpan{0, key}}, end - start, musicxml::tempo_at(marks, start, meter)
		);
		if (!melody)
			return std::unexpected(std::move(melody).error());

		auto chords = musicxml::part_chords(*symbols, start, end, key);
		for (const auto at : chords.inexact)
			approximated.push_back(first_bar + (at - start) / bar);
		first_bar += (end - start) / bar;

		melody->section = section;
		parts.push_back({std::move(*melody), std::move(chords.events)});
	}

	std::ranges::sort(approximated);
	const auto repeated = std::ranges::unique(approximated);
	approximated.erase(repeated.begin(), repeated.end());

	std::vector<std::string> warnings;
	if (has_repeats(score))
		warnings.emplace_back(REPEAT_WARNING);

	return SheetImport{
		LeadSheet{std::move(parts), title(score)}, declared, std::move(approximated), std::move(warnings)
	};
}

} // namespace harmonyrl::detail
