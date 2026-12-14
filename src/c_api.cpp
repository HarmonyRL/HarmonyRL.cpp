#include "harmonyrl/harmonyrl.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "harmonyrl/chord.hpp"
#include "harmonyrl/error.hpp"
#include "harmonyrl/fraction.hpp"
#include "harmonyrl/harmonyrl.hpp"
#include "harmonyrl/ingest.hpp"
#include "harmonyrl/key.hpp"
#include "harmonyrl/melody.hpp"
#include "harmonyrl/pitch.hpp"
#include "harmonyrl/render.hpp"
#include "harmonyrl/sheet.hpp"
#include "schema/validate.hpp"
#include "sheet_ops.hpp"

namespace {

using namespace harmonyrl;
using detail::invalid;

static_assert(HARMONYRL_MAX_CANDIDATES == MAX_CANDIDATES);

template <class T, std::size_t N>
using Flags = std::array<std::pair<std::uint32_t, T>, N>;

// In the order a RawChord keeps its lists.
constexpr Flags<int, 3> ADDS{{{HARMONYRL_ADD4, 4}, {HARMONYRL_ADD6, 6}, {HARMONYRL_ADD9, 9}}};
constexpr Flags<int, 2> OMITS{{{HARMONYRL_OMIT3, 3}, {HARMONYRL_OMIT5, 5}}};
constexpr Flags<int, 2> SUSPENSIONS{{{HARMONYRL_SUS2, 2}, {HARMONYRL_SUS4, 4}}};
constexpr Flags<Alteration, 6> ALTERATIONS{{
	{HARMONYRL_SHARP11, Alteration::sharp11},
	{HARMONYRL_SHARP5, Alteration::sharp5},
	{HARMONYRL_SHARP9, Alteration::sharp9},
	{HARMONYRL_FLAT13, Alteration::flat13},
	{HARMONYRL_FLAT5, Alteration::flat5},
	{HARMONYRL_FLAT9, Alteration::flat9},
}};
constexpr std::uint32_t ALL_CHANGES = (HARMONYRL_FLAT13 << 1) - 1;

thread_local std::string last_error;

harmonyrl_status fail(const Error& error) {
	last_error = error.message;

	switch (error.code) {
	case ErrorCode::invalid_argument:
		return HARMONYRL_INVALID_ARGUMENT;
	case ErrorCode::model_file:
		return HARMONYRL_MODEL_FILE;
	case ErrorCode::inference:
		return HARMONYRL_INFERENCE;
	case ErrorCode::file:
		return HARMONYRL_FILE;
	}
	std::unreachable();
}

/// Status of `call`, which returns a `Result<void>`, with no exception let through to C.
template <class Call>
harmonyrl_status guard(Call call) {
	try {
		const Result<void> result = call();
		return result ? HARMONYRL_OK : fail(result.error());
	} catch (const std::exception& error) {
		last_error = error.what();
	} catch (...) {
		last_error = "unknown exception";
	}
	return HARMONYRL_INTERNAL;
}

std::filesystem::path path_of(const char* utf8) {
	return std::u8string{utf8, utf8 + std::strlen(utf8)};
}

template <class T, std::size_t N>
std::vector<T> picked(const Flags<T, N>& flags, std::uint32_t changes) {
	std::vector<T> values;
	for (const auto& [flag, value] : flags)
		if (changes & flag)
			values.push_back(value);
	return values;
}

template <class T, std::size_t N>
std::uint32_t flags_of(const Flags<T, N>& flags, const std::vector<T>& values) {
	std::uint32_t changes = 0;
	for (const auto& [flag, value] : flags)
		if (std::ranges::contains(values, value))
			changes |= flag;
	return changes;
}

Result<Fraction> from_c(const harmonyrl_fraction& value) {
	if (value.denominator < 1)
		return invalid(std::format("denominator must be positive, got {}", value.denominator));
	return Fraction{value.numerator, value.denominator};
}

Result<Mode> mode_from_c(std::int32_t mode) {
	if (mode < HARMONYRL_MAJOR || mode > HARMONYRL_PHRYGIAN_DOMINANT)
		return invalid(std::format("mode must be {}-{}, got {}", +HARMONYRL_MAJOR, +HARMONYRL_PHRYGIAN_DOMINANT, mode));
	return static_cast<Mode>(mode - HARMONYRL_MAJOR);
}

Result<Key> from_c(const harmonyrl_key& key) {
	if (key.tonic < 0 || key.tonic > 11)
		return invalid(std::format("tonic must be a pitch class in 0..11, got {}", key.tonic));
	return mode_from_c(key.mode).transform([&](Mode mode) { return Key{key.tonic, mode}; });
}

Result<RawChord> from_c(const harmonyrl_chord& chord) {
	if (chord.changes & ~ALL_CHANGES)
		return invalid(std::format("changes must combine HARMONYRL_ADD4 to HARMONYRL_FLAT13, got {}", chord.changes));

	std::optional<Mode> borrowed;
	if (chord.borrowed != 0) {
		const auto mode = mode_from_c(chord.borrowed);
		if (!mode)
			return std::unexpected(mode.error());
		borrowed = *mode;
	}

	RawChord result{
		.root = chord.root,
		.type = chord.type,
		.inversion = chord.inversion,
		.applied = chord.applied,
		.borrowed = borrowed,
		.adds = picked(ADDS, chord.changes),
		.omits = picked(OMITS, chord.changes),
		.alterations = picked(ALTERATIONS, chord.changes),
		.suspensions = picked(SUSPENSIONS, chord.changes),
	};

	if (auto valid = detail::validate(result); !valid)
		return std::unexpected(valid.error());
	return result;
}

Result<std::vector<Note>> from_c(std::span<const harmonyrl_note> notes) {
	std::vector<Note> result;

	for (const auto& note : notes) {
		const auto onset = from_c(note.onset);
		if (!onset)
			return std::unexpected(onset.error());
		const auto duration = from_c(note.duration);
		if (!duration)
			return std::unexpected(duration.error());

		result.push_back({*onset, *duration, note.pitch});
	}

	return result;
}

Result<SheetPart> from_c(const harmonyrl_part& part) {
	auto notes = from_c(std::span{part.notes, part.note_count});
	if (!notes)
		return std::unexpected(notes.error());

	std::vector<KeySpan> keys;
	for (const auto& span : std::span{part.keys, part.key_count}) {
		const auto key = from_c(span.key);
		if (!key)
			return std::unexpected(key.error());
		keys.push_back({span.start, *key});
	}

	const auto tempo = part.tempo == 0 ? std::nullopt : std::optional{part.tempo};
	auto melody =
		build_melody(std::move(*notes), {part.beats_per_bar, part.beat_unit}, std::move(keys), part.length, tempo);
	if (!melody)
		return std::unexpected(melody.error());

	if (part.section < 0 || part.section > HARMONYRL_OUTRO)
		return invalid(std::format("section must be 0-{}, got {}", +HARMONYRL_OUTRO, part.section));
	if (part.section != 0)
		melody->section = static_cast<Section>(part.section - HARMONYRL_INTRO);

	SheetPart result{.melody = std::move(*melody), .chords = std::nullopt};
	if (part.chord_count == 0)
		return result;

	auto& chords = result.chords.emplace();
	for (const auto& event : std::span{part.chords, part.chord_count}) {
		if (event.chord.root == 0) {
			chords.push_back({std::nullopt, event.duration});
			continue;
		}

		auto chord = from_c(event.chord);
		if (!chord)
			return std::unexpected(chord.error());
		chords.push_back({std::move(*chord), event.duration});
	}

	return result;
}

harmonyrl_fraction to_c(Fraction value) {
	return {value.numerator(), value.denominator()};
}

harmonyrl_key to_c(const Key& key) {
	return {key.tonic, static_cast<std::int32_t>(key.mode) + HARMONYRL_MAJOR};
}

harmonyrl_chord_event to_c(const ChordEvent& event) {
	if (!event.chord)
		return {.chord = {}, .duration = event.duration};

	const auto& chord = *event.chord;
	return {
		.chord =
			{
				.root = chord.root,
				.type = chord.type,
				.inversion = chord.inversion,
				.applied = chord.applied,
				.borrowed = chord.borrowed ? static_cast<std::int32_t>(*chord.borrowed) + HARMONYRL_MAJOR : 0,
				.changes = flags_of(ADDS, chord.adds) | flags_of(OMITS, chord.omits)
					| flags_of(ALTERATIONS, chord.alterations) | flags_of(SUSPENSIONS, chord.suspensions),
			},
		.duration = event.duration,
	};
}

std::vector<harmonyrl_voiced_note> to_c(const std::vector<VoicedNote>& notes) {
	std::vector<harmonyrl_voiced_note> result;
	for (const auto& note : notes)
		result.push_back({to_c(note.onset), to_c(note.duration), note.pitch, note.program, note.velocity});
	return result;
}

/// Arrays that the C structs of 1 part point to.
struct PartArrays {
	std::vector<harmonyrl_note> notes;
	std::vector<harmonyrl_key_span> keys;
	std::vector<harmonyrl_chord_event> chords;
	std::vector<harmonyrl_voiced_note> voiced_melody;
	std::vector<harmonyrl_voiced_note> voiced_chords;
};

PartArrays arrays_of(const SheetPart& part) {
	PartArrays arrays;

	for (const auto& note : part.melody.notes)
		arrays.notes.push_back({to_c(note.onset), to_c(note.duration), note.pitch});
	for (const auto& span : part.melody.keys)
		arrays.keys.push_back({span.start, to_c(span.key)});
	arrays.voiced_melody = to_c(melody_notes(part.melody));

	if (part.chords) {
		for (const auto& event : *part.chords)
			arrays.chords.push_back(to_c(event));
		arrays.voiced_chords = to_c(chord_notes(part.melody, *part.chords).value());
	}

	return arrays;
}

} // namespace

