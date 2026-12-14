#include "ingest/musicxml/marks.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <ios>
#include <locale>
#include <map>
#include <sstream>
#include <string>
#include <string_view>

#include <mx/api/DurationData.h>
#include <mx/api/KeyData.h>
#include <mx/api/MeasureData.h>
#include <mx/api/StaffData.h>
#include <mx/api/TempoData.h>
#include <mx/api/TimeChoice.h>

#include "harmonyrl/ingest.hpp"
#include "ingest/musicxml/measures.hpp"
#include "schema/pitch_class.hpp"
#include "schema/validate.hpp"

namespace harmonyrl::detail::musicxml {

namespace {

namespace api = mx::api;

std::optional<Key> key_of(const api::KeyData& key) {
	if (!key.nonTraditional.empty())
		return std::nullopt;

	auto tonic = 7 * key.fifths % 12;
	if (tonic < 0)
		tonic += 12;

	return Key{tonic, Mode::major};
}

/// The mode a key signature states, with the semitones from the tonic of its major key up to the tonic of the mode.
std::optional<std::pair<Mode, int>> mode_of(api::KeyMode mode) {
	switch (mode) {
	case api::KeyMode::major:
	case api::KeyMode::ionian:
		return {{Mode::major, 0}};
	case api::KeyMode::dorian:
		return {{Mode::dorian, 2}};
	case api::KeyMode::phrygian:
		return {{Mode::phrygian, 4}};
	case api::KeyMode::lydian:
		return {{Mode::lydian, 5}};
	case api::KeyMode::mixolydian:
		return {{Mode::mixolydian, 7}};
	case api::KeyMode::minor:
	case api::KeyMode::aeolian:
		return {{Mode::minor, 9}};
	case api::KeyMode::locrian:
		return {{Mode::locrian, 11}};
	case api::KeyMode::unspecified:
	case api::KeyMode::unsupported:
	case api::KeyMode::none:
		return std::nullopt;
	}
	std::unreachable();
}

/// The 1st key signature in `measures`, if there is one.
const api::KeyData* first_signature(const std::vector<api::MeasureData>& measures) {
	for (const auto& measure : measures) {
		if (!measure.keys.empty())
			return &measure.keys.front();

		for (const auto& staff : measure.staves)
			if (!staff.keys.empty())
				return &staff.keys.front();
	}

	return nullptr;
}

/// The 1st key signature of `part`, or else of the score.
const api::KeyData* signature_of(const api::ScoreData& score, const api::PartData& part) {
	if (const auto* found = first_signature(part.measures))
		return found;

	for (const auto& other : score.parts)
		if (const auto* found = first_signature(other.measures))
			return found;

	return nullptr;
}

std::optional<Section> section_from_label(std::string_view label) {
	static const std::map<std::string, Section, std::less<>> labels{
		{"intro", Section::intro},
		{"verse", Section::verse},
		{"pre-chorus", Section::pre_chorus},
		{"chorus", Section::chorus},
		{"chorus lead-out", Section::chorus},
		{"bridge", Section::bridge},
		{"instrumental", Section::instrumental},
		{"solo", Section::instrumental},
		{"outro", Section::outro},
		{"pre-outro", Section::outro},
	};

	const auto is_space = [](char letter) { return letter == ' ' || (letter >= '\t' && letter <= '\r'); };
	const auto is_digit = [](char letter) { return letter >= '0' && letter <= '9'; };

	// A trailing number is dropped ("Solo 2"), and a compound label takes its 1st part ("Intro and Verse").
	auto text = label.substr(0, label.find(" and "));
	auto end = text.size();

	while (end > 0 && is_digit(text[end - 1]))
		end--;

	if (end < text.size() && end > 0 && is_space(text[end - 1])) {
		while (end > 0 && is_space(text[end - 1]))
			end--;
		text = text.substr(0, end);
	}

	while (!text.empty() && is_space(text.front()))
		text.remove_prefix(1);
	while (!text.empty() && is_space(text.back()))
		text.remove_suffix(1);

	std::string lower(text);
	for (auto& letter : lower)
		if (letter >= 'A' && letter <= 'Z')
			letter += 'a' - 'A';

	const auto found = labels.find(lower);
	if (found == labels.end())
		return std::nullopt;

	return found->second;
}

/// Text of the earliest rehearsal mark in `measure`.
std::optional<std::string> rehearsal_mark(const api::MeasureData& measure) {
	std::optional<std::pair<int, std::string>> earliest;

	for (const auto& staff : measure.staves)
		for (const auto& direction : staff.directions)
			for (const auto& type : direction.directionTypes) {
				if (!type.isRehearsal())
					continue;

				const auto position = direction.tickTimePosition + direction.offset.value_or(0);
				if (!earliest || position < earliest->first)
					earliest.emplace(position, type.rehearsal().text);
			}

	if (!earliest)
		return std::nullopt;

	return std::move(earliest->second);
}

std::optional<double> quarter_notes(api::DurationName name, int dots) {
	if (name == api::DurationName::unspecified)
		return std::nullopt;

	// The names run from a maxima of 32 quarter notes down by halves.
	auto value = std::ldexp(32.0, static_cast<int>(api::DurationName::maxima) - static_cast<int>(name));
	auto total = value;

	for (auto dot = 0; dot < dots; dot++) {
		value /= 2;
		total += value;
	}
	return total;
}

/// Quarter notes per minute of a metronome mark, if it gives a positive number.
std::optional<double> metronome_bpm(const api::TempoData& tempo) {
	if (!tempo.choice.isBeatsPerMinute())
		return std::nullopt;

	const auto mark = tempo.choice.beatsPerMinute();

	// Not std::from_chars, which Apple's libc++ lacks for floating point before macOS 26.
	std::istringstream text{mark.beatsPerMinute};
	text.imbue(std::locale::classic());
	double number = 0;
	const auto is_number = text >> std::noskipws >> number && text.eof();
	const auto quarters = quarter_notes(mark.durationName, mark.dots);

	if (!is_number || !quarters || number <= 0)
		return std::nullopt;

	return number * *quarters;
}

} // namespace

std::optional<Key> declared_key(const api::ScoreData& score, const api::PartData& part) {
	const auto* signature = signature_of(score, part);
	if (!signature)
		return std::nullopt;

	return key_of(*signature);
}

std::optional<Key> stated_key(const api::ScoreData& score, const api::PartData& part) {
	const auto* signature = signature_of(score, part);
	if (!signature)
		return std::nullopt;

	const auto major = key_of(*signature);
	const auto mode = mode_of(signature->mode);
	if (!major || !mode)
		return std::nullopt;

	return Key{pitch_class(major->tonic + mode->second), mode->first};
}

Result<std::vector<PartStart>>
part_starts(const api::PartData& part, const std::vector<Fraction>& starts, Fraction pickup) {
	std::vector<PartStart> result;
	std::optional<Meter> meter;

	for (std::size_t index = 0; index < part.measures.size(); index++) {
		const auto& measure = part.measures[index];
		const auto& time = measure.timeSignature;
		const auto name = measure.number.empty() ? std::to_string(index + 1) : measure.number;

		auto changed = false;
		if (!time.isImplicit) {
			const auto signature = stated_signature(time);
			if (!signature)
				return file_error(std::format("measure {} has an unsupported time signature", name));

			// Compared as written, so 2/2 counts as a change from the 4/4 it reads as, as in Python.
			changed = !meter || signature->beats != meter->beats_per_bar || signature->beat_type != meter->beat_unit;
			if (changed) {
				auto read = meter_from_ratio(signature->beats, signature->beat_type);
				if (!read)
					return file_error(std::move(read).error().message);
				meter = *read;
			}
		}

		if (!meter)
			return file_error("no time signature in the 1st measure of the MusicXML");

		const auto mark = rehearsal_mark(measure);
		if (index == 0 || changed || mark) {
			const auto start = index == 0 ? Fraction{} : pickup + starts[index];
			if (start.denominator() != 1)
				return file_error(std::format("measure {} does not start on an 8th note", name));

			result.push_back(
				{static_cast<int>(start.numerator()), *meter,
				 mark ? section_from_label(*mark) : std::optional<Section>{}}
			);
		}
	}

	return result;
}

std::vector<std::pair<Fraction, double>> tempos(const api::ScoreData& score, Fraction pickup) {
	std::vector<std::pair<Fraction, double>> result;

	for (const auto& part : score.parts) {
		const auto starts = measure_starts(part, score.ticksPerQuarter);
		for (std::size_t index = 0; index < part.measures.size(); index++)
			for (const auto& staff : part.measures[index].staves)
				for (const auto& direction : staff.directions) {
					const auto at = pickup + starts[index]
						+ Fraction{
							2 * (std::int64_t{direction.tickTimePosition} + direction.offset.value_or(0)),
							score.ticksPerQuarter,
						};

					// A <sound> tempo counts only where no metronome mark is given beside it.
					auto marked = false;
					for (const auto& type : direction.directionTypes) {
						if (!type.isTempo())
							continue;

						marked = true;
						if (const auto bpm = metronome_bpm(type.tempo()))
							result.emplace_back(at, *bpm);
					}

					if (!marked && direction.isSoundDataSpecified && direction.soundData.tempo > 0)
						result.emplace_back(at, direction.soundData.tempo);
				}
	}

	std::ranges::stable_sort(result, {}, &std::pair<Fraction, double>::first);
	return result;
}

std::optional<int> tempo_at(const std::vector<std::pair<Fraction, double>>& tempos, int start, const Meter& meter) {
	if (tempos.empty())
		return std::nullopt;

	auto quarter = tempos.front().second;
	for (const auto& [at, bpm] : tempos)
		if (at <= start)
			quarter = bpm;

	return beat_tempo_from_quarter(quarter, meter);
}

} // namespace harmonyrl::detail::musicxml
