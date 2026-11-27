#pragma once

#include "harmonyrl/key.hpp"

namespace harmonyrl::detail {

/// Sharps, or flats when negative, in the key signature of `key`.
int key_sharps(const Key& key);

} // namespace harmonyrl::detail
