#pragma once

#include <filesystem>
#include <span>
#include <vector>

#include <onnxruntime_cxx_api.h>

#include "harmonyrl/error.hpp"

namespace harmonyrl::detail {

/// One ONNX graph of a model, run on the CPU.
class Graph {
public:
  static Result<Graph> open(const std::filesystem::path &path);

  Result<std::vector<Ort::Value>>
  run(std::span<const char *const> input_names,
      std::span<const Ort::Value> inputs,
      std::span<const char *const> output_names) const;

private:
  explicit Graph(Ort::Session session);

  // Session::Run is thread-safe but not const in the ONNX Runtime C++ API.
  mutable Ort::Session session_;
};

} // namespace harmonyrl::detail
