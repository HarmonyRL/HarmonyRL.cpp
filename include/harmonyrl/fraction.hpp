#pragma once

#include <compare>
#include <cstdint>

namespace harmonyrl {

/// An exact rational number in lowest terms with a positive denominator.
class Fraction {
public:
	Fraction(std::int64_t numerator = 0, std::int64_t denominator = 1);

	std::int64_t numerator() const { return numerator_; }
	std::int64_t denominator() const { return denominator_; }

	/// Largest integer not above this number.
	std::int64_t floor() const;
	/// Smallest integer not below this number.
	std::int64_t ceil() const;
	double to_double() const;

	friend Fraction operator+(Fraction a, Fraction b);
	friend Fraction operator-(Fraction a, Fraction b);
	friend bool operator==(Fraction a, Fraction b) = default;
	friend std::strong_ordering operator<=>(Fraction a, Fraction b);

private:
	std::int64_t numerator_;
	std::int64_t denominator_;
};

} // namespace harmonyrl
