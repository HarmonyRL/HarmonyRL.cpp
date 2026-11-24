#include "harmonyrl/pitch.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace harmonyrl {

namespace {

constexpr std::array<int, 7> STACK{1, 3, 5, 7, 9, 11, 13};

int semitones(const std::array<int, 7>& steps, int index) {
	return steps[index % 7] + 12 * (index / 7);
}

int pitch_class(int semitone) {
	return (semitone % 12 + 12) % 12;
}

int altered_degree(Alteration alteration) {
	switch (alteration) {
	case Alteration::sharp5:
	case Alteration::flat5:
		return 5;
	case Alteration::sharp9:
	case Alteration::flat9:
		return 9;
	case Alteration::sharp11:
		return 11;
	case Alteration::flat13:
		return 13;
	}
	std::unreachable();
}

bool is_sharp(Alteration alteration) {
	return alteration == Alteration::sharp5 || alteration == Alteration::sharp9 || alteration == Alteration::sharp11;
}

} // namespace

ChordPitchClasses chord_pitch_classes(const RawChord& chord, const Key& key) {
	auto steps = scale(chord.borrowed.value_or(key.mode));
	auto root_index = chord.root - 1;

	if (chord.applied != 0) {
		const auto target = steps[root_index];
		const auto major = scale(Mode::major);
		for (std::size_t i = 0; i < steps.size(); ++i)
			steps[i] = target + major[i];
		root_index = chord.applied - 1;
	}

	const auto root = semitones(steps, root_index);
	const auto above_root = [&](int degree) { return semitones(steps, root_index + degree - 1) - root; };

	std::vector<int> slots(STACK.begin(), STACK.begin() + (chord.type + 1) / 2);
	if (!chord.suspensions.empty()) {
		const auto third = slots.erase(std::ranges::find(slots, 3));
		slots.insert(third, chord.suspensions.begin(), chord.suspensions.end());
	}

	// Indexed by chord degree 1-13.
	std::array<std::optional<int>, 14> tones{};
	for (const auto degree : slots)
		tones[degree] = above_root(degree);

	if (chord.applied == 7 && tones[7])
		*tones[7] -= 1;

	for (const auto degree : chord.adds)
		tones[degree] = above_root(degree);

	for (const auto alteration : chord.alterations) {
		const auto degree = altered_degree(alteration);
		tones[degree] = above_root(degree) + (is_sharp(alteration) ? 1 : -1);
	}

	const auto bass = *tones[slots[chord.inversion]];
	for (const auto degree : chord.omits)
		tones[degree].reset();

	ChordPitchClasses result{pitch_class(key.tonic + root + bass), {}};
	for (const auto& tone : tones)
		if (tone)
			result.pitch_classes.set(pitch_class(key.tonic + root + *tone));

	return result;
}

} // namespace harmonyrl
