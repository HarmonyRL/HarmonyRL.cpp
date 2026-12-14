#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(harmonyrl_c_EXPORTS)
#define HARMONYRL_API __declspec(dllexport)
#elif defined(_WIN32)
#define HARMONYRL_API __declspec(dllimport)
#else
#define HARMONYRL_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/// Most candidates 1 call returns.
#define HARMONYRL_MAX_CANDIDATES 16

/// Bytes that hold any chord name with its end.
#define HARMONYRL_CHORD_NAME_SIZE 64

/// What a call came to. Pointers must not be NULL unless their function says so.
typedef enum harmonyrl_status {
	HARMONYRL_OK,
	/// An argument breaks a documented requirement.
	HARMONYRL_INVALID_ARGUMENT,
	/// A model directory lacks a file or holds one this library cannot read.
	HARMONYRL_MODEL_FILE,
	/// ONNX Runtime failed while running a model.
	HARMONYRL_INFERENCE,
	/// A file cannot be read or written, or holds what this library cannot read.
	HARMONYRL_FILE,
	/// Anything else, such as running out of memory.
	HARMONYRL_INTERNAL,
} harmonyrl_status;

/// Scale of a key or of a borrowed chord.
enum {
	HARMONYRL_MAJOR = 1,
	HARMONYRL_MINOR,
	HARMONYRL_DORIAN,
	HARMONYRL_PHRYGIAN,
	HARMONYRL_LYDIAN,
	HARMONYRL_MIXOLYDIAN,
	HARMONYRL_LOCRIAN,
	HARMONYRL_HARMONIC_MINOR,
	HARMONYRL_PHRYGIAN_DOMINANT,
};

/// Song section of a part.
enum {
	HARMONYRL_INTRO = 1,
	HARMONYRL_VERSE,
	HARMONYRL_PRE_CHORUS,
	HARMONYRL_CHORUS,
	HARMONYRL_BRIDGE,
	HARMONYRL_INSTRUMENTAL,
	HARMONYRL_OUTRO,
};

/// Changes to the tones of a chord, combined with `|`.
enum {
	HARMONYRL_ADD4 = 1 << 0,
	HARMONYRL_ADD6 = 1 << 1,
	HARMONYRL_ADD9 = 1 << 2,
	HARMONYRL_OMIT3 = 1 << 3,
	HARMONYRL_OMIT5 = 1 << 4,
	HARMONYRL_SUS2 = 1 << 5,
	HARMONYRL_SUS4 = 1 << 6,
	HARMONYRL_FLAT5 = 1 << 7,
	HARMONYRL_SHARP5 = 1 << 8,
	HARMONYRL_FLAT9 = 1 << 9,
	HARMONYRL_SHARP9 = 1 << 10,
	HARMONYRL_SHARP11 = 1 << 11,
	HARMONYRL_FLAT13 = 1 << 12,
};

/// An exact time in 8th notes. The denominator must be positive.
typedef struct harmonyrl_fraction {
	int64_t numerator;
	int64_t denominator;
} harmonyrl_fraction;

/// A melody note with a MIDI pitch.
typedef struct harmonyrl_note {
	harmonyrl_fraction onset;
	harmonyrl_fraction duration;
	int32_t pitch;
} harmonyrl_note;

/// A tonic pitch class (0 = C) and a mode.
typedef struct harmonyrl_key {
	int32_t tonic;
	/// `HARMONYRL_MAJOR` to `HARMONYRL_PHRYGIAN_DOMINANT`.
	int32_t mode;
} harmonyrl_key;

/// A key that holds from `start` 8th notes until the next span begins.
typedef struct harmonyrl_key_span {
	int32_t start;
	harmonyrl_key key;
} harmonyrl_key_span;

