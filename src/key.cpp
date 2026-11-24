#include "harmonyrl/key.hpp"

#include <utility>

namespace harmonyrl {

std::array<int, 7> scale(Mode mode) {
	switch (mode) {
	case Mode::major:
		return {0, 2, 4, 5, 7, 9, 11};
	case Mode::minor:
		return {0, 2, 3, 5, 7, 8, 10};
	case Mode::dorian:
		return {0, 2, 3, 5, 7, 9, 10};
	case Mode::phrygian:
		return {0, 1, 3, 5, 7, 8, 10};
	case Mode::lydian:
		return {0, 2, 4, 6, 7, 9, 11};
	case Mode::mixolydian:
		return {0, 2, 4, 5, 7, 9, 10};
	case Mode::locrian:
		return {0, 1, 3, 5, 6, 8, 10};
	case Mode::harmonic_minor:
		return {0, 2, 3, 5, 7, 8, 11};
	case Mode::phrygian_dominant:
		return {0, 1, 4, 5, 7, 8, 10};
	}
	std::unreachable();
}

} // namespace harmonyrl
