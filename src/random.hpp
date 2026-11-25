#pragma once

#include <random>
#include <span>

namespace harmonyrl::detail {

/// Index of the largest of `logits`.
int argmax(std::span<const float> logits);

/// Index drawn from softmax(`logits` / `temperature`), where masked values are -inf.
int sample(std::span<const float> logits, float temperature, std::mt19937_64& rng);

} // namespace harmonyrl::detail
