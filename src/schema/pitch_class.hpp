#pragma once

namespace harmonyrl::detail {

/// `semitone` folded into 0-11, negative values included.
inline int pitch_class(int semitone) {
	return (semitone % 12 + 12) % 12;
}

} // namespace harmonyrl::detail
