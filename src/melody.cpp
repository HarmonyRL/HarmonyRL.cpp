#include "harmonyrl/melody.hpp"

#include <algorithm>
#include <cassert>
#include <iterator>

namespace harmonyrl {

Key Melody::key_at(Fraction position) const {
	const auto after =
		std::ranges::upper_bound(keys, position, {}, [](const KeySpan& span) { return Fraction{span.start}; });
	assert(after != keys.begin());

	return std::prev(after)->key;
}

} // namespace harmonyrl
