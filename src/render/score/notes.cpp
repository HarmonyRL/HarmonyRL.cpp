#include "render/score/notes.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <iterator>
#include <optional>
#include <set>

#include <mx/api/DurationData.h>

#include "harmonyrl/fraction.hpp"
#include "harmonyrl/meter.hpp"
#include "render/symbol.hpp"
#include "schema/pitch_class.hpp"
#include "schema/validate.hpp"

namespace harmonyrl::detail::score {

namespace {

namespace api = mx::api;

/// A note value: its length in ticks, name, dots, and whether it is a triplet.
struct Shape {
	int ticks;
	api::DurationName name;
	int dots;
	bool triplet;
};

/// Every note value a whole number of ticks long, longest first.
constexpr std::array<Shape, 24> SHAPES{{
	{576, api::DurationName::whole, 1, false},  {384, api::DurationName::whole, 0, false},
	{288, api::DurationName::half, 1, false},   {256, api::DurationName::whole, 0, true},
	{192, api::DurationName::half, 0, false},   {144, api::DurationName::quarter, 1, false},
	{128, api::DurationName::half, 0, true},    {96, api::DurationName::quarter, 0, false},
	{72, api::DurationName::eighth, 1, false},  {64, api::DurationName::quarter, 0, true},
	{48, api::DurationName::eighth, 0, false},  {36, api::DurationName::dur16th, 1, false},
	{32, api::DurationName::eighth, 0, true},   {24, api::DurationName::dur16th, 0, false},
	{18, api::DurationName::dur32nd, 1, false}, {16, api::DurationName::dur16th, 0, true},
	{12, api::DurationName::dur32nd, 0, false}, {9, api::DurationName::dur64th, 1, false},
	{8, api::DurationName::dur32nd, 0, true},   {6, api::DurationName::dur64th, 0, false},
	{4, api::DurationName::dur64th, 0, true},   {3, api::DurationName::dur128th, 0, false},
	{2, api::DurationName::dur128th, 0, true},  {1, api::DurationName::dur256th, 0, true},
}};

/// `eighths` in ticks, rounded to the nearest one and a half to the even one.
int ticks_of(Fraction eighths) {
	const Fraction ticks{eighths.numerator() * TICKS_PER_EIGHTH, eighths.denominator()};
	const auto floor = ticks.floor();
	const auto rest = ticks - floor;

	if (rest < Fraction{1, 2} || (rest == Fraction{1, 2} && floor % 2 == 0))
		return static_cast<int>(floor);
	return static_cast<int>(floor + 1);
}

/// Pieces of `note` from `start` to `end` ticks, cut at barlines and into note values, tied when `tied`.
void add_pieces(std::vector<api::NoteData>& result, const api::NoteData& note, int start, int end, int bar, bool tied) {
	const auto first = result.size();
	for (auto at = start; at < end;)
		for (const auto until = std::min(end, (at / bar + 1) * bar); at < until;) {
			const auto& shape =
				*std::ranges::find_if(SHAPES, [&](const Shape& value) { return value.ticks <= until - at; });

			auto& piece = result.emplace_back(note);
			piece.tickTimePosition = at;
			piece.durationData.durationName = shape.name;
			piece.durationData.durationDots = shape.dots;
			piece.durationData.durationTimeTicks = shape.ticks;
			if (shape.triplet) {
				piece.durationData.timeModificationActualNotes = 3;
				piece.durationData.timeModificationNormalNotes = 2;
			}
			at += shape.ticks;
		}

	if (tied && result.size() - first > 1)
		for (auto index = first; index < result.size(); index++) {
			result[index].isTieStop = index > first;
			result[index].isTieStart = index + 1 < result.size();
		}
}

/// Rests from `start` to `end` ticks, cut at barlines and strong beats.
void add_rests(std::vector<api::NoteData>& result, int start, int end, const Meter& meter) {
	const auto bar = meter.bar_eighths();
	std::set<int> strong{0};

	for (const auto beat : meter.strong_beats())
		strong.insert(beat * meter.eighths_per_beat());

	api::NoteData rest;
	rest.isRest = true;
	auto from = start;

	for (auto eighth = start / TICKS_PER_EIGHTH + 1; eighth * TICKS_PER_EIGHTH < end; eighth++)
		if (strong.contains(eighth % bar)) {
			add_pieces(result, rest, from, eighth * TICKS_PER_EIGHTH, bar * TICKS_PER_EIGHTH, false);
			from = eighth * TICKS_PER_EIGHTH;
		}

	add_pieces(result, rest, from, end, bar * TICKS_PER_EIGHTH, false);
}

/// Brackets each run of triplet pieces in a bar, closing it once it fills whole triplets of its shortest piece.
void mark_tuplets(std::vector<api::NoteData>& notes, int bar) {
	const auto triplet = [](const api::NoteData& piece) { return piece.durationData.timeModificationActualNotes == 3; };

	for (std::size_t first = 0; first < notes.size(); first++) {
		if (!triplet(notes[first]))
			continue;

		auto last = first;
		auto length = notes[first].durationData.durationTimeTicks;
		auto shortest = length;

		while (length % (3 * shortest) != 0 && last + 1 < notes.size() && triplet(notes[last + 1])
			   && notes[last + 1].tickTimePosition / bar == notes[first].tickTimePosition / bar) {
			last++;
			length += notes[last].durationData.durationTimeTicks;
			shortest = std::min(shortest, notes[last].durationData.durationTimeTicks);
		}

		notes[first].noteAttachmentData.tupletStarts.emplace_back();
		notes[last].noteAttachmentData.tupletStops.emplace_back();
		first = last;
	}
}

} // namespace

std::pair<api::Step, int> step_of(std::string_view name) {
	const auto step = static_cast<api::Step>(std::string_view{"CDEFGAB"}.find(name[0]));

	if (name.size() == 1)
		return {step, 0};
	return {step, name[1] == '#' ? 1 : -1};
}

std::map<int, Key> key_signatures(const Melody& melody) {
	const auto bar = melody.meter.bar_eighths();
	std::map<int, Key> result;
	std::optional<Key> previous;

	for (const auto& span : melody.keys) {
		if (span.key == previous)
			continue;

		const auto start = (span.start + bar - 1) / bar * bar;
		if (start >= melody.length && !result.empty())
			break;

		result[start] = span.key;
		previous = span.key;
	}

	return result;
}

Result<std::vector<api::NoteData>> staff_notes(const Melody& melody, const std::map<int, Key>& signatures) {
	const auto bar = melody.meter.bar_eighths();

	std::vector<api::NoteData> result;
	auto previous = 0;

	for (const auto& note : melody.notes) {
		const auto onset = ticks_of(note.onset);
		const auto offset = ticks_of(note.offset());
		if (onset == offset)
			continue;

		add_rests(result, previous, onset, melody.meter);

		// Spelled in the key whose signature is in effect, so that the signature carries the accidentals.
		const auto signature = std::prev(signatures.upper_bound(onset / TICKS_PER_EIGHTH));
		const auto [step, alter] = step_of(pitch_names(signature->second)[pitch_class(note.pitch)]);

		const auto octave = static_cast<int>(Fraction{note.pitch - alter, 12}.floor()) - 1;
		if (octave < 0 || octave > 9)
			return file_error(std::format("MIDI pitch {} is outside the octaves MusicXML can write", note.pitch));

		api::NoteData written;
		written.pitchData.step = step;
		written.pitchData.alter = alter;
		written.pitchData.octave = octave;
		add_pieces(result, written, onset, offset, bar * TICKS_PER_EIGHTH, true);

		previous = offset;
	}

	add_rests(result, previous, melody.length * TICKS_PER_EIGHTH, melody.meter);
	mark_tuplets(result, bar * TICKS_PER_EIGHTH);

	return result;
}

} // namespace harmonyrl::detail::score
