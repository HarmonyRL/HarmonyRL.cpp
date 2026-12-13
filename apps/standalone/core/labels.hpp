#pragma once

#include <optional>
#include <string>
#include <vector>

#include <harmonyrl/harmonyrl.hpp>

#include "core/document.hpp"

namespace harmonyrl::standalone {

/// The file name, 1st key and meter, and length of `document`.
std::string summary_of(const Document& document);

/// Names of the sheet of `document` and each of its candidates, which differ in `bars` or anywhere.
std::vector<std::string> candidate_names(const Document& document, const std::optional<BarRange>& bars);

} // namespace harmonyrl::standalone
