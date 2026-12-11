#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <harmonyrl/fraction.hpp>
#include <harmonyrl/sheet.hpp>

#include "core/expected.hpp"

namespace harmonyrl::standalone {

/// A bar of an engraved line, where x = intercept + slope x (t - start) for t in 8th notes from the start of the sheet.
struct EngravedBar {
	/// Counted from 0 across the parts.
	int index;
	int start;
	int length;
	/// Left and right ends of its staff in px.
	float x0;
	float x1;
	double slope;
	double intercept;
};

/// A line of bars of a melody, engraved as SVG at the size Verovio draws it.
struct EngravedLine {
	std::string svg;
	float width;
	float height;
	/// Index of its part in the sheet.
	int part;
	std::vector<EngravedBar> bars;

	/// x in px of `t` 8th notes from the start of the sheet, held to the ends of the line.
	float x_of(Fraction t) const;
};

/// Engraves the melody of a lead sheet with Verovio, 4 bars to a line and each part from a new line.
class Engraver {
public:
	/// An engraver with the Verovio data in `resources`/verovio.
	static Expected<Engraver> create(const std::filesystem::path& resources);

	Engraver(Engraver&& other) noexcept;
	Engraver& operator=(Engraver&& other) noexcept;
	~Engraver();

	/// The lines of `sheet`'s melody alone, the app drawing its title, chords, tempo and sections.
	Expected<std::vector<EngravedLine>> engrave(const LeadSheet& sheet);

private:
	struct Impl;

	explicit Engraver(std::unique_ptr<Impl> impl);

	std::unique_ptr<Impl> impl_;
};

} // namespace harmonyrl::standalone
