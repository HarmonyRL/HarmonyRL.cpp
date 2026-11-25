#include "random.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iterator>
#include <vector>

namespace harmonyrl::detail {

int argmax(std::span<const float> logits) {
	assert(!logits.empty());
	return static_cast<int>(std::distance(logits.begin(), std::ranges::max_element(logits)));
}

int sample(std::span<const float> logits, float temperature, std::mt19937_64& rng) {
	assert(temperature > 0);
	const auto largest = logits[argmax(logits)];
	assert(std::isfinite(largest));

	std::vector<double> weights(logits.size());
	auto total = 0.0;

	for (std::size_t i = 0; i < logits.size(); i++) {
		weights[i] = std::exp((static_cast<double>(logits[i]) - largest) / temperature);
		total += weights[i];
	}

	// Drawn by hand, since the standard distributions give different numbers in each standard library.
	const auto threshold = static_cast<double>(rng() >> 11) * 0x1.0p-53 * total;
	auto cumulative = 0.0;
	auto last = 0;

	for (std::size_t i = 0; i < weights.size(); i++) {
		if (weights[i] == 0)
			continue;

		cumulative += weights[i];
		last = static_cast<int>(i);
		if (threshold < cumulative)
			return last;
	}

	return last;
}

} // namespace harmonyrl::detail
