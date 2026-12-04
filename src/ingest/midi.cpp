#include "ingest/midi.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "harmonyrl/fraction.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/meter.hpp"
#include "harmonyrl/sheet.hpp"
#include "schema/pitch_class.hpp"
#include "schema/validate.hpp"
#include "smf.hpp"

namespace harmonyrl::detail {

namespace {

/// Ticks past this mark a corrupt file.
constexpr std::int64_t MAX_TICK = 10'000'000;
constexpr int DRUM_CHANNEL = 9;

/// Microseconds per quarter note until the 1st tempo change, 120 BPM.
constexpr std::uint32_t DEFAULT_TEMPO = 500'000;

/// Tonic of the major key with each key signature, by sharps + 7.
constexpr std::array<int, 15> MAJOR_TONICS{11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1};

/// A note of a MIDI track, timed in ticks.
struct TickNote {
	std::int64_t start;
	std::int64_t end;
	int pitch;
};

/// The notes of 1 channel of 1 track.
struct Instrument {
	int channel;
	std::vector<TickNote> notes;
};

/// What track 0 sets.
struct Conductor {
	std::vector<std::pair<int, Meter>> meters;
	std::vector<std::pair<Fraction, double>> tempos;
	std::optional<Key> declared_key;
	/// The key the 1st key signature names with its major or minor flag.
	std::optional<Key> stated_key;
};

/// The instruments with notes, by track and then by the end of their 1st note.
std::vector<Instrument> instruments(const smf::File& file) {
	std::vector<Instrument> result;

	for (const auto& track : file.tracks) {
		const auto first = result.size();
		// Starts of the notes still sounding, by channel and pitch, oldest first.
		std::map<std::pair<int, int>, std::deque<std::int64_t>> sounding;

		for (const auto& event : track) {
			const auto kind = event.status & 0xF0;
			if (kind != smf::NOTE_OFF && kind != smf::NOTE_ON)
				continue;

			const auto channel = event.status & 0x0F;
			const int pitch = event.data[0];
			auto& starts = sounding[{channel, pitch}];
			if (kind == smf::NOTE_ON && event.data[1] > 0) {
				starts.push_back(event.tick);
				continue;
			}

			// A note ending where it starts stays open.
			if (starts.empty() || starts.front() == event.tick)
				continue;

			auto found = std::ranges::find(result.begin() + first, result.end(), channel, &Instrument::channel);
			if (found == result.end())
				found = result.insert(result.end(), Instrument{channel, {}});
			found->notes.push_back({starts.front(), event.tick, pitch});
			starts.pop_front();
		}
	}

	return result;
}

/// How much `notes` look like a melody: many onsets, few of them chords, and not all low.
double melody_score(const std::vector<TickNote>& notes) {
	std::map<std::int64_t, int> onsets;
	auto highest = 0;

	for (const auto& note : notes) {
		onsets[note.start]++;
		highest = std::max(highest, note.pitch);
	}

	const auto chords = std::ranges::count_if(onsets, [](const auto& onset) { return onset.second > 1; });
	const auto polyphonic = static_cast<double>(chords) / static_cast<double>(onsets.size());
	// Height of the top line against the highest note, always 1 above C2 since the 2 are the same note.
	const auto height = highest > 36 ? 1.0 : 0.5;

	return static_cast<double>(onsets.size()) * (1.0 - polyphonic) * (0.25 + height);
}

Result<const Instrument*> select_instrument(const std::vector<Instrument>& instruments, std::optional<int> part) {
	if (part) {
		if (*part < 0 || *part >= std::ssize(instruments))
			return file_error(std::format("part {} out of range (0-{})", *part, std::ssize(instruments) - 1));

		return &instruments[*part];
	}

	const Instrument* best = nullptr;
	auto best_score = 0.0;

	for (const auto& instrument : instruments) {
		if (instrument.channel == DRUM_CHANNEL)
			continue;

		const auto score = melody_score(instrument.notes);
		if (!best || score > best_score) {
			best = &instrument;
			best_score = score;
		}
	}

	if (!best)
		return file_error("no pitched notes in any MIDI track");

	return best;
}

Fraction eighths(std::int64_t tick, int division) {
	return snap({2 * tick, division});
}

/// Quarter notes per minute through the seconds per tick.
double quarter_bpm(std::uint32_t microseconds, int division) {
	const auto seconds_per_tick = 60.0 / (6e7 / microseconds * division);
	return 60.0 / (seconds_per_tick * division);
}

Result<Conductor> read_conductor(const std::vector<smf::Event>& track, int division) {
	Conductor result{{}, {{0, quarter_bpm(DEFAULT_TEMPO, division)}}, {}, {}};

	for (const auto& event : track) {
		if (event.status != smf::META)
			continue;

		const auto& data = event.data;
		switch (event.meta_type) {
		case smf::TEMPO: {
			const auto microseconds = data.size() < 3 ? 0u : std::uint32_t{data[0]} << 16 | data[1] << 8 | data[2];
			if (microseconds == 0)
				return file_error(std::format("a malformed tempo change at tick {}", event.tick));

			result.tempos.emplace_back(eighths(event.tick, division), quarter_bpm(microseconds, division));
			break;
		}
		case smf::TIME_SIGNATURE: {
			if (data.size() < 2)
				return file_error(std::format("a malformed time signature at tick {}", event.tick));

			// Denominators this large are unsupported either way; the cap keeps the shift defined.
			auto meter = meter_from_ratio(data[0], 1 << std::min<int>(data[1], 30));
			if (!meter)
				return file_error(std::move(meter).error().message);

			const auto start = eighths(event.tick, division);
			if (start.denominator() != 1)
				return file_error(std::format("a time signature change at tick {} is off the 8th notes", event.tick));

			auto& meters = result.meters;
			if (!meters.empty() && meters.back().first == start.numerator())
				meters.pop_back();
			if (meters.empty() || meters.back().second != *meter)
				meters.emplace_back(static_cast<int>(start.numerator()), *meter);

			break;
		}
		case smf::KEY_SIGNATURE: {
			if (result.declared_key)
				break;

			const auto sharps = data.empty() ? 0 : static_cast<std::int8_t>(data[0]);
			if (data.size() < 2 || sharps < -7 || sharps > 7)
				return file_error(std::format("a malformed key signature at tick {}", event.tick));

			result.declared_key = Key{MAJOR_TONICS[sharps + 7], Mode::major};
			result.stated_key =
				data[1] == 1 ? Key{pitch_class(result.declared_key->tonic + 9), Mode::minor} : *result.declared_key;

			break;
		}
		default:
			break;
		}
	}

	if (result.meters.empty() || result.meters.front().first != 0)
		return file_error("no time signature at the start of the MIDI file");

	return result;
}

} // namespace

Result<SheetImport> lead_sheet_from_midi(const std::filesystem::path& path, const ReadOptions& options) {
	std::ifstream stream{path, std::ios::binary};
	if (!stream)
		return file_error("cannot open the MIDI file");

	std::vector<std::uint8_t> bytes;
	try {
		bytes.assign(std::istreambuf_iterator<char>{stream}, {});
	} catch (const std::ios_base::failure& error) {
		return file_error(std::format("cannot read the MIDI file: {}", error.what()));
	}

	auto file = smf::parse(bytes);
	if (!file)
		return std::unexpected(std::move(file).error());

	for (const auto& track : file->tracks)
		if (!track.empty() && track.back().tick > MAX_TICK)
			return file_error(
				std::format("the MIDI file has a largest tick of {}, it is likely corrupt", track.back().tick)
			);

	const auto found = instruments(*file);
	const auto chosen = select_instrument(found, options.part);
	if (!chosen)
		return std::unexpected(chosen.error());

	const auto division = file->division;
	std::vector<Note> notes;

	for (const auto& raw : (*chosen)->notes) {
		const auto onset = eighths(raw.start, division);
		const auto duration = eighths(raw.end, division) - onset;
		if (duration > 0)
			notes.push_back({onset, duration, raw.pitch});
	}

	// An instrument was found, so there is a track 0.
	const auto conductor = read_conductor(file->tracks.front(), division);
	if (!conductor)
		return std::unexpected(conductor.error());

	const auto given = options.key ? options.key : conductor->stated_key;
	const auto key = given ? *given : estimate_key(notes);

	Fraction last;
	for (const auto& note : notes)
		last = std::max(last, note.offset());

	const auto& meters = conductor->meters;
	std::vector<SheetPart> parts;

	for (std::size_t index = 0; index < meters.size(); index++) {
		const auto [start, meter] = meters[index];
		const auto bar = meter.bar_eighths();

		auto end = 0;
		if (index + 1 < meters.size())
			end = meters[index + 1].first;
		else {
			const auto rest = last - start;
			const auto bars = Fraction{rest.numerator(), rest.denominator() * bar}.ceil();

			end = start + static_cast<int>(std::max<std::int64_t>(1, bars)) * bar;
		}

		auto quarter = 0.0;
		for (const auto& [position, bpm] : conductor->tempos)
			if (position <= start)
				quarter = bpm;

		std::vector<Note> part_notes;
		for (const auto& note : notes)
			if (start <= note.onset && note.onset < end)
				part_notes.push_back(
					{note.onset - start, std::min(note.offset(), Fraction{end}) - note.onset, note.pitch}
				);

		auto melody = build_melody(
			std::move(part_notes), meter, {KeySpan{0, key}}, end - start, beat_tempo_from_quarter(quarter, meter)
		);
		if (!melody)
			return std::unexpected(std::move(melody).error());

		parts.push_back({std::move(*melody), std::nullopt});
	}

	return SheetImport{LeadSheet{std::move(parts), std::nullopt}, conductor->declared_key};
}

} // namespace harmonyrl::detail