/// A chord relative to the local key, or no chord when `root` is 0.
typedef struct harmonyrl_chord {
	/// Scale degree 1-7, or the degree an applied chord targets.
	int32_t root;
	/// 5, 7, 9, 11, or 13.
	int32_t type;
	int32_t inversion;
	/// Function degree of an applied chord (5 for V/, 7 for viio/), or 0.
	int32_t applied;
	/// Mode the chord is borrowed from, or 0.
	int32_t borrowed;
	/// `HARMONYRL_ADD4` to `HARMONYRL_FLAT13`, combined.
	uint32_t changes;
} harmonyrl_chord;

/// A chord held for `duration` 8th notes, 128 at most.
typedef struct harmonyrl_chord_event {
	harmonyrl_chord chord;
	int32_t duration;
} harmonyrl_chord_event;

/// A stretch of a sheet with 1 meter and section, lasting whole bars.
typedef struct harmonyrl_part {
	const harmonyrl_note* notes;
	size_t note_count;
	/// The 1st starts at 0, the rest in increasing order.
	const harmonyrl_key_span* keys;
	size_t key_count;
	/// Chords covering the part exactly, or none chosen yet when `chord_count` is 0.
	const harmonyrl_chord_event* chords;
	size_t chord_count;
	int32_t beats_per_bar;
	/// 4 or 8.
	int32_t beat_unit;
	/// `HARMONYRL_INTRO` to `HARMONYRL_OUTRO`, or 0 if not known.
	int32_t section;
	/// Beats per minute, or 0 if not known.
	int32_t tempo;
	/// Length in 8th notes.
	int32_t length;
} harmonyrl_part;

/// A note to play, with a General MIDI program and a MIDI velocity.
typedef struct harmonyrl_voiced_note {
	harmonyrl_fraction onset;
	harmonyrl_fraction duration;
	int32_t pitch;
	int32_t program;
	int32_t velocity;
} harmonyrl_voiced_note;

/// A part as notes to play.
typedef struct harmonyrl_voicing {
	const harmonyrl_voiced_note* melody;
	size_t melody_count;
	const harmonyrl_voiced_note* chords;
	size_t chord_count;
} harmonyrl_voicing;

/// What a sheet read from a file does not hold as the file has it.
typedef struct harmonyrl_import {
	/// Major key that the 1st key signature names, or a mode of 0 without one.
	harmonyrl_key declared_key;
	/// Bars, counted from 0, whose chord symbol the vocabulary only approximates.
	const int32_t* approximated;
	size_t approximated_count;
	/// What the file holds that the sheet leaves out, such as repeats.
	const char* const* warnings;
	size_t warning_count;
} harmonyrl_import;

/// Options of `harmonyrl_sheet_read`.
typedef struct harmonyrl_read_options {
	/// Part of the file to read the melody from, counted from 0, or -1 for the most melody-like one.
	int32_t part;
	/// Key of every part, or a mode of 0 for one estimated from the melody.
	harmonyrl_key key;
} harmonyrl_read_options;

/// Options of `harmonyrl_harmonize`.
typedef struct harmonyrl_options {
	/// 1st bar to fill, counted across the parts from 0.
	int32_t first_bar;
	/// Bar to stop before, or -1 to fill to the end.
	int32_t stop_bar;
	/// Different results to look for, `HARMONYRL_MAX_CANDIDATES` at most.
	int32_t candidates;
	/// Bars before and after each window of a long part that it reads as context, 0-8.
	int32_t overlap;
	/// Repeats the same results on the same machine, or -1 for new ones on each call.
	int64_t seed;
	/// Above 0, where less keeps closer to the likeliest chords.
	float temperature;
	/// Drafts per candidate when filling bars, of which 1 is kept by how well it leads into the chords after.
	int32_t pool;
	/// Repeats of earlier results allowed before a call returns fewer candidates than asked.
	int32_t max_duplicates;
} harmonyrl_options;

/// A model that writes chords.
typedef struct harmonyrl_model harmonyrl_model;

/// A lead sheet, which never changes once made.
typedef struct harmonyrl_sheet harmonyrl_sheet;

/// Why the last call that failed on this thread did, in UTF-8, until the next one fails.
HARMONYRL_API const char* harmonyrl_last_error(void);

