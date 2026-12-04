#include "render/symbol.hpp"

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <map>
#include <set>
#include <string_view>
#include <utility>

#include "harmonyrl/pitch.hpp"
#include "harmonyrl/render.hpp"
#include "schema/pitch_class.hpp"

namespace harmonyrl {

namespace {

constexpr std::string_view LETTERS = "CDEFGAB";
constexpr std::array<int, 7> LETTER_PITCH_CLASSES{0, 2, 4, 5, 7, 9, 11};

using Names = std::array<std::string_view, 12>;

constexpr Names SHARP_NAMES{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr Names FLAT_NAMES{"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
constexpr Names NEUTRAL_NAMES{"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

/// Sharps, or flats when negative, in the signature of each major key by tonic.
constexpr std::array<int, 12> MAJOR_SHARPS{0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};

/// Modification adding a tone, by semitones above the root; a 6th above a 7th is added as a 13th.
constexpr Names ADD_NAMES{
	"", "addb9", "add9", "add#9", "add3", "add11", "add#11", "add5", "addb13", "add6", "add7", "add#7",
};

std::bitset<12> steps(std::initializer_list<int> semitones) {
	std::bitset<12> result;
	for (const auto semitone : semitones)
		result.set(semitone);

	return result;
}

/// Semitones from the tonic of the relative major down to the tonic of `mode`.
int relative_major_offset(Mode mode) {
	switch (mode) {
	case Mode::major:
		return 0;
	case Mode::dorian:
		return 2;
	case Mode::phrygian:
	case Mode::phrygian_dominant:
		return 4;
	case Mode::lydian:
		return 5;
	case Mode::mixolydian:
		return 7;
	case Mode::minor:
	case Mode::harmonic_minor:
		return 9;
	case Mode::locrian:
		return 11;
	}
	std::unreachable();
}

/// A 9th, 11th or 13th kind when the tones left above a 7th chord stack in 3rds, with the tones it covers.
std::pair<std::string, std::bitset<12>>
seventh_kind(const std::bitset<12>& remaining, bool major_third, bool major_seventh, bool allow_stack) {
	const std::string base = major_third ? (major_seventh ? "maj7" : "7") : (major_seventh ? "mM7" : "m7");
	if (!allow_stack || remaining[10])
		return {base, {}};

	const auto can_9 = remaining[2] && !remaining[1] && !(major_third && remaining[3]);
	const auto can_11 = can_9 && remaining[5] && !remaining[6];
	const auto can_13 = can_11 && remaining[9] && !remaining[8];
	const std::string prefix = major_third ? (major_seventh ? "Maj" : "") : (major_seventh ? "mM" : "m");

	if (can_13)
		return {prefix + "13", steps({2, 5, 9})};
	if (can_11)
		return {prefix + "11", steps({2, 5})};
	if (can_9)
		return {prefix + "9", steps({2})};

	return {base, {}};
}

} // namespace

int detail::key_sharps(const Key& key) {
	return MAJOR_SHARPS[detail::pitch_class(key.tonic - relative_major_offset(key.mode))];
}

std::array<std::string, 12> detail::pitch_names(const Key& key) {
	const auto sharps = detail::key_sharps(key);
	const auto& fallback = sharps > 0 ? SHARP_NAMES : sharps < 0 ? FLAT_NAMES : NEUTRAL_NAMES;

	std::array<std::string, 12> names;
	for (auto pc = 0; pc < 12; pc++)
		names[pc] = fallback[pc];

	const auto tonic_letter = LETTERS.find(fallback[key.tonic][0]);
	const auto spell = [&](int offset, std::size_t degree) {
		const auto target = detail::pitch_class(key.tonic + offset);
		const auto letter = (tonic_letter + degree) % LETTERS.size();

		auto diff = detail::pitch_class(target - LETTER_PITCH_CLASSES[letter]);
		if (diff > 6)
			diff -= 12;
		if (diff >= -1 && diff <= 1)
			names[target] = std::string{LETTERS[letter]} + (diff < 0 ? "b" : diff > 0 ? "#" : "");
	};

	const auto steps = scale(key.mode);
	for (std::size_t degree = 0; degree < steps.size(); degree++)
		spell(steps[degree], degree);

	// Minor keys raise their 6th and 7th to lead up to the tonic, so A minor spells `G#`, not `Ab`.
	if (key.mode == Mode::minor) {
		spell(9, 5);
		spell(11, 6);
	}

	return names;
}

Key detail::spelling_key(const RawChord& chord, const Key& key) {
	const Key base{key.tonic, chord.borrowed.value_or(key.mode)};
	if (chord.applied == 0)
		return base;

	return {detail::pitch_class(key.tonic + scale(base.mode)[chord.root - 1]), Mode::major};
}

int detail::root_pitch_class(const RawChord& chord, const Key& key) {
	auto offset = scale(chord.borrowed.value_or(key.mode))[chord.root - 1];
	if (chord.applied != 0)
		offset += scale(Mode::major)[chord.applied - 1];

	return detail::pitch_class(key.tonic + offset);
}

detail::SuffixPlan detail::suffix_plan(const std::bitset<12>& intervals) {
	const auto major_third = intervals[4];
	const auto minor_third = !major_third && intervals[3];
	const auto perfect_fifth = intervals[7];
	const auto flat_fifth = !perfect_fifth && intervals[6];
	const auto sharp_fifth = !perfect_fifth && !flat_fifth && intervals[8];
	const auto major_seventh = intervals[11];
	const auto minor_seventh = !major_seventh && intervals[10];
	const auto diminished_seventh = minor_third && flat_fifth && !major_seventh && !minor_seventh && intervals[9];

	auto used = steps({0});
	SuffixPlan plan;
	auto& [kind, modifications] = plan;

	const auto mark_fifth = [&] {
		if (perfect_fifth)
			used.set(7);
		else if (flat_fifth) {
			used.set(6);
			modifications.emplace_back("alterb5");
		} else if (sharp_fifth) {
			used.set(8);
			modifications.emplace_back("alter#5");
		}
	};

	if (diminished_seventh) {
		kind = "dim7";
		used |= steps({3, 6, 9});
	} else if (minor_third && flat_fifth && minor_seventh) {
		kind = "m7b5";
		used |= steps({3, 6, 10});
	} else if (major_third || minor_third) {
		used.set(major_third ? 4 : 3);
		if (sharp_fifth && major_third) {
			used.set(8);
			if (major_seventh) {
				kind = "augmaj7";
				used.set(11);
			} else if (minor_seventh) {
				kind = "aug7";
				used.set(10);
			} else
				kind = "aug";
		} else if (flat_fifth && minor_third && !major_seventh && !minor_seventh) {
			kind = "dim";
			used.set(6);
		} else {
			mark_fifth();

			const std::string prefix = major_third ? "" : "m";

			if (major_seventh || minor_seventh) {
				used.set(major_seventh ? 11 : 10);
				auto [seventh, covered] =
					seventh_kind(intervals & ~used, major_third, major_seventh, modifications.empty());
				kind = std::move(seventh);
				used |= covered;
			} else if (modifications.empty() && intervals[9]) {
				kind = prefix + "6";
				used.set(9);
			} else
				kind = prefix;
		}
	} else {
		const auto suspension = intervals[5] ? 4 : intervals[2] ? 2 : 0;
		if (suspension != 0)
			used.set(suspension == 4 ? 5 : 2);

		const std::string sus = suspension == 4 ? "sus4" : suspension == 2 ? "sus2" : "";

		if (major_seventh) {
			used.set(11);
			kind = "maj7" + sus;
		} else if (minor_seventh) {
			used.set(10);
			kind = "7" + sus;
		} else if (suspension != 0)
			kind = sus;
		else if (perfect_fifth || flat_fifth || sharp_fifth)
			kind = "5";

		mark_fifth();
	}

	const auto has_seventh = major_seventh || minor_seventh || diminished_seventh;
	for (auto step = 0; step < 12; step++)
		if (intervals[step] && !used[step])
			modifications.emplace_back(step == 9 && has_seventh ? "add13" : ADD_NAMES[step]);

	if (!major_third && !minor_third && !kind.contains("sus") && kind != "5")
		modifications.emplace_back("no3");
	if (!perfect_fifth && !flat_fifth && !sharp_fifth)
		modifications.emplace_back("no5");

	return plan;
}

std::string chord_name(const RawChord& chord, const Key& key) {
	static const std::map<std::string, std::string, std::less<>> kinds{
		{"augmaj7", "maj7#5"}, {"aug7", "7#5"}, {"Maj9", "maj9"}, {"Maj11", "maj11"}, {"Maj13", "maj13"},
	};
	static const std::map<std::string, std::string, std::less<>> fifths{{"alterb5", "b5"}, {"alter#5", "#5"}};
	static const std::set<std::string, std::less<>> tensions{"addb9", "add#9", "add#11", "addb13"};

	const auto [bass, pitch_classes] = chord_pitch_classes(chord, key);
	const auto names = detail::pitch_names(detail::spelling_key(chord, key));
	const auto root = detail::root_pitch_class(chord, key);

	std::bitset<12> intervals;
	for (auto pc = 0; pc < 12; pc++)
		if (pitch_classes[pc])
			intervals.set(detail::pitch_class(pc - root));

	const auto [kind, modifications] = detail::suffix_plan(intervals);
	const auto renamed = kinds.find(kind);
	auto name = names[root] + (renamed == kinds.end() ? kind : renamed->second);

	std::string omitted;
	// Altered tensions above a 7th go bare, as in `G7b9`; natural ones keep `add` so digits never run together.
	const auto seventh = intervals[10] || intervals[11] || kind == "dim7";

	for (const auto& modification : modifications)
		if (const auto fifth = fifths.find(modification); fifth != fifths.end())
			name += name == names[root] ? "(" + fifth->second + ")" : fifth->second;
		else if (seventh && tensions.contains(modification))
			name += modification.substr(3);
		else if (modification.starts_with("no"))
			omitted += (omitted.empty() ? "" : ",") + modification;
		else
			name += modification;

	if (!omitted.empty())
		name += "(" + omitted + ")";
	if (bass != root)
		name += "/" + names[bass];

	return name;
}

} // namespace harmonyrl
