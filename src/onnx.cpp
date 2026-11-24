#include "onnx.hpp"

#include <cassert>
#include <format>
#include <utility>

namespace harmonyrl::detail {

namespace {
Ort::Env &environment() {
  static Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "harmonyrl"};
  return env;
}
} // namespace

Result<Graph> Graph::open(const std::filesystem::path &path) {
  if (!std::filesystem::is_regular_file(path))
    return std::unexpected(Error{ErrorCode::model_file,
                                 std::format("{} is missing", path.string())});

  try {
    return Graph{
        Ort::Session{environment(), path.c_str(), Ort::SessionOptions{}}};
  } catch (const Ort::Exception &error) {
    return std::unexpected(
        Error{ErrorCode::model_file,
              std::format("cannot load {}: {}", path.string(), error.what())});
  }
}

Result<std::vector<Ort::Value>>
Graph::run(std::span<const char *const> input_names,
           std::span<const Ort::Value> inputs,
           std::span<const char *const> output_names) const {
  assert(input_names.size() == inputs.size());

  try {
    return session_.Run(Ort::RunOptions{nullptr}, input_names.data(),
                        inputs.data(), inputs.size(), output_names.data(),
                        output_names.size());
  } catch (const Ort::Exception &error) {
    return std::unexpected(Error{ErrorCode::inference, error.what()});
  }
}

Graph::Graph(Ort::Session session) : session_{std::move(session)} {}

} // namespace harmonyrl::detail
