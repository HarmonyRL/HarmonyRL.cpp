#include "ui/sheet_view.hpp"

#include <algorithm>
#include <cmath>
#include <expected>
#include <ranges>
#include <span>
#include <utility>

#include <harmonyrl/chord.hpp>
#include <harmonyrl/render.hpp>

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
constexpr unsigned CHANGED = 0xffd81b60;
constexpr unsigned SELECTION = 0xff1a73e8;
constexpr unsigned SELECTION_SHADE = 0x1a1a73e8;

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

/// Whether an event of `events` starts `chord` at `onset` 8th notes.
bool starts(std::span<const ChordEvent> events, const std::optional<RawChord>& chord, int onset) {
	auto at = 0;

	for (const auto& event : events) {
		if (at == onset)
			return event.chord == chord;

		at += event.duration;
	}

	return false;
}

} // namespace

SheetView::SheetView(visage::Font font) : font_(std::move(font)) {}

Expected<void> SheetView::set_sheet(const LeadSheet& sheet, std::vector<EngravedLine> lines) {
	auto chords = chords_of(sheet, sheet);
	if (!chords)
		return std::unexpected(chords.error());

	sections_.clear();
	melody_.clear();

	auto start = 0;
	for (const auto& part : sheet.parts) {
		sections_.push_back(part.melody.section);
		for (const auto& note : part.melody.notes)
			melody_.push_back({start + note.onset, start + note.offset(), note.pitch});

		start += part.melody.length;
	}

	staves_.clear();
	for (const auto& line : lines)
		staves_.emplace_back(
			reinterpret_cast<const unsigned char*>(line.svg.data()), static_cast<int>(line.svg.size())
		);

	title_ = sheet.title;
	tempo_ = sheet.parts.empty() ? std::nullopt : sheet.parts.front().melody.tempo;
	lines_ = std::move(lines);
	chords_ = std::move(*chords);

	lowest_ = highest_ = melody_.empty() ? 60 : melody_.front().pitch;
	widen_roll(melody_);
	widen_roll(chords_.notes);

	clear_selection();
	redraw();

	return {};
}

Expected<void> SheetView::show_chords(const LeadSheet& sheet, const LeadSheet& current) {
	auto chords = chords_of(sheet, current);
	if (!chords)
		return std::unexpected(chords.error());

	chords_ = std::move(*chords);
	// Never narrowed, so that the lines stay put from candidate to candidate.
	widen_roll(chords_.notes);
	redraw();

	return {};
}

Expected<SheetView::Chords> SheetView::chords_of(const LeadSheet& sheet, const LeadSheet& current) {
	Chords chords;
	auto start = 0;

	for (std::size_t i = 0; i < sheet.parts.size(); i++) {
		const auto& [melody, events] = sheet.parts[i];
		const auto& before = current.parts[i].chords;

		if (events) {
			const auto voicing = chord_notes(melody, *events);
			if (!voicing)
				return std::unexpected(voicing.error().message);

			std::vector<Fraction> changes;
			auto at = 0;
			for (const auto& event : *events) {
				const auto changed = before && !starts(*before, event.chord, at);
				if (changed)
					changes.emplace_back(at);

				chords.labels.push_back(
					{start + at, event.chord ? chord_name(*event.chord, melody.key_at(at)) : "N.C.", changed}
				);
				at += event.duration;
			}

			for (const auto& note : *voicing)
				chords.notes.push_back(
					{start + note.onset, start + note.onset + note.duration, note.pitch,
					 std::ranges::contains(changes, note.onset)}
				);
		}

		start += melody.length;
	}

	return chords;
}

void SheetView::widen_roll(const std::vector<RollNote>& notes) {
	for (const auto& note : notes) {
		lowest_ = std::min(lowest_, note.pitch - ROLL_PADDING);
		highest_ = std::max(highest_, note.pitch + ROLL_PADDING);
	}
}

void SheetView::clear_selection() {
	if (!selection_)
		return;

	selection_.reset();
	redraw();
	on_selection(selection_);
}

void SheetView::select_to(int bar) {
	const BarRange bars{std::min(anchor_, bar), std::max(anchor_, bar) + 1};
	if (selection_ && selection_->start == bars.start && selection_->stop == bars.stop)
		return;

	selection_ = bars;
	redraw();
	on_selection(selection_);
}

std::optional<int> SheetView::bar_at(visage::Point point) const {
	if (lines_.empty())
		return std::nullopt;

	const auto scale = scale_at(width());
	const auto x = (point.x - MARGIN - GUTTER) / scale;
	auto bottom = MARGIN + header_height();

	if (point.y < bottom)
		return std::nullopt;

	for (std::size_t index = 0; index < lines_.size(); index++) {
		bottom += line_height(index, scale);
		if (point.y >= bottom)
			continue;

		for (const auto& bar : lines_[index].bars)
			if (x >= bar.x0 && x < bar.x1)
				return bar.index;

		return std::nullopt;
	}

	return std::nullopt;
}

void SheetView::mouseDown(const visage::MouseEvent& e) {
	const auto bar = e.isLeftButton() ? bar_at(e.position) : std::nullopt;
	dragging_ = bar.has_value();
	if (!bar)
		return;

	if (!selection_ || !e.isShiftDown())
		anchor_ = *bar;
	select_to(*bar);
}

void SheetView::mouseDrag(const visage::MouseEvent& e) {
	if (!dragging_)
		return;
	if (const auto bar = bar_at(e.position))
		select_to(*bar);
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

		const auto top = y;
		for (const auto& [onset, name, changed] : chords_.labels) {
			if (onset < start || onset >= end)
				continue;

			canvas.setColor(changed ? CHANGED : CHORD_TEXT);
			canvas.text(name, chord_font, visage::Font::kLeft, x_of(onset), y, width() - x_of(onset), CHORD_ROW);
		}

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

		const auto draw_note = [&](const RollNote& note, unsigned color) {
			if (note.offset <= start || note.onset >= end)
				return;

			const auto x0 = x_of(std::max(note.onset, Fraction{start}));
			const auto x1 = x_of(std::min(note.offset, Fraction{end}));

			canvas.setColor(color);
			canvas.fill(
				x0, y + static_cast<float>(highest_ - note.pitch) * ROLL_ROW, std::max(x1 - x0 - 1, 1.0f), ROLL_ROW
			);
		};

		// The melody last, so that it is drawn over the chords.
		for (const auto& note : chords_.notes)
			draw_note(note, note.changed ? CHANGED : CHORD_NOTE);
		for (const auto& note : melody_)
			draw_note(note, MELODY_NOTE);

		y += roll;

		auto selected = line.bars | std::views::filter([&](const EngravedBar& bar) {
							return selection_ && bar.index >= selection_->start && bar.index < selection_->stop;
						});
		if (!selected.empty()) {
			const auto x0 = left + scale * selected.front().x0;
			const auto x1 = left + scale * selected.back().x1;

			canvas.setColor(SELECTION_SHADE);
			canvas.fill(x0, top, x1 - x0, y - top);
			canvas.setColor(SELECTION);
			canvas.rectangleBorder(x0, top, x1 - x0, y - top, 2);
		}

		y += LINE_GAP;
	}
}

} // namespace harmonyrl::standalone
