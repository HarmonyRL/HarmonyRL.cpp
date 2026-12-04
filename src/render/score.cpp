#include "render/score.hpp"

#include <expected>
#include <format>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <mx/api/BarlineData.h>
#include <mx/api/ClefData.h>
#include <mx/api/DirectionData.h>
#include <mx/api/DurationData.h>
#include <mx/api/KeyData.h>
#include <mx/api/MeasureData.h>
#include <mx/api/MusicXml.h>
#include <mx/api/PartData.h>
#include <mx/api/PositionData.h>
#include <mx/api/RehearsalData.h>
#include <mx/api/Result.h>
#include <mx/api/ScoreData.h>
#include <mx/api/StaffData.h>
#include <mx/api/TempoData.h>
#include <mx/api/TimeChoice.h>
#include <mx/api/TimeSignatureData.h>

#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/meter.hpp"
#include "render/score/harmony.hpp"
#include "render/score/notes.hpp"
#include "render/symbol.hpp"
#include "schema/validate.hpp"

namespace harmonyrl::detail {

namespace {

namespace api = mx::api;

constexpr std::string_view DEFAULT_TITLE = "HarmonyRL Result";

std::string section_label(Section section) {
	switch (section) {
	case Section::intro:
		return "Intro";
	case Section::verse:
		return "Verse";
	case Section::pre_chorus:
		return "Pre-Chorus";
	case Section::chorus:
		return "Chorus";
	case Section::bridge:
		return "Bridge";
	case Section::instrumental:
		return "Instrumental";
	case Section::outro:
		return "Outro";
	}
	std::unreachable();
}

/// The MusicXML mode of `mode`, or for a mode it has no name for, the one with the same key signature.
api::KeyMode key_mode(Mode mode) {
	switch (mode) {
	case Mode::major:
		return api::KeyMode::major;
	case Mode::minor:
	case Mode::harmonic_minor:
		return api::KeyMode::minor;
	case Mode::dorian:
		return api::KeyMode::dorian;
	case Mode::phrygian:
	case Mode::phrygian_dominant:
		return api::KeyMode::phrygian;
	case Mode::lydian:
		return api::KeyMode::lydian;
	case Mode::mixolydian:
		return api::KeyMode::mixolydian;
	case Mode::locrian:
		return api::KeyMode::locrian;
	}
	std::unreachable();
}

/// A barline of `type` closing a measure of `meter`.
api::BarlineData barline(api::BarlineType type, const Meter& meter) {
	api::BarlineData result;
	result.tickTimePosition = meter.bar_eighths() * score::TICKS_PER_EIGHTH;
	result.barlineType = type;
	result.location = api::HorizontalAlignment::right;
	return result;
}

/// A direction in `staff` at `at` ticks from the start of its measure.
api::DirectionData& add_direction(api::StaffData& staff, int at) {
	auto& result = staff.directions.emplace_back();
	result.tickTimePosition = at;
	result.isStaffValueSpecified = false;
	return result;
}

/// Measures of `part` after those of the part before it, `previous`, writing only what changes from it.
Result<void> add_part(std::vector<api::MeasureData>& measures, const SheetPart& part, const Melody* previous) {
	const auto& melody = part.melody;
	const auto bar = melody.meter.bar_eighths();
	const auto first = measures.size();

	for (auto start = 0; start < melody.length; start += bar) {
		auto& measure = measures.emplace_back();
		measure.number = std::to_string(measures.size());
		measure.staves.emplace_back();
	}

	auto& opening = measures[first];
	auto& staff = opening.staves.front();
	if (previous == nullptr) {
		auto& clef = staff.clefs.emplace_back();
		clef.setTreble();
	} else
		measures[first - 1].barlines.push_back(barline(api::BarlineType::lightLight, previous->meter));

	if (previous == nullptr || previous->meter != melody.meter) {
		opening.timeSignature = api::TimeChoice{
			api::TimeSignatureData{std::to_string(melody.meter.beats_per_bar), std::to_string(melody.meter.beat_unit)}
		};
		opening.timeSignature.isImplicit = false;
	}

	const auto signatures = score::key_signatures(melody);
	for (const auto& [start, key] : signatures) {
		if (start == 0 && previous != nullptr && previous->keys.back().key == key)
			continue;
		if (start > 0)
			measures[first + start / bar - 1].barlines.push_back(barline(api::BarlineType::lightLight, melody.meter));

		auto& signature = measures[first + start / bar].keys.emplace_back();
		signature.fifths = key_sharps(key);
		signature.mode = key_mode(key.mode);
	}

	if (melody.tempo && (previous == nullptr || previous->tempo != melody.tempo)) {
		// A beat of x/8 is a dotted quarter.
		const auto dotted = melody.meter.beat_unit == 8;
		api::BeatsPerMinute mark;
		mark.durationName = api::DurationName::quarter;
		mark.dots = dotted ? 1 : 0;
		mark.beatsPerMinute = std::to_string(*melody.tempo);

		api::TempoData tempo;
		tempo.choice = api::TempoChoice{mark};

		auto& direction = add_direction(staff, 0);
		direction.directionTypes.emplace_back(tempo);
		direction.isSoundDataSpecified = true;
		direction.soundData.tempo = *melody.tempo * (dotted ? 1.5 : 1.0);
	}

	if (melody.section) {
		api::RehearsalData mark;
		mark.text = section_label(*melody.section);
		add_direction(staff, 0).directionTypes.emplace_back(mark);
	}

	auto notes = score::staff_notes(melody, signatures);
	if (!notes)
		return std::unexpected(std::move(notes).error());

	for (auto& note : *notes) {
		auto& measure = measures[first + note.tickTimePosition / (bar * score::TICKS_PER_EIGHTH)];
		note.tickTimePosition %= bar * score::TICKS_PER_EIGHTH;
		measure.staves.front().voices[0].notes.push_back(std::move(note));
	}

	if (!part.chords)
		return {};

	auto position = 0;
	for (const auto& event : *part.chords) {
		auto& holder = measures[first + position / bar].staves.front();
		add_direction(holder, position % bar * score::TICKS_PER_EIGHTH)
			.chords.push_back(score::chord_data(event.chord, melody.key_at(position)));
		position += event.duration;
	}

	return {};
}

} // namespace

Result<void> write_score(const LeadSheet& sheet, const std::filesystem::path& path) {
	api::ScoreData score;
	score.workTitle = sheet.title.value_or(std::string{DEFAULT_TITLE});
	score.movementTitle = score.workTitle;
	score.ticksPerQuarter = score::TICKS_PER_QUARTER;
	// Else mx names itself with the commit it was built from, and the same sheet is written differently.
	score.encoding.writeMxVersion = false;

	auto& part = score.parts.emplace_back();
	part.uniqueId = "P1";
	part.name = "Melody";

	const Melody* previous = nullptr;
	for (const auto& sheet_part : sheet.parts) {
		if (auto added = add_part(part.measures, sheet_part, previous); !added)
			return added;
		previous = &sheet_part.melody;
	}
	part.measures.back().barlines.push_back(barline(api::BarlineType::lightHeavy, previous->meter));

	const auto document = api::fromScore(score);
	if (!document)
		return file_error(std::format("cannot write the MusicXML file: {}", api::formatError(document.error())));

	std::ofstream stream{path, std::ios::binary};
	const auto written = document.value().writeToStream(stream);
	stream.close();
	if (!written)
		return file_error(std::format("cannot write the MusicXML file: {}", api::formatError(written.error())));
	if (!stream)
		return file_error("cannot write the MusicXML file");

	return {};
}

} // namespace harmonyrl::detail
