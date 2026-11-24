#include "harmonyrl/meter.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace harmonyrl {

namespace {

struct StrongBeats {
	int beats_per_bar;
	int beat_unit;
	std::array<int, 4> beats;
	std::size_t count;
};

constexpr std::array<StrongBeats, 12> TABLE{{
	{2, 4, {0}, 1},
	{3, 4, {0}, 1},
	{3, 8, {0}, 1},
	{4, 4, {0, 2}, 2},
	// 3+2 grouping assumed.
	{5, 4, {0, 3}, 2},
	{6, 4, {0, 3}, 2},
	{6, 8, {0, 3}, 2},
	{8, 4, {0, 4}, 2},
	{9, 4, {0, 3, 6}, 3},
	{9, 8, {0, 3, 6}, 3},
	{12, 4, {0, 3, 6, 9}, 4},
	{12, 8, {0, 3, 6, 9}, 4},
}};

constexpr std::array<int, 1> DOWNBEAT{0};

} // namespace

int Meter::eighths_per_beat() const {
	return 8 / beat_unit;
}

int Meter::bar_eighths() const {
	return beats_per_bar * eighths_per_beat();
}

std::span<const int> Meter::strong_beats() const {
	for (const auto& entry : TABLE)
		if (entry.beats_per_bar == beats_per_bar && entry.beat_unit == beat_unit)
			return std::span{entry.beats}.first(entry.count);

	return DOWNBEAT;
}

int Meter::beat_strength(int position) const {
	const auto in_bar = position % bar_eighths();
	if (in_bar % eighths_per_beat() != 0)
		return 0;

	const auto beat = in_bar / eighths_per_beat();
	if (beat == 0)
		return 3;

	return std::ranges::contains(strong_beats(), beat) ? 2 : 1;
}

} // namespace harmonyrl