struct harmonyrl_model {
	HarmonyRL harmonyrl;
};

struct harmonyrl_sheet {
	explicit harmonyrl_sheet(SheetImport sheet) : source(std::move(sheet)) {
		for (const auto& part : source.sheet.parts)
			arrays.push_back(arrays_of(part));
		for (const auto& warning : source.warnings)
			warnings.push_back(warning.c_str());
	}

	harmonyrl_sheet(const harmonyrl_sheet&) = delete;
	harmonyrl_sheet& operator=(const harmonyrl_sheet&) = delete;

	SheetImport source;
	std::vector<PartArrays> arrays;
	std::vector<const char*> warnings;
};

namespace {

Result<void> check_index(const harmonyrl_sheet& sheet, std::size_t index) {
	if (index >= sheet.arrays.size())
		return invalid(std::format("index must be below the {} parts, got {}", sheet.arrays.size(), index));
	return {};
}

} // namespace

const char* harmonyrl_last_error() {
	return last_error.c_str();
}

harmonyrl_status harmonyrl_model_open(const char* path, harmonyrl_model** model) {
	*model = nullptr;

	return guard([&]() -> Result<void> {
		auto opened = HarmonyRL::from_pretrained(path_of(path));
		if (!opened)
			return std::unexpected(opened.error());

		*model = new harmonyrl_model{std::move(*opened)};
		return {};
	});
}

