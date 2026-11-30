#pragma once

#include <map>
#include <string_view>
#include <utility>
#include <vector>

#include <mx/api/NoteData.h>
#include <mx/api/PitchData.h>

#include "harmonyrl/error.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"

namespace harmonyrl::detail::score {

/// Ticks in a quarter note, so that 1 tick is a 256th-note triplet, 1/48 of an 8th note.
inline constexpr int TICKS_PER_QUARTER = 96;
inline constexpr int TICKS_PER_EIGHTH = TICKS_PER_QUARTER / 2;

/// The step and alter of a pitch name such as "C#".
std::pair<mx::api::Step, int> step_of(std::string_view name);

/// Keys whose signature is written, by the 8th note of the barline they are written at.
std::map<int, Key> key_signatures(const Melody& melody);

/// The notes and rests of `melody` in ticks, or a file error for a pitch that MusicXML cannot write.
Result<std::vector<mx::api::NoteData>> staff_notes(const Melody& melody, const std::map<int, Key>& signatures);

} // namespace harmonyrl::detail::score
