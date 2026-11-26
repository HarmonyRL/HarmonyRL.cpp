#pragma once

#include <cstdint>
#include <random>
#include <span>

namespace harmonyrl::detail {

/// Index of the largest of `logits`.
int argmax(std::span<const float> logits);

/// Index drawn from softmax(`logits` / `temperature`), where masked values are -inf.
int sample(std::span<const float> logits, float temperature, std::mt19937_64& rng);

/// Seed of attempt `index` of a call seeded with `seed`, unrelated of the seeds of its other attempts.
std::uint64_t derive_seed(std::uint64_t seed, std::uint64_t index);

} // namespace harmonyrl::detail
