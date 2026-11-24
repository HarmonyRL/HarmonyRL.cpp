#include "harmonyrl/fraction.hpp"

#include <cassert>
#include <numeric>

namespace harmonyrl {

Fraction::Fraction(std::int64_t numerator, std::int64_t denominator) {
	assert(denominator != 0);

	const auto divisor = std::gcd(numerator, denominator);
	const auto sign = denominator < 0 ? -1 : 1;

	numerator_ = sign * numerator / divisor;
	denominator_ = sign * denominator / divisor;
}

std::int64_t Fraction::floor() const {
	const auto quotient = numerator_ / denominator_;
	return numerator_ % denominator_ < 0 ? quotient - 1 : quotient;
}

std::int64_t Fraction::ceil() const {
	const auto quotient = numerator_ / denominator_;
	return numerator_ % denominator_ > 0 ? quotient + 1 : quotient;
}

double Fraction::to_double() const {
	return static_cast<double>(numerator_) / static_cast<double>(denominator_);
}

Fraction operator+(Fraction a, Fraction b) {
	const auto common = std::lcm(a.denominator_, b.denominator_);
	return {a.numerator_ * (common / a.denominator_) + b.numerator_ * (common / b.denominator_), common};
}

Fraction operator-(Fraction a, Fraction b) {
	return a + Fraction{-b.numerator_, b.denominator_};
}

std::strong_ordering operator<=>(Fraction a, Fraction b) {
	return a.numerator_ * b.denominator_ <=> b.numerator_ * a.denominator_;
}

} // namespace harmonyrl
