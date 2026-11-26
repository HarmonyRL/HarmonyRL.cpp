#include "schema/vocab.hpp"

#include <algorithm>
#include <cassert>
#include <initializer_list>
#include <iterator>
#include <utility>

#include <nlohmann/json.hpp>

#include "harmonyrl/key.hpp"

namespace harmonyrl::detail {

namespace {

constexpr std::array<Mode, 9> MODES{Mode::major,    Mode::minor,          Mode::dorian,
									Mode::phrygian, Mode::lydian,         Mode::mixolydian,
									Mode::locrian,  Mode::harmonic_minor, Mode::phrygian_dominant};

/// Every subset of `items`.
template <class T>
std::vector<std::vector<T>> subsets(std::initializer_list<T> items) {
	const std::vector<T> pool(items);
	std::vector<std::vector<T>> result;

	for (std::size_t size = 0; size <= pool.size(); ++size) {
		std::vector<bool> picked(pool.size(), false);
		std::fill_n(picked.begin(), size, true);

		do {
			std::vector<T> subset;
			for (std::size_t i = 0; i < pool.size(); i++)
				if (picked[i])
					subset.push_back(pool[i]);

			std::ranges::sort(subset);
			result.push_back(std::move(subset));
		} while (std::ranges::prev_permutation(picked).found);
	}

	return result;
}

const std::vector<std::vector<int>>& suspension_sets() {
	static const auto sets = subsets({2, 4});
	return sets;
}

const std::vector<std::vector<int>>& add_sets() {
	static const auto sets = subsets({4, 6, 9});
	return sets;
}

const std::vector<std::vector<int>>& omit_sets() {
	static const auto sets = subsets({3, 5});
	return sets;
}

const std::vector<std::vector<Alteration>>& alteration_sets() {
	static const auto sets = subsets({
		Alteration::flat5,
		Alteration::sharp5,
		Alteration::flat9,
		Alteration::sharp9,
		Alteration::sharp11,
		Alteration::flat13,
	});
	return sets;
}

template <class T>
std::int64_t index_in(const std::vector<std::vector<T>>& sets, const std::vector<T>& value) {
	const auto found = std::ranges::find(sets, value);
	assert(found != sets.end());
	return std::distance(sets.begin(), found);
}

std::size_t at(Head head) {
	return static_cast<std::size_t>(head);
}

const char* mode_name(Mode mode) {
	switch (mode) {
	case Mode::major:
		return "major";
	case Mode::minor:
		return "minor";
	case Mode::dorian:
		return "dorian";
	case Mode::phrygian:
		return "phrygian";
	case Mode::lydian:
		return "lydian";
	case Mode::mixolydian:
		return "mixolydian";
	case Mode::locrian:
		return "locrian";
	case Mode::harmonic_minor:
		return "harmonicMinor";
	case Mode::phrygian_dominant:
		return "phrygianDominant";
	}
	std::unreachable();
}

const char* alteration_name(Alteration alteration) {
	switch (alteration) {
	case Alteration::sharp11:
		return "#11";
	case Alteration::sharp5:
		return "#5";
	case Alteration::sharp9:
		return "#9";
	case Alteration::flat13:
		return "b13";
	case Alteration::flat5:
		return "b5";
	case Alteration::flat9:
		return "b9";
	}
	std::unreachable();
}

} // namespace

const char* head_name(Head head) {
	switch (head) {
	case Head::root:
		return "root";
	case Head::applied:
		return "applied";
	case Head::borrowed:
		return "borrowed";
	case Head::type:
		return "type";
	case Head::suspensions:
		return "suspensions";
	case Head::adds:
		return "adds";
	case Head::omits:
		return "omits";
	case Head::alterations:
		return "alterations";
	case Head::inversion:
		return "inversion";
	case Head::duration:
		return "duration";
	}
	std::unreachable();
}

int head_size(Head head) {
	switch (head) {
	case Head::root:
		return 8;
	case Head::applied:
		return 8;
	case Head::borrowed:
		return static_cast<int>(MODES.size()) + 1;
	case Head::type:
		return 5;
	case Head::suspensions:
		return static_cast<int>(suspension_sets().size());
	case Head::adds:
		return static_cast<int>(add_sets().size());
	case Head::omits:
		return static_cast<int>(omit_sets().size());
	case Head::alterations:
		return static_cast<int>(alteration_sets().size());
	case Head::inversion:
		return 4;
	case Head::duration:
		return MAX_DURATION;
	}
	std::unreachable();
}

ChordValues values_of(const ChordEvent& event) {
	ChordValues values;
	values.fill(IGNORE);
	values[at(Head::duration)] = event.duration - 1;

	if (!event.chord) {
		values[at(Head::root)] = 0;
		return values;
	}

	const auto& chord = *event.chord;
	values[at(Head::root)] = chord.root;
	values[at(Head::applied)] = chord.applied;
	values[at(Head::borrowed)] = chord.borrowed ? static_cast<std::int64_t>(*chord.borrowed) + 1 : 0;
	values[at(Head::type)] = (chord.type - 5) / 2;
	values[at(Head::suspensions)] = index_in(suspension_sets(), chord.suspensions);
	values[at(Head::adds)] = index_in(add_sets(), chord.adds);
	values[at(Head::omits)] = index_in(omit_sets(), chord.omits);
	values[at(Head::alterations)] = index_in(alteration_sets(), chord.alterations);
	values[at(Head::inversion)] = chord.inversion;

	return values;
}

ChordEvent event_of(const ChordValues& values) {
	const auto duration = static_cast<int>(values[at(Head::duration)]) + 1;
	if (values[at(Head::root)] == 0)
		return {std::nullopt, duration};

	const auto value = [&](Head head) { return values[at(head)]; };
	RawChord chord{
		.root = static_cast<int>(value(Head::root)),
		.type = static_cast<int>(value(Head::type)) * 2 + 5,
		.inversion = static_cast<int>(value(Head::inversion)),
		.applied = static_cast<int>(value(Head::applied)),
		.borrowed = std::nullopt,
		.adds = add_sets()[value(Head::adds)],
		.omits = omit_sets()[value(Head::omits)],
		.alterations = alteration_sets()[value(Head::alterations)],
		.suspensions = suspension_sets()[value(Head::suspensions)],
	};
	if (value(Head::borrowed) != 0)
		chord.borrowed = MODES[value(Head::borrowed) - 1];

	return {std::move(chord), duration};
}

std::vector<bool>
allowed(Head head, const ChordValues& chosen, bool previous_no_chord, int remaining, std::optional<int> no_chord_room) {
	assert(remaining >= 1);
	assert(!no_chord_room || *no_chord_room >= 0);

	std::vector<bool> mask(head_size(head), true);
	switch (head) {
	case Head::root:
		if (previous_no_chord || no_chord_room == 0)
			mask[0] = false;

		break;
	case Head::inversion:
		assert(chosen[at(Head::type)] != IGNORE);

		if (chosen[at(Head::type)] == 0)
			mask[3] = false;

		break;
	case Head::duration: {
		auto longest = remaining;
		if (chosen[at(Head::root)] == 0 && no_chord_room)
			longest = std::min(remaining, *no_chord_room);

		for (auto value = longest + 1; value <= MAX_DURATION; value++)
			mask[value - 1] = false;

		break;
	}
	default:
		break;
	}

	return mask;
}

int no_chord_limit(const Melody& melody) {
	if (!melody.notes.empty() && melody.notes.front().onset > 0)
		return melody.meter.bar_eighths();

	return 0;
}

nlohmann::json head_values_json() {
	const auto range = [](int first, int last) {
		auto values = nlohmann::json::array();
		for (auto value = first; value <= last; value++)
			values.push_back(value);

		return values;
	};

	auto root = range(1, 7);
	root.insert(root.begin(), nullptr);

	auto borrowed = nlohmann::json::array({nullptr});
	for (const auto mode : MODES)
		borrowed.push_back(mode_name(mode));

	auto alterations = nlohmann::json::array();
	for (const auto& set : alteration_sets()) {
		auto names = nlohmann::json::array();
		for (const auto alteration : set)
			names.push_back(alteration_name(alteration));

		alterations.push_back(std::move(names));
	}

	return {
		{head_name(Head::root), std::move(root)},
		{head_name(Head::applied), range(0, 7)},
		{head_name(Head::borrowed), std::move(borrowed)},
		{head_name(Head::type), {5, 7, 9, 11, 13}},
		{head_name(Head::suspensions), suspension_sets()},
		{head_name(Head::adds), add_sets()},
		{head_name(Head::omits), omit_sets()},
		{head_name(Head::alterations), std::move(alterations)},
		{head_name(Head::inversion), range(0, 3)},
		{head_name(Head::duration), range(1, MAX_DURATION)},
	};
}

} // namespace harmonyrl::detail
