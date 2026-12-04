#include "ingest/musicxml/harmony.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <format>
#include <initializer_list>
#include <map>
#include <string_view>
#include <utility>

#include <mx/api/ChordData.h>
#include <mx/api/MeasureData.h>
#include <mx/api/PitchData.h>
#include <mx/api/StaffData.h>

#include "ingest/chords.hpp"
#include "ingest/musicxml/measures.hpp"
#include "schema/pitch_class.hpp"
#include "schema/validate.hpp"

namespace harmonyrl::detail::musicxml {

namespace {

namespace api = mx::api;

/// Elements of <harmony> whose bad values mx replaces with others.
constexpr std::array<std::string_view, 5> CHORD_ELEMENTS{
	"/harmony/root", "/harmony/kind", "/harmony/bass", "/harmony/degree", "/harmony/inversion",
};

/// The degrees of a chord, in the order mx numbers them and an inversion counts them.
constexpr std::array<int, 10> DEGREES{1, 2, 3, 4, 5, 6, 7, 9, 11, 13};

/// Semitones above the root of each degree that MusicXML adds, those of a dominant chord.
constexpr std::array<int, 10> DOMINANT{0, 2, 4, 5, 7, 9, 10, 2, 5, 9};

/// Semitones above the root by degree, as indices of DEGREES.
using Tones = std::array<std::optional<int>, 10>;

Tones tones_of(std::initializer_list<std::pair<int, int>> tones) {
	Tones result;
	result[0] = 0;
	for (const auto& [degree, semitones] : tones)
		result[std::ranges::find(DEGREES, degree) - DEGREES.begin()] = semitones;
	return result;
}

/// The tones of `chord`'s kind, its root included, as MusicXML 4.0 defines them.
Tones kind_tones(const api::ChordData& chord) {
	using enum api::ChordKind;

	switch (chord.chordKind) {
	case major:
	case neapolitan:
		return tones_of({{3, 4}, {5, 7}});
	case minor:
		return tones_of({{3, 3}, {5, 7}});
	case augmented:
		return tones_of({{3, 4}, {5, 8}});
	case diminished:
		return tones_of({{3, 3}, {5, 6}});
	case dominant:
		return tones_of({{3, 4}, {5, 7}, {7, 10}});
	case majorSeventh:
		return tones_of({{3, 4}, {5, 7}, {7, 11}});
	case minorSeventh:
		return tones_of({{3, 3}, {5, 7}, {7, 10}});
	case diminishedSeventh:
		return tones_of({{3, 3}, {5, 6}, {7, 9}});
	case augmentedSeventh:
		return tones_of({{3, 4}, {5, 8}, {7, 10}});
	case halfDiminished:
		return tones_of({{3, 3}, {5, 6}, {7, 10}});
	case majorMinor:
		return tones_of({{3, 3}, {5, 7}, {7, 11}});
	case majorSixth:
		return tones_of({{3, 4}, {5, 7}, {6, 9}});
	case minorSixth:
		return tones_of({{3, 3}, {5, 7}, {6, 9}});
	case dominantNinth:
		return tones_of({{3, 4}, {5, 7}, {7, 10}, {9, 2}});
	case majorNinth:
		return tones_of({{3, 4}, {5, 7}, {7, 11}, {9, 2}});
	case minorNinth:
		return tones_of({{3, 3}, {5, 7}, {7, 10}, {9, 2}});
	case dominant11Th:
		return tones_of({{3, 4}, {5, 7}, {7, 10}, {9, 2}, {11, 5}});
	case major11Th:
		return tones_of({{3, 4}, {5, 7}, {7, 11}, {9, 2}, {11, 5}});
	case minor11Th:
		return tones_of({{3, 3}, {5, 7}, {7, 10}, {9, 2}, {11, 5}});
	case dominant13Th:
		return tones_of({{3, 4}, {5, 7}, {7, 10}, {9, 2}, {11, 5}, {13, 9}});
	case major13Th:
		return tones_of({{3, 4}, {5, 7}, {7, 11}, {9, 2}, {11, 5}, {13, 9}});
	case minor13Th:
		return tones_of({{3, 3}, {5, 7}, {7, 10}, {9, 2}, {11, 5}, {13, 9}});
	case suspendedSecond:
		return tones_of({{2, 2}, {5, 7}});
	case suspendedFourth:
		return tones_of({{4, 5}, {5, 7}});
	case power:
		return tones_of({{5, 7}});
	// The functional kinds are named only, rooted here on the lower 6th of the augmented 6th.
	case italian:
		return tones_of({{3, 4}, {6, 10}});
	case french:
		return tones_of({{3, 4}, {4, 6}, {6, 10}});
	case german:
		return tones_of({{3, 4}, {5, 7}, {6, 10}});
	case tristan:
		return tones_of({{4, 6}, {6, 10}, {9, 3}});
	// Kinds that MusicXML has no name for are written as "other" with their name as text.
	case other:
		if (chord.text == "maj7sus2")
			return tones_of({{2, 2}, {5, 7}, {7, 11}});
		if (chord.text == "maj7sus4")
			return tones_of({{4, 5}, {5, 7}, {7, 11}});
		return tones_of({});
	case pedal:
	case none:
	case unspecified:
		return tones_of({});
	}
	std::unreachable();
}

/// The tone of `kind` at `degree`, or else an octave away from it: 2 and 9, 4 and 11, 6 and 13 are 1 degree.
std::optional<int> kind_tone(const Tones& kind, std::size_t degree) {
	if (kind[degree])
		return kind[degree];

	for (const auto other : {DEGREES[degree] - 7, DEGREES[degree] + 7})
		if (const auto found = std::ranges::find(DEGREES, other); found != DEGREES.end())
			return kind[found - DEGREES.begin()];

	return std::nullopt;
}

int step_pitch_class(api::Step step, int alter) {
	return pitch_class(STEP_PITCH_CLASSES[static_cast<int>(step)] + alter);
}

/// A written pitch named the way `pitch_names` names one.
std::string step_name(api::Step step, int alter) {
	return std::string{"CDEFGAB"[static_cast<int>(step)]} + std::string(std::abs(alter), alter < 0 ? 'b' : '#');
}

/// What `chord` sounds, read as MusicXML 4.0 defines its kind and degrees, or none for a no-chord symbol.
Result<std::optional<ChordSound>> chord_sound(const api::ChordData& chord, const std::string& measure) {
	if (chord.chordKind == api::ChordKind::none)
		return std::nullopt;
	if (chord.harmonyChordSource != api::HarmonyChordSource::root)
		return file_error(std::format("measure {} has a chord symbol without a root", measure));

	const auto kind = kind_tones(chord);
	std::vector<std::pair<std::size_t, int>> tones;
	for (std::size_t degree = 0; degree < kind.size(); degree++)
		if (kind[degree])
			tones.emplace_back(degree, *kind[degree]);

	for (const auto& extension : chord.extensions) {
		const auto degree = static_cast<std::size_t>(extension.extensionNumber);
		const auto alter = extension.getAlterValue();
		// An add counts from the dominant chord, an alter or subtract from the kind's own tone.
		const auto base = kind_tone(kind, degree).value_or(DOMINANT[degree]);
		const auto is_base = [base](const std::pair<std::size_t, int>& tone) { return tone.second == base; };

		switch (extension.extensionType) {
		case api::ExtensionType::add:
			tones.emplace_back(degree, pitch_class(DOMINANT[degree] + alter));
			break;
		case api::ExtensionType::alter:
			std::erase_if(tones, is_base);
			tones.emplace_back(degree, pitch_class(base + alter));
			break;
		case api::ExtensionType::remove:
			std::erase_if(tones, is_base);
			break;
		}
	}

	if (tones.empty())
		return file_error(std::format("measure {} has a chord symbol without pitches", measure));

	const auto root = step_pitch_class(chord.root, chord.rootAlter);
	auto bass = root;
	std::optional<std::string> bass_name;

	if (chord.bass != api::Step::unspecified) {
		bass = step_pitch_class(chord.bass, chord.bassAlter);
		bass_name = step_name(chord.bass, chord.bassAlter);
	} else if (chord.hasInversion) {
		std::ranges::stable_sort(tones, {}, &std::pair<std::size_t, int>::first);
		std::vector<int> order;
		for (const auto& [_, semitones] : tones)
			if (!std::ranges::contains(order, semitones))
				order.push_back(semitones);

		if (chord.inversion < std::ssize(order))
			bass = pitch_class(root + order[chord.inversion]);
	}

	std::bitset<12> intervals;
	for (const auto& [_, semitones] : tones)
		intervals[semitones] = true;

	return ChordSound{root, bass, intervals, step_name(chord.root, chord.rootAlter), bass_name};
}

/// `path` without the numbers in brackets that tell elements of 1 name apart.
std::string without_numbers(std::string_view path) {
	std::string result;
	auto numbered = false;

	for (const auto letter : path)
		if (letter == '[')
			numbered = true;
		else if (letter == ']')
			numbered = false;
		else if (!numbered)
			result += letter;

	return result;
}

/// `value` rounded to the nearest integer, a half to the even one.
std::int64_t round_half_even(Fraction value) {
	const auto floor = value.floor();
	const auto rest = value - floor;

	if (rest < Fraction{1, 2} || (rest == Fraction{1, 2} && floor % 2 == 0))
		return floor;

	return floor + 1;
}

} // namespace

Result<void> check_chord_symbols(const api::Diagnostics& diagnostics) {
	for (const auto& diagnostic : diagnostics.all()) {
		if (diagnostic.severity == api::Severity::info)
			continue;

		// A degree mx has no number for is dropped with only a message, the place in the XML left out.
		const auto path = without_numbers(diagnostic.location.xmlPath);
		const auto& message = diagnostic.message;

		if (std::ranges::any_of(CHORD_ELEMENTS, [&](std::string_view element) { return path.contains(element); })
			|| message.starts_with("degree-value "))
			return file_error(
				std::format("cannot read a chord symbol in the MusicXML: {}", message.substr(0, message.find(';')))
			);
	}

	return {};
}

Result<std::vector<ChordSymbol>>
chord_symbols(const api::PartData& part, const std::vector<Fraction>& starts, Fraction pickup, int ticks_per_quarter) {
	struct Found {
		Fraction at;
		const api::ChordData* chord;
		std::size_t measure;
	};
	std::vector<Found> found;

	for (std::size_t index = 0; index < part.measures.size(); index++)
		for (const auto& staff : part.measures[index].staves)
			for (const auto& direction : staff.directions)
				if (!direction.chords.empty())
					// The 1st chord of a polychord, as music21 reads it.
					found.push_back(
						{pickup + starts[index]
							 + Fraction{
								 2 * (std::int64_t{direction.tickTimePosition} + direction.offset.value_or(0)),
								 ticks_per_quarter,
							 },
						 &direction.chords.front(), index}
					);

	std::ranges::stable_sort(found, {}, &Found::at);
	std::map<int, const Found*> latest;

	for (const auto& symbol : found)
		latest[static_cast<int>(round_half_even(symbol.at))] = &symbol;

	std::vector<ChordSymbol> result;
	for (const auto& [at, symbol] : latest) {
		const auto& number = part.measures[symbol->measure].number;
		auto sound = chord_sound(*symbol->chord, number.empty() ? std::to_string(symbol->measure + 1) : number);
		if (!sound)
			return std::unexpected(std::move(sound).error());

		result.push_back({at, std::move(*sound)});
	}

	return result;
}

PartChords part_chords(const std::vector<ChordSymbol>& symbols, int start, int end, const Key& key) {
	std::vector<ChordSymbol> timeline{{start, std::nullopt}};
	auto sounding = false;

	for (const auto& symbol : symbols)
		if (symbol.at <= start) {
			timeline.front().sound = symbol.sound;
			sounding = true;
		} else if (symbol.at < end)
			timeline.push_back(symbol);

	if (timeline.size() == 1 && !sounding)
		return {};

	PartChords result{std::vector<ChordEvent>{}, {}};
	for (std::size_t index = 0; index < timeline.size(); index++) {
		const auto& [at, sound] = timeline[index];
		const auto until = index + 1 < timeline.size() ? timeline[index + 1].at : end;

		std::optional<RawChord> chord;
		if (sound) {
			auto found =
				chord_from_sound(sound->root, sound->bass, sound->intervals, key, sound->root_name, sound->bass_name);
			if (!found.exact)
				result.inexact.push_back(at);
			chord = std::move(found.chord);
		}

		for (auto piece = at; piece < until; piece += MAX_DURATION)
			result.events->push_back({chord, std::min(MAX_DURATION, until - piece)});
	}

	return result;
}

} // namespace harmonyrl::detail::musicxml
