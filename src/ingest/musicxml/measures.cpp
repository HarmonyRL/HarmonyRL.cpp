#include "ingest/musicxml/measures.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <string_view>
#include <system_error>

#include <mx/api/DurationData.h>
#include <mx/api/NoteData.h>
#include <mx/api/StaffData.h>
#include <mx/api/TimeSignatureData.h>

#include "harmonyrl/ingest.hpp"

namespace harmonyrl::detail::musicxml {

namespace {

namespace api = mx::api;

constexpr std::array<int, 7> STEP_PITCH_CLASSES{0, 2, 4, 5, 7, 9, 11};

/// Bar length in 8th notes when no time signature has been read, as in music21.
constexpr std::int64_t DEFAULT_BAR = 8;

/// Largest number read in a time signature, far above any supported one, so that sums cannot overflow.
constexpr std::int64_t MAX_SIGNATURE_COUNT = 1'000'000;

std::optional<int> midi_pitch(const api::NoteData& note) {
	if (note.isRest || note.isUnpitched)
		return std::nullopt;

	const auto& pitch = note.pitchData;
	const auto step = static_cast<int>(pitch.step);
	if (step < 0 || step >= std::ssize(STEP_PITCH_CLASSES))
		return std::nullopt;

	// A quarter tone rounds up, as in Python.
	const auto semitones = 12 * (pitch.octave + 1) + STEP_PITCH_CLASSES[step] + pitch.alter;
	return semitones + static_cast<int>(std::floor(pitch.cents / 100 + 0.5));
}

bool has_notes(const api::MeasureData& measure) {
	return std::ranges::any_of(measure.staves, [](const api::StaffData& staff) {
		return std::ranges::any_of(staff.voices, [](const auto& voice) { return !voice.second.notes.empty(); });
	});
}

bool parse_count(std::string_view text, std::int64_t& value) {
	const auto end = text.data() + text.size();
	const auto [last, error] = std::from_chars(text.data(), end, value);
	return error == std::errc{} && last == end && value > 0 && value <= MAX_SIGNATURE_COUNT;
}

/// Extends the open note in `notes` that a tied continuation of `pitch` from `onset` to `end` belongs to.
bool extend_tied_note(std::vector<Note>& notes, int pitch, Fraction onset, Fraction end) {
	for (auto index = std::ssize(notes) - 1; index >= 0; index--) {
		auto& previous = notes[index];
		if (previous.offset() < onset)
			break;

		if (previous.pitch == pitch && previous.offset() == onset && end > previous.onset) {
			previous.duration = end - previous.onset;
			return true;
		}
	}

	return false;
}

} // namespace

std::vector<Sound> measure_sounds(const api::MeasureData& measure) {
	std::vector<Sound> result;

	for (const auto& staff : measure.staves)
		for (const auto& [_, voice] : staff.voices) {
			// Every note of a chord is marked, its 1st one too, so a chord is a run of marked notes at 1 tick.
			auto in_chord = false;
			for (const auto& note : voice.notes) {
				const auto pitch = midi_pitch(note);
				const auto joins = in_chord && note.isChord && note.tickTimePosition == result.back().position
					&& note.isGrace == result.back().grace;
				in_chord = pitch && note.isChord;
				if (!pitch)
					continue;

				if (!joins) {
					result.push_back(
						{note.tickTimePosition, note.durationData.durationTimeTicks, *pitch, note.isGrace,
						 note.isTieStop}
					);
					continue;
				}

				auto& chord = result.back();
				if (*pitch > chord.pitch)
					chord.tied = note.isTieStop;
				else if (*pitch == chord.pitch)
					chord.tied = chord.tied || note.isTieStop;
				chord.pitch = std::max(chord.pitch, *pitch);
			}
		}

	return result;
}

std::optional<Signature> stated_signature(const api::TimeChoice& time) {
	std::vector<api::TimeFraction> fractions;
	if (time.isSimple())
		fractions.push_back(time.simple().fraction);
	else if (time.complex().isMetered())
		fractions = time.complex().metered().fractions;

	if (fractions.empty())
		return std::nullopt;

	std::int64_t beats = 0;
	std::int64_t beat_type = 1;
	for (const auto& fraction : fractions) {
		std::int64_t type = 0;
		if (!parse_count(fraction.beatType, type))
			return std::nullopt;

		std::int64_t sum = 0;
		for (std::string_view rest = fraction.beats;;) {
			const auto plus = rest.find('+');
			std::int64_t term = 0;

			if (!parse_count(rest.substr(0, plus), term))
				return std::nullopt;

			sum += term;
			if (plus == std::string_view::npos)
				break;

			rest = rest.substr(plus + 1);
		}

		const auto common = std::lcm(beat_type, type);
		beats = beats * (common / beat_type) + sum * (common / type);
		beat_type = common;

		if (beats > MAX_SIGNATURE_COUNT || beat_type > MAX_SIGNATURE_COUNT)
			return std::nullopt;
	}

	return Signature{static_cast<int>(beats), static_cast<int>(beat_type)};
}

std::vector<Fraction> measure_starts(const api::PartData& part, int ticks_per_quarter) {
	std::vector<Fraction> result{0};
	Fraction bar{DEFAULT_BAR};

	for (const auto& measure : part.measures) {
		const auto& time = measure.timeSignature;
		if (const auto signature = time.isImplicit ? std::nullopt : stated_signature(time))
			bar = {8 * std::int64_t{signature->beats}, signature->beat_type};

		auto length = has_notes(measure) ? Fraction{} : bar;
		for (const auto& staff : measure.staves)
			for (const auto& [_, voice] : staff.voices)
				for (const auto& note : voice.notes)
					length = std::max(
						length,
						Fraction{
							2 * (std::int64_t{note.tickTimePosition} + note.durationData.durationTimeTicks),
							ticks_per_quarter,
						}
					);

		result.push_back(result.back() + length);
	}

	return result;
}

Fraction pickup_eighths(const api::PartData& part, const std::vector<Fraction>& starts) {
	if (part.measures.empty() || !has_notes(part.measures.front()))
		return {};

	const auto& time = part.measures.front().timeSignature;
	const auto signature = time.isImplicit ? std::nullopt : stated_signature(time);
	const Fraction bar =
		signature ? Fraction{8 * std::int64_t{signature->beats}, signature->beat_type} : Fraction{DEFAULT_BAR};
	const auto length = starts[1];

	return length < bar ? snap(bar - length) : Fraction{};
}

std::vector<Note>
read_notes(const api::PartData& part, const std::vector<Fraction>& starts, Fraction pickup, int ticks_per_quarter) {
	std::vector<Note> notes;

	for (std::size_t index = 0; index < part.measures.size(); index++)
		for (const auto& sound : measure_sounds(part.measures[index])) {
			if (sound.duration <= 0)
				continue;

			const auto raw_onset =
				pickup + starts[index] + Fraction{2 * std::int64_t{sound.position}, ticks_per_quarter};
			const auto onset = snap(raw_onset);
			const auto end = snap(raw_onset + Fraction{2 * std::int64_t{sound.duration}, ticks_per_quarter});

			if (sound.tied && extend_tied_note(notes, sound.pitch, onset, end))
				continue;
			if (end > onset)
				notes.push_back({onset, end - onset, sound.pitch});
		}

	return notes;
}

} // namespace harmonyrl::detail::musicxml
