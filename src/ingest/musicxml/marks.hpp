#pragma once

#include <optional>
#include <utility>
#include <vector>

#include <mx/api/PartData.h>
#include <mx/api/ScoreData.h>

#include "harmonyrl/error.hpp"
#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/meter.hpp"

namespace harmonyrl::detail::musicxml {

/// Where a part starts in 8th notes, with its meter and section.
struct PartStart {
	int start;
	Meter meter;
	std::optional<Section> section;
};

/// The major key that the 1st key signature of `part`, or else of the score, names.
std::optional<Key> declared_key(const mx::api::ScoreData& score, const mx::api::PartData& part);

/// The key that signature names with its mode, if it states one.
std::optional<Key> stated_key(const mx::api::ScoreData& score, const mx::api::PartData& part);

/// Where each part starts: at the 1st measure, a change of time signature, and a rehearsal mark.
Result<std::vector<PartStart>>
part_starts(const mx::api::PartData& part, const std::vector<Fraction>& starts, Fraction pickup);

/// Quarter-note tempo marks of `score` in time order, with where they take effect in 8th notes.
std::vector<std::pair<Fraction, double>> tempos(const mx::api::ScoreData& score, Fraction pickup);

/// Beat tempo of the last mark at or before `start`, or of the 1st mark when none is.
std::optional<int> tempo_at(const std::vector<std::pair<Fraction, double>>& tempos, int start, const Meter& meter);

} // namespace harmonyrl::detail::musicxml