void harmonyrl_model_free(harmonyrl_model* model) {
	delete model;
}

harmonyrl_options harmonyrl_default_options(const harmonyrl_model* model) {
	const SheetOptions defaults;
	const auto& config = model->harmonyrl.generation_config;

	return {
		.first_bar = 0,
		.stop_bar = -1,
		.candidates = defaults.candidates,
		.overlap = defaults.overlap,
		.seed = -1,
		.temperature = config.temperature,
		.pool = config.pool,
		.max_duplicates = config.max_duplicates,
	};
}

harmonyrl_status harmonyrl_harmonize(
	const harmonyrl_model* model, const harmonyrl_sheet* sheet, const harmonyrl_options* options,
	harmonyrl_sheet** results, size_t* result_count
) {
	*result_count = 0;

	return guard([&]() -> Result<void> {
		const auto& source = sheet->source.sheet;
		SheetOptions settings{
			.candidates = options->candidates,
			.overlap = options->overlap,
			.temperature = options->temperature,
			.pool = options->pool,
			.max_duplicates = options->max_duplicates,
		};

		// All bars are left out rather than named, since only a whole sheet may have no chords yet.
		if (options->first_bar != 0 || options->stop_bar != -1) {
			auto stop = options->stop_bar;
			if (stop == -1)
				stop = std::ranges::fold_left(source.parts, 0, [](int bars, const SheetPart& part) {
					return bars + detail::bar_count(part.melody);
				});
			settings.bars = {options->first_bar, stop};
		}
		if (options->seed >= 0)
			settings.seed = options->seed;

		auto sheets = model->harmonyrl.harmonize_sheet(source, settings);
		if (!sheets)
			return std::unexpected(sheets.error());

		std::vector<std::unique_ptr<harmonyrl_sheet>> made;
		for (auto& result : *sheets)
			made.push_back(std::make_unique<harmonyrl_sheet>(SheetImport{.sheet = std::move(result)}));

		for (auto& result : made)
			results[(*result_count)++] = result.release();
		return {};
	});
}

