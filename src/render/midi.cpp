#include "render/midi.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/meter.hpp"
#include "harmonyrl/render.hpp"
#include "render/symbol.hpp"
#include "schema/validate.hpp"
#include "smf.hpp"

namespace harmonyrl::detail {

namespace {

/// Ticks per quarter note, a multiple of 48 so that every snapped position is a whole tick.
constexpr int DIVISION = 480;
constexpr int TICKS_PER_EIGHTH = DIVISION / 2;
/// Beats per minute of a melody whose tempo is unknown.
constexpr int DEFAULT_TEMPO = 120;
/// Largest tempo a MIDI file holds, in microseconds per quarter note.
constexpr std::uint32_t MAX_TEMPO = 0xFFFFFF;
/// Largest tick a delta time can reach from the start of a track.
constexpr std::int64_t MAX_TICK = 0x0FFFFFFF;

/// The notes of 1 General MIDI program, on its own track and channel.
struct Instrument {
	int program;
	std::vector<smf::Event> events;
};

/// The tick nearest `eighths`, a tie going to the even one.
std::int64_t tick(Fraction eighths) {
	const Fraction ticks{eighths.numerator() * TICKS_PER_EIGHTH, eighths.denominator()};
	auto whole = ticks.floor();
	const auto rest = ticks - Fraction{whole};

	if (rest > Fraction{1, 2} || (rest == Fraction{1, 2} && whole % 2 != 0))
		whole++;

	return whole;
}

/// Microseconds per quarter note.
std::uint32_t tempo_microseconds(double quarter_bpm) {
	const auto seconds_per_tick = 60.0 / (quarter_bpm * DIVISION);
	return static_cast<std::uint32_t>(6e7 / (60.0 / (seconds_per_tick * DIVISION)));
}

smf::Event meta(std::int64_t at, std::uint8_t type, std::vector<std::uint8_t> data) {
	return {at, smf::META, type, std::move(data)};
}

smf::Event message(std::int64_t at, std::uint8_t kind, std::size_t channel, std::vector<std::uint8_t> data) {
	return {at, static_cast<std::uint8_t>(kind | channel), 0, std::move(data)};
}

} // namespace

Result<void> write_midi(const LeadSheet& sheet, const std::filesystem::path& path) {
	const auto& first = sheet.parts.front().melody;
	const auto tempo = first.tempo.value_or(DEFAULT_TEMPO);
	const auto microseconds = tempo_microseconds(tempo * (first.meter.beat_unit == 8 ? 3 : 2) / 2.0);

	if (microseconds > MAX_TEMPO)
		return file_error(std::format("a tempo of {} is too slow for a MIDI file", tempo));

	std::int64_t length = 0;
	for (const auto& part : sheet.parts)
		length += part.melody.length;

	if (length * TICKS_PER_EIGHTH > MAX_TICK)
		return file_error(std::format("{} 8th notes are too long for a MIDI file", length));

	std::vector<smf::Event> conductor{meta(
		0, smf::TEMPO,
		{static_cast<std::uint8_t>(microseconds >> 16), static_cast<std::uint8_t>(microseconds >> 8),
		 static_cast<std::uint8_t>(microseconds)}
	)};
	std::vector<Instrument> instruments;
	std::optional<Meter> previous_meter;
	std::optional<Key> previous_key;
	auto start = 0;

	for (const auto& part : sheet.parts) {
		const auto& melody = part.melody;
		if (melody.meter != previous_meter) {
			const auto beat_unit = static_cast<unsigned>(melody.meter.beat_unit);
			conductor.push_back(meta(
				tick(start), smf::TIME_SIGNATURE,
				{static_cast<std::uint8_t>(melody.meter.beats_per_bar),
				 static_cast<std::uint8_t>(std::countr_zero(beat_unit)), 24, 8}
			));
			previous_meter = melody.meter;
		}

		for (const auto& span : melody.keys)
			if (span.key != previous_key) {
				const auto minor = span.key.mode == Mode::minor || span.key.mode == Mode::harmonic_minor;
				conductor.push_back(meta(
					tick(start + span.start), smf::KEY_SIGNATURE,
					{static_cast<std::uint8_t>(key_sharps(span.key)), static_cast<std::uint8_t>(minor)}
				));
				previous_key = span.key;
			}

		auto notes = melody_notes(melody);
		if (part.chords) {
			auto chords = chord_notes(melody, *part.chords);
			if (!chords)
				return std::unexpected(std::move(chords).error());

			notes.insert(notes.end(), chords->begin(), chords->end());

			auto position = 0;
			for (const auto& event : *part.chords) {
				const auto name = event.chord ? chord_name(*event.chord, melody.key_at(position)) : std::string{"N.C."};
				conductor.push_back(meta(tick(start + position), smf::MARKER, {name.begin(), name.end()}));
				position += event.duration;
			}
		}

		for (const auto& note : notes) {
			const auto on = tick(start + note.onset);
			const auto off = tick(start + note.onset + note.duration);
			// A note shorter than half a tick has no length to write.
			if (off == on)
				continue;

			auto found = std::ranges::find(instruments, note.program, &Instrument::program);
			if (found == instruments.end())
				found = instruments.insert(instruments.end(), Instrument{note.program, {}});

			const auto channel = static_cast<std::size_t>(found - instruments.begin());
			const auto pitch = static_cast<std::uint8_t>(note.pitch);
			found->events.push_back(
				message(on, smf::NOTE_ON, channel, {pitch, static_cast<std::uint8_t>(note.velocity)})
			);
			found->events.push_back(message(off, smf::NOTE_OFF, channel, {pitch, 0}));
		}

		start += melody.length;
	}

	std::ranges::stable_sort(conductor, {}, &smf::Event::tick);
	smf::File file{DIVISION, {std::move(conductor)}};

	for (std::size_t channel = 0; channel < instruments.size(); channel++) {
		auto& events = instruments[channel].events;
		// Note-offs before note-ons at a tick, so a repeated pitch does not cut short the note after it.
		std::ranges::stable_sort(events, {}, [](const smf::Event& event) {
			return std::pair{event.tick, (event.status & 0xF0) == smf::NOTE_ON};
		});

		const auto program = static_cast<std::uint8_t>(instruments[channel].program);
		events.insert(events.begin(), message(0, smf::PROGRAM_CHANGE, channel, {program}));
		file.tracks.push_back(std::move(events));
	}

	const auto bytes = smf::serialize(file);
	std::ofstream stream{path, std::ios::binary};
	stream.write(reinterpret_cast<const char*>(bytes.data()), std::ssize(bytes));
	stream.close();
	if (!stream)
		return file_error("cannot write the MIDI file");

	return {};
}

} // namespace harmonyrl::detail
