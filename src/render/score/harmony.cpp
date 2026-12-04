#include "render/score/harmony.hpp"

#include <bitset>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "harmonyrl/pitch.hpp"
#include "render/score/notes.hpp"
#include "render/symbol.hpp"
#include "schema/pitch_class.hpp"

namespace harmonyrl::detail::score {

namespace {

namespace api = mx::api;

/// A <degree> of a chord symbol.
struct Degree {
	api::ExtensionType type;
	api::ExtensionNumber number;
	int alter;
};

/// The MusicXML kind of a kind token, with the degrees it adds after the modifications.
struct Kind {
	api::ChordKind kind;
	std::vector<Degree> degrees;
};

const std::map<std::string, Kind, std::less<>>& kinds() {
	using enum api::ChordKind;
	using enum api::ExtensionType;
	using enum api::ExtensionNumber;

	static const std::map<std::string, Kind, std::less<>> table{
		{"", {major, {}}},
		{"m", {minor, {}}},
		{"6", {majorSixth, {}}},
		{"m6", {minorSixth, {}}},
		{"dim", {diminished, {}}},
		{"dim7", {diminishedSeventh, {}}},
		{"m7b5", {halfDiminished, {}}},
		{"aug", {augmented, {}}},
		{"aug7", {augmentedSeventh, {}}},
		{"augmaj7", {majorSeventh, {{alter, fifth, 1}}}},
		{"maj7", {majorSeventh, {}}},
		{"7", {dominant, {}}},
		{"mM7", {majorMinor, {}}},
		{"m7", {minorSeventh, {}}},
		{"Maj9", {majorNinth, {}}},
		{"9", {dominantNinth, {}}},
		{"m9", {minorNinth, {}}},
		{"mM9", {majorMinor, {{add, ninth, 0}}}},
		{"Maj11", {major11Th, {}}},
		{"11", {dominant11Th, {}}},
		{"m11", {minor11Th, {}}},
		{"mM11", {majorMinor, {{add, ninth, 0}, {add, eleventh, 0}}}},
		{"Maj13", {major13Th, {}}},
		{"13", {dominant13Th, {}}},
		{"m13", {minor13Th, {}}},
		{"mM13", {majorMinor, {{add, ninth, 0}, {add, eleventh, 0}, {add, thirteenth, 0}}}},
		{"7sus4", {suspendedFourth, {{add, seventh, 0}}}},
		{"sus4", {suspendedFourth, {}}},
		{"7sus2", {suspendedSecond, {{add, seventh, 0}}}},
		{"sus2", {suspendedSecond, {}}},
		{"5", {power, {}}},
		// MusicXML has no kind for these, so they are written as "other" with their name.
		{"maj7sus2", {other, {}}},
		{"maj7sus4", {other, {}}},
	};

	return table;
}

const std::map<std::string, Degree, std::less<>>& modifications() {
	using enum api::ExtensionType;
	using enum api::ExtensionNumber;

	static const std::map<std::string, Degree, std::less<>> table{
		{"addb9", {add, ninth, -1}},       {"add9", {add, ninth, 0}},      {"add#9", {add, ninth, 1}},
		{"add3", {add, third, 0}},         {"add11", {add, eleventh, 0}},  {"add#11", {add, eleventh, 1}},
		{"add5", {add, fifth, 0}},         {"add6", {add, sixth, 0}},      {"add13", {add, thirteenth, 0}},
		{"addb13", {add, thirteenth, -1}}, {"add7", {add, seventh, 0}},    {"add#7", {add, seventh, 1}},
		{"alterb5", {alter, fifth, -1}},   {"alter#5", {alter, fifth, 1}}, {"no3", {remove, third, 0}},
		{"no5", {remove, fifth, 0}},
	};

	return table;
}

} // namespace

api::ChordData chord_data(const std::optional<RawChord>& chord, const Key& key) {
	api::ChordData result;

	if (!chord) {
		// A root is required.
		result.rootText = "";
		result.chordKind = api::ChordKind::none;
		result.text = "N.C.";
		return result;
	}

	const auto [bass, pitch_classes] = chord_pitch_classes(*chord, key);
	const auto names = pitch_names(spelling_key(*chord, key));
	const auto root = root_pitch_class(*chord, key);

	std::bitset<12> intervals;
	for (auto pc = 0; pc < 12; pc++)
		if (pitch_classes[pc])
			intervals.set(pitch_class(pc - root));

	const auto plan = suffix_plan(intervals);
	const auto& kind = kinds().find(plan.kind)->second;

	result.chordKind = kind.kind;
	if (kind.kind == api::ChordKind::other)
		result.text = plan.kind;

	std::tie(result.root, result.rootAlter) = step_of(names[root]);
	if (bass != root)
		std::tie(result.bass, result.bassAlter) = step_of(names[bass]);

	std::vector<Degree> degrees;
	for (const auto& modification : plan.modifications)
		if (modification == "add6" && kind.kind == api::ChordKind::power)
			degrees.push_back({api::ExtensionType::add, api::ExtensionNumber::thirteenth, 0});
		else
			degrees.push_back(modifications().find(modification)->second);

	degrees.insert(degrees.end(), kind.degrees.begin(), kind.degrees.end());

	for (const auto& degree : degrees) {
		auto& extension = result.extensions.emplace_back();
		extension.extensionType = degree.type;
		extension.extensionNumber = degree.number;
		extension.setAlterValue(degree.alter);
	}

	return result;
}

} // namespace harmonyrl::detail::score
