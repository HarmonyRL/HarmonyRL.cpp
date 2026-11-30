#pragma once

#include <optional>

#include <mx/api/ChordData.h>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/key.hpp"

namespace harmonyrl::detail::score {

/// The <harmony> of `chord` in `key`, or a no-chord symbol.
mx::api::ChordData chord_data(const std::optional<RawChord>& chord, const Key& key);

} // namespace harmonyrl::detail::score
