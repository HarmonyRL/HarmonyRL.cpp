#include "ui/sheet_view.hpp"

#include <algorithm>
#include <cmath>
#include <expected>
#include <utility>

#include <harmonyrl/render.hpp>
#include <visage/utils.h>

namespace harmonyrl::standalone {

namespace {

constexpr float MARGIN = 24;
/// Room left of the staves for bar numbers.
constexpr float GUTTER = 40;
constexpr float TITLE_ROW = 44;
constexpr float TEMPO_ROW = 24;
constexpr float SECTION_ROW = 24;
constexpr float CHORD_ROW = 24;
constexpr float ROLL_GAP = 8;
constexpr float LINE_GAP = 28;
/// Height of 1 semitone in the piano roll.
constexpr float ROLL_ROW = 2;
/// Semitones shown below the lowest note and above the highest.
constexpr int ROLL_PADDING = 2;

constexpr unsigned TEXT = 0xff202020;
constexpr unsigned CHORD_TEXT = 0xff1a4f9c;
constexpr unsigned STAFF = 0xff000000;
constexpr unsigned ROLL_BACKGROUND = 0xfff1f1f1;
constexpr unsigned ROLL_BARLINE = 0xffc8c8c8;
constexpr unsigned MELODY_NOTE = 0xff2a6fdb;
constexpr unsigned CHORD_NOTE = 0xffe0903a;

std::string section_name(Section section) {
	switch (section) {
	case Section::intro:
		return "Intro";
	case Section::verse:
		return "Verse";
	case Section::pre_chorus:
		return "Pre-chorus";
	case Section::chorus:
		return "Chorus";
	case Section::bridge:
		return "Bridge";
	case Section::instrumental:
		return "Instrumental";
	case Section::outro:
		return "Outro";
	}
	std::unreachable();
}

} // namespace

SheetView::SheetView(visage::Font font) : font_(std::move(font)) {}

Expected<void> SheetView::set_sheet(const LeadSheet& sheet, std::vector<EngravedLine> lines) {
	std::vector<std::optional<Section>> sections;
	std::vector<RollNote> notes;
	std::vector<ChordLabel> labels;

	auto offset = 0;
	for (const auto& part : sheet.parts) {
		const auto& melody = part.melody;
		sections.push_back(melody.section);

		for (const auto& note : melody_notes(melody))
			notes.push_back({offset + note.onset, offset + note.onset + note.duration, note.pitch, false});

		if (part.chords) {
			const auto voicing = chord_notes(melody, *part.chords);
			if (!voicing)
				return std::unexpected(voicing.error().message);

			for (const auto& note : *voicing)
				notes.push_back({offset + note.onset, offset + note.onset + note.duration, note.pitch, true});

			auto at = 0;
			for (const auto& event : *part.chords) {
				labels.push_back({offset + at, event.chord ? chord_name(*event.chord, melody.key_at(at)) : "N.C."});
				at += event.duration;
			}
		}

		offset += melody.length;
	}

	// Chord notes first, so the melody is drawn over them.
	std::ranges::stable_partition(notes, &RollNote::chord);

	lowest_ = 60;
	highest_ = 72;

	if (!notes.empty()) {
		const auto [low, high] = std::ranges::minmax(notes, {}, &RollNote::pitch);
		lowest_ = low.pitch - ROLL_PADDING;
		highest_ = high.pitch + ROLL_PADDING;
	}

	staves_.clear();
	for (const auto& line : lines)
		staves_.emplace_back(
			reinterpret_cast<const unsigned char*>(line.svg.data()), static_cast<int>(line.svg.size())
		);

	title_ = sheet.title;
	tempo_ = sheet.parts.empty() ? std::nullopt : sheet.parts.front().melody.tempo;
	sections_ = std::move(sections);
	lines_ = std::move(lines);
	notes_ = std::move(notes);
	labels_ = std::move(labels);

	redraw();
	return {};
}

float SheetView::height_for(float width) const {
	if (lines_.empty())
		return 0;

	const auto scale = scale_at(width);
	auto height = 2 * MARGIN + header_height();

	for (std::size_t index = 0; index < lines_.size(); index++)
		height += line_height(index, scale);

	return height;
}

float SheetView::scale_at(float width) const {
	const auto widest = std::ranges::max(lines_, {}, &EngravedLine::width).width;
	return std::max(width - 2 * MARGIN - GUTTER, 1.0f) / widest;
}

float SheetView::header_height() const {
	return (title_ ? TITLE_ROW : 0) + (tempo_ ? TEMPO_ROW : 0);
}

float SheetView::line_height(std::size_t index, float scale) const {
	const auto section = section_before(index) ? SECTION_ROW : 0;
	return section + CHORD_ROW + lines_[index].height * scale + ROLL_GAP + roll_height() + LINE_GAP;
}

float SheetView::roll_height() const {
	return static_cast<float>(highest_ - lowest_ + 1) * ROLL_ROW;
}

std::optional<Section> SheetView::section_before(std::size_t index) const {
	const auto part = lines_[index].part;

	if (index > 0 && lines_[index - 1].part == part)
		return std::nullopt;
	return sections_[part];
}

void SheetView::draw(visage::Canvas& canvas) {
	if (lines_.empty())
		return;

	const auto scale = scale_at(width());
	const auto left = MARGIN + GUTTER;
	const auto chord_font = font_.withSize(15);
	auto y = MARGIN;

	canvas.setColor(TEXT);
	if (title_) {
		canvas.text(*title_, font_.withSize(24), visage::Font::kCenter, 0, y, width(), TITLE_ROW);
		y += TITLE_ROW;
	}
	if (tempo_) {
		canvas.text(
			visage::String{U"\u2669 = "} + std::to_string(*tempo_), font_, visage::Font::kLeft, left, y, width() - left,
			TEMPO_ROW
		);

		y += TEMPO_ROW;
	}

	for (std::size_t index = 0; index < lines_.size(); index++) {
		const auto& line = lines_[index];
		const auto start = line.bars.front().start;
		const auto end = line.bars.back().start + line.bars.back().length;
		const auto x_of = [&](Fraction t) { return left + scale * line.x_of(t); };

		if (const auto section = section_before(index)) {
			canvas.setColor(TEXT);
			canvas.text(
				section_name(*section), font_.withSize(16), visage::Font::kLeft, MARGIN, y, width() - MARGIN,
				SECTION_ROW
			);

			y += SECTION_ROW;
		}

		canvas.setColor(CHORD_TEXT);
		for (const auto& [onset, name] : labels_)
			if (onset >= start && onset < end)
				canvas.text(name, chord_font, visage::Font::kLeft, x_of(onset), y, width() - x_of(onset), CHORD_ROW);

		y += CHORD_ROW;

		const auto staff_height = line.height * scale;
		auto& staff = staves_[index];
		staff.setDimensions(
			static_cast<int>(std::round(line.width * scale)), static_cast<int>(std::round(staff_height)), dpiScale()
		);

		canvas.setColor(STAFF);
		canvas.svg(staff, left, y);
		canvas.setColor(TEXT);
		canvas.text(
			std::to_string(line.bars.front().index + 1), font_, visage::Font::kRight, MARGIN, y, GUTTER - 8,
			staff_height
		);

		y += staff_height + ROLL_GAP;

		const auto roll = roll_height();
		for (const auto& bar : line.bars) {
			const auto x0 = left + scale * bar.x0;
			const auto x1 = left + scale * bar.x1;

			canvas.setColor(ROLL_BACKGROUND);
			canvas.fill(x0, y, x1 - x0, roll);
			canvas.setColor(ROLL_BARLINE);
			canvas.fill(x0, y, 1, roll);
			canvas.fill(x1 - 1, y, 1, roll);
		}

		for (const auto& note : notes_) {
			if (note.offset <= start || note.onset >= end)
				continue;

			const auto x0 = x_of(std::max(note.onset, Fraction{start}));
			const auto x1 = x_of(std::min(note.offset, Fraction{end}));

			canvas.setColor(note.chord ? CHORD_NOTE : MELODY_NOTE);
			canvas.fill(
				x0, y + static_cast<float>(highest_ - note.pitch) * ROLL_ROW, std::max(x1 - x0 - 1, 1.0f), ROLL_ROW
			);
		}

		y += roll + LINE_GAP;
	}
}

} // namespace harmonyrl::standalone