/// Opens a model directory, its UTF-8 `path` holding ONNX graphs and config.json.
HARMONYRL_API harmonyrl_status harmonyrl_model_open(const char* path, harmonyrl_model** model);

/// Frees `model`, which may be NULL.
HARMONYRL_API void harmonyrl_model_free(harmonyrl_model* model);

/// Options for 1 candidate of a whole sheet with the settings `model` comes with.
HARMONYRL_API harmonyrl_options harmonyrl_default_options(const harmonyrl_model* model);

/// Harmonizes `sheet` into new sheets, `result_count` of them. `results` has room for `candidates`.
HARMONYRL_API harmonyrl_status harmonyrl_harmonize(
	const harmonyrl_model* model, const harmonyrl_sheet* sheet, const harmonyrl_options* options,
	harmonyrl_sheet** results, size_t* result_count
);

/// Options to read the most melody-like part in the key that fits it.
HARMONYRL_API harmonyrl_read_options harmonyrl_default_read_options(void);

/// Reads a `.musicxml`, `.xml`, `.mid` or `.midi` file at a UTF-8 `path`. `options` may be NULL for the defaults.
HARMONYRL_API harmonyrl_status
harmonyrl_sheet_read(const char* path, const harmonyrl_read_options* options, harmonyrl_sheet** sheet);

/// Copies `parts` into a sheet, overlaps resolved in favor of the higher note. `title` is UTF-8 or NULL.
HARMONYRL_API harmonyrl_status
harmonyrl_sheet_new(const harmonyrl_part* parts, size_t part_count, const char* title, harmonyrl_sheet** sheet);

/// Writes a `.musicxml`, `.xml`, `.mid` or `.midi` file at a UTF-8 `path`.
HARMONYRL_API harmonyrl_status harmonyrl_sheet_write(const harmonyrl_sheet* sheet, const char* path);

/// Frees `sheet`, which may be NULL, and all that was read from it.
HARMONYRL_API void harmonyrl_sheet_free(harmonyrl_sheet* sheet);

/// Title in UTF-8, or NULL without one. It lasts as long as `sheet`.
HARMONYRL_API const char* harmonyrl_sheet_title(const harmonyrl_sheet* sheet);

HARMONYRL_API size_t harmonyrl_sheet_part_count(const harmonyrl_sheet* sheet);

/// Part `index` of `sheet`, counted from 0. Its arrays last as long as `sheet`.
HARMONYRL_API harmonyrl_status harmonyrl_sheet_part(const harmonyrl_sheet* sheet, size_t index, harmonyrl_part* part);

/// Part `index` of `sheet` as notes to play. Its arrays last as long as `sheet`.
HARMONYRL_API harmonyrl_status
harmonyrl_sheet_voicing(const harmonyrl_sheet* sheet, size_t index, harmonyrl_voicing* voicing);

/// What reading `sheet` left out, nothing if it was not read from a file. Its arrays last as long as `sheet`.
HARMONYRL_API harmonyrl_import harmonyrl_sheet_import(const harmonyrl_sheet* sheet);

/// Writes the lead-sheet name of `chord` in `key` to `name`, which has room for `HARMONYRL_CHORD_NAME_SIZE` bytes.
HARMONYRL_API harmonyrl_status harmonyrl_chord_name(const harmonyrl_chord* chord, harmonyrl_key key, char* name);

/// Bass pitch class of `chord` in `key`, and its pitch classes as bits, the lowest for C.
HARMONYRL_API harmonyrl_status
harmonyrl_chord_pitch_classes(const harmonyrl_chord* chord, harmonyrl_key key, int32_t* bass, uint32_t* pitch_classes);

/// The major or minor key that best fits `notes`, of the 2 that share the signature of major `signature_tonic`, or of
/// all when it is -1.
HARMONYRL_API harmonyrl_status
harmonyrl_estimate_key(const harmonyrl_note* notes, size_t note_count, int32_t signature_tonic, harmonyrl_key* key);

#ifdef __cplusplus
}
#endif
