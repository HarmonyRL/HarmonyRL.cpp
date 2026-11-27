#pragma once

#include <expected>
#include <string>

namespace harmonyrl {

/// What kind of failure an `Error` reports.
enum class ErrorCode {
	/// An argument breaks a documented requirement.
	invalid_argument,
	/// A model directory lacks a file or holds one this library cannot read.
	model_file,
	/// ONNX Runtime failed while running a model.
	inference,
	/// A file cannot be read or written, or holds what this library cannot read.
	file,
};

/// A failure returned by the library.
struct Error {
	ErrorCode code;
	std::string message;
};

/// A value, or the error that kept it from being computed.
template <class T>
using Result = std::expected<T, Error>;

} // namespace harmonyrl