harmonyrl_read_options harmonyrl_default_read_options() {
	return {.part = -1, .key = {}};
}

harmonyrl_status
harmonyrl_sheet_read(const char* path, const harmonyrl_read_options* options, harmonyrl_sheet** sheet) {
	*sheet = nullptr;

	return guard([&]() -> Result<void> {
		ReadOptions settings;
		if (options && options->part != -1)
			settings.part = options->part;
		if (options && options->key.mode != 0) {
			const auto key = from_c(options->key);
			if (!key)
				return std::unexpected(key.error());
			settings.key = *key;
		}

		auto read = read_lead_sheet(path_of(path), settings);
		if (!read)
			return std::unexpected(read.error());

		*sheet = new harmonyrl_sheet{std::move(*read)};
		return {};
	});
}

harmonyrl_status
harmonyrl_sheet_new(const harmonyrl_part* parts, size_t part_count, const char* title, harmonyrl_sheet** sheet) {
	*sheet = nullptr;

	return guard([&]() -> Result<void> {
		LeadSheet source;
		if (title)
			source.title = title;

		for (const auto& part : std::span{parts, part_count}) {
			auto converted = from_c(part);
			if (!converted)
				return std::unexpected(converted.error());
			source.parts.push_back(std::move(*converted));
		}

		if (auto valid = detail::validate(source); !valid)
			return valid;

		*sheet = new harmonyrl_sheet{{.sheet = std::move(source)}};
		return {};
	});
}

harmonyrl_status harmonyrl_sheet_write(const harmonyrl_sheet* sheet, const char* path) {
	return guard([&] { return write_lead_sheet(sheet->source.sheet, path_of(path)); });
}

void harmonyrl_sheet_free(harmonyrl_sheet* sheet) {
	delete sheet;
}

const char* harmonyrl_sheet_title(const harmonyrl_sheet* sheet) {
	const auto& title = sheet->source.sheet.title;
	return title ? title->c_str() : nullptr;
}

size_t harmonyrl_sheet_part_count(const harmonyrl_sheet* sheet) {
	return sheet->arrays.size();
}

