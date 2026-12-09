#pragma once

#include <expected>
#include <string>

namespace harmonyrl::standalone {

/// A value, or a message saying what went wrong.
template <class T>
using Expected = std::expected<T, std::string>;

} // namespace harmonyrl::standalone