harmonyrl_status harmonyrl_sheet_part(const harmonyrl_sheet* sheet, size_t index, harmonyrl_part* part) {
	return guard([&]() -> Result<void> {
		if (auto valid = check_index(*sheet, index); !valid)
			return valid;

		const auto& arrays = sheet->arrays[index];
		const auto& melody = sheet->source.sheet.parts[index].melody;

		*part = {
			.notes = arrays.notes.data(),
			.note_count = arrays.notes.size(),
			.keys = arrays.keys.data(),
			.key_count = arrays.keys.size(),
			.chords = arrays.chords.data(),
			.chord_count = arrays.chords.size(),
			.beats_per_bar = melody.meter.beats_per_bar,
			.beat_unit = melody.meter.beat_unit,
			.section = melody.section ? static_cast<std::int32_t>(*melody.section) + HARMONYRL_INTRO : 0,
			.tempo = melody.tempo.value_or(0),
			.length = melody.length,
		};
		return {};
	});
}

harmonyrl_status harmonyrl_sheet_voicing(const harmonyrl_sheet* sheet, size_t index, harmonyrl_voicing* voicing) {
	return guard([&]() -> Result<void> {
		if (auto valid = check_index(*sheet, index); !valid)
			return valid;

		const auto& arrays = sheet->arrays[index];
		*voicing = {
			.melody = arrays.voiced_melody.data(),
			.melody_count = arrays.voiced_melody.size(),
			.chords = arrays.voiced_chords.data(),
			.chord_count = arrays.voiced_chords.size(),
		};
		return {};
	});
}

harmonyrl_import harmonyrl_sheet_import(const harmonyrl_sheet* sheet) {
	const auto& source = sheet->source;

	return {
		.declared_key = source.declared_key ? to_c(*source.declared_key) : harmonyrl_key{},
		.approximated = source.approximated.data(),
		.approximated_count = source.approximated.size(),
		.warnings = sheet->warnings.data(),
		.warning_count = sheet->warnings.size(),
	};
}

harmonyrl_status harmonyrl_chord_name(const harmonyrl_chord* chord, harmonyrl_key key, char* name) {
	return guard([&]() -> Result<void> {
		const auto local_key = from_c(key);
		if (!local_key)
			return std::unexpected(local_key.error());
		const auto raw = from_c(*chord);
		if (!raw)
			return std::unexpected(raw.error());

		std::ranges::copy(chord_name(*raw, *local_key) + '\0', name);
		return {};
	});
}

harmonyrl_status
harmonyrl_chord_pitch_classes(const harmonyrl_chord* chord, harmonyrl_key key, int32_t* bass, uint32_t* pitch_classes) {
	return guard([&]() -> Result<void> {
		const auto local_key = from_c(key);
		if (!local_key)
			return std::unexpected(local_key.error());
		const auto raw = from_c(*chord);
		if (!raw)
			return std::unexpected(raw.error());

		const auto tones = chord_pitch_classes(*raw, *local_key);
		*bass = tones.bass;
		*pitch_classes = static_cast<std::uint32_t>(tones.pitch_classes.to_ulong());
		return {};
	});
}

harmonyrl_status
harmonyrl_estimate_key(const harmonyrl_note* notes, size_t note_count, int32_t signature_tonic, harmonyrl_key* key) {
	return guard([&]() -> Result<void> {
		if (signature_tonic < -1 || signature_tonic > 11)
			return invalid(
				std::format("signature_tonic must be -1 or a pitch class in 0..11, got {}", signature_tonic)
			);
		const auto converted = from_c(std::span{notes, note_count});
		if (!converted)
			return std::unexpected(converted.error());

		const auto tonic = signature_tonic == -1 ? std::nullopt : std::optional{signature_tonic};
		*key = to_c(estimate_key(*converted, tonic));
		return {};
	});
}
