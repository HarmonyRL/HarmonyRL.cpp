# HarmonyRL.cpp

English | [한국어](README.ko.md)

Chord progressions for a melody, in C++ and without Python. HarmonyRL reads a lead sheet from MusicXML or MIDI,
writes chords under the melody, and can redraw only the bars you choose while keeping the rest.

This repository runs the models of the Python library [HarmonyRL](https://github.com/HarmonyRL/HarmonyRL) on the CPU
with [ONNX Runtime](https://onnxruntime.ai). It holds:

- a **desktop app** for Windows, macOS and Linux
- a **C++ library**, `harmonyrl`
- a **C API** over it as a shared library, `harmonyrl_c`, for other languages

## Models

| Model | Style |
|---|---|
| [`CloudHolic/harmonyrl-chromatic`](https://huggingface.co/CloudHolic/harmonyrl-chromatic) | rich reharmonization, many chords from outside the key |
| [`CloudHolic/harmonyrl-smooth`](https://huggingface.co/CloudHolic/harmonyrl-smooth) | consonant, resolving progressions |
| [`CloudHolic/harmonyrl-base`](https://huggingface.co/CloudHolic/harmonyrl-base) | close to the training data |

The app downloads them itself. For the library, download the `onnx` folder of a model, here with the
[Hugging Face CLI](https://huggingface.co/docs/huggingface_hub/guides/cli):

```sh
hf download CloudHolic/harmonyrl-chromatic --include "onnx/*" --local-dir harmonyrl-chromatic
```

The model folder to open is then `harmonyrl-chromatic/onnx`.

## App

Download the `HarmonyRL` archive for your system from the
[releases](https://github.com/HarmonyRL/HarmonyRL.cpp/releases) and unpack it. Keep the files of the folder together.

1. On the first start, download a model with a Hugging Face access token, or open a model folder you have.
2. Open a MusicXML or MIDI file, or drop it on the window.
3. Press **Generate whole sheet**. To redraw only some bars, click or drag over them and press **Regenerate**.
4. Click the candidates to compare them, and **Keep** one.
5. **Save** writes MusicXML, and **Export MIDI** writes MIDI. Both hold the melody and chords only, without lyrics or
   other parts of the file you opened.

### Starting it

The app is not signed, so Windows and macOS stop it at first.

- **Windows**: in the SmartScreen window, choose **More info**, then **Run anyway**.
- **macOS** (14 or later, Apple silicon): remove the download mark in Terminal, then start the app.

  ```sh
  cd HarmonyRL-v0.1.0-macos-arm64
  xattr -dr com.apple.quarantine .
  ./HarmonyRL
  ```

- **Linux** (Ubuntu 24.04 or a system as new): the app needs a Vulkan driver, `libvulkan1` and `mesa-vulkan-drivers` on
  Ubuntu or the driver of your GPU. Its file dialogs come from `xdg-desktop-portal`; without it, the app asks for paths
  as text.

## C++ library

Add it to a CMake project:

```cmake
include(FetchContent)
FetchContent_Declare(harmonyrl
	GIT_REPOSITORY https://github.com/HarmonyRL/HarmonyRL.cpp
	GIT_TAG v0.1.0
)
FetchContent_MakeAvailable(harmonyrl)

target_link_libraries(my_app PRIVATE harmonyrl::harmonyrl)
```

On Windows, `onnxruntime.dll` must be next to your program:

```cmake
if(WIN32)
	add_custom_command(TARGET my_app POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different -t $<TARGET_FILE_DIR:my_app> $<TARGET_RUNTIME_DLLS:my_app>
		COMMAND_EXPAND_LISTS
	)
endif()
```

### Usage

```cpp
#include <iostream>

#include <harmonyrl/harmonyrl.hpp>
#include <harmonyrl/ingest.hpp>
#include <harmonyrl/render.hpp>

int main() {
	const auto model = harmonyrl::HarmonyRL::from_pretrained("harmonyrl-chromatic/onnx");
	if (!model) {
		std::cerr << model.error().message << '\n';
		return 1;
	}

	const auto melody = harmonyrl::read_lead_sheet("melody.musicxml");
	if (!melody) {
		std::cerr << melody.error().message << '\n';
		return 1;
	}

	// Up to 3 different harmonizations of the whole lead sheet
	const auto candidates = model->harmonize_sheet(melody->sheet, {.candidates = 3, .seed = 0});
	if (!candidates) {
		std::cerr << candidates.error().message << '\n';
		return 1;
	}

	// Redraw bars 4 and 5 (counted from 0) and keep every other chord
	const auto redrawn = model->harmonize_sheet(candidates->front(), {.bars = {{4, 6}}});
	if (!redrawn) {
		std::cerr << redrawn.error().message << '\n';
		return 1;
	}

	const auto written = harmonyrl::write_lead_sheet(redrawn->front(), "harmonized.musicxml");
	if (!written) {
		std::cerr << written.error().message << '\n';
		return 1;
	}
}
```

Every function that can fail returns a `std::expected` with an `Error`. A lead sheet that already has chord symbols
works the same way: read it, then pass `bars` to fill only those bars.

`HarmonyRL::harmonize` takes 1 `Melody` of up to 32 bars and needs no file. `harmonize_sheet` splits longer parts into
overlapping 32-bar windows. Both block until they are done, so call them from a worker thread in a program with a
window.

### Generation settings

Each model ships its defaults in `generation_config.json`. The options of a call override them, and
`model.generation_config` holds them for later calls.

| Setting | Meaning |
|---|---|
| `temperature` | Sampling temperature. Lower is safer, higher is more varied |
| `pool` | When refilling bars between kept chords, drafts drawn per candidate; the chords after the bars weigh which drafts are returned |
| `max_duplicates` | Repeated draws allowed before the search for distinct candidates stops |

The candidates always differ, so a call can return fewer than `candidates` (at most 16). `seed` makes a call
reproducible on the same machine, but does not give the results of the Python library.

## C API

The `harmonyrl_c` archives in the [releases](https://github.com/HarmonyRL/HarmonyRL.cpp/releases) hold the header, the
shared library and ONNX Runtime, which must stay next to each other.

```c
#include <stdio.h>

#include <harmonyrl/harmonyrl.h>

int main(void) {
	harmonyrl_model* model = NULL;
	harmonyrl_sheet* melody = NULL;
	harmonyrl_sheet* result = NULL;
	size_t count = 0;

	harmonyrl_status status = harmonyrl_model_open("harmonyrl-chromatic/onnx", &model);
	if (!status)
		status = harmonyrl_sheet_read("melody.musicxml", NULL, &melody);
	if (!status) {
		harmonyrl_options options = harmonyrl_default_options(model);
		options.seed = 0;
		status = harmonyrl_harmonize(model, melody, &options, &result, &count);
	}
	if (!status)
		status = harmonyrl_sheet_write(result, "harmonized.musicxml");
	if (status)
		fprintf(stderr, "%s\n", harmonyrl_last_error());

	harmonyrl_sheet_free(result);
	harmonyrl_sheet_free(melody);
	harmonyrl_model_free(model);
	return status != HARMONYRL_OK;
}
```

[`harmonyrl.h`](include/harmonyrl/harmonyrl.h) documents every function. Sheets can also be made from arrays of notes
with `harmonyrl_sheet_new`.

## Files

| Format | Read | Write |
|---|---|---|
| MusicXML (`.musicxml`, `.xml`) | melody and chord symbols | melody and chord symbols |
| MIDI (`.mid`, `.midi`) | melody | melody and chords |

- A score splits into parts at time signature changes and, in MusicXML, at rehearsal marks. Bar numbers in `bars` count
  across all parts.
- The most melody-like part (MusicXML) or track (MIDI) is read, unless `ReadOptions::part` picks another.
- The whole piece gets 1 key, from its key signature and notes. Set `ReadOptions::key` when the key signature does not
  match the music.
- Chord symbols the model cannot spell exactly are approximated; their bars are listed in `SheetImport::approximated`.
  Repeats are read as written, not expanded, and reported in `SheetImport::warnings`.
- To refine chords over several sessions, write MusicXML and read it back. MIDI output keeps the chords only as notes.

## Building

CMake 3.28 or later, Git, and a compiler with C++23. CMake downloads the other dependencies.

| System | Compiler | Packages |
|---|---|---|
| Windows | Visual Studio 2026 (MSVC 14.52 or later) | none |
| macOS 14 or later, Apple silicon | Xcode 26 | none |
| Linux | GCC 14 or later | for the app, see below |

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DHARMONYRL_BUILD_STANDALONE=ON -DHARMONYRL_BUILD_C_API=ON
cmake --build build --config Release --parallel
```

| Option | Builds |
|---|---|
| `HARMONYRL_BUILD_STANDALONE` | the app, off by default |
| `HARMONYRL_BUILD_C_API` | `harmonyrl_c`, off by default |

On Ubuntu 24.04, install these packages and set `CC=gcc-14 CXX=g++-14` for the first `cmake` command, as the default
compiler is older:

```sh
sudo apt install gcc-14 g++-14 cmake ninja-build git ca-certificates pkg-config \
  libx11-dev libxrandr-dev libxcb-present-dev libfontconfig-dev libdbus-1-dev \
  libwayland-dev libxkbcommon-dev wayland-protocols
```

`cmake --install build --component standalone --prefix <folder>` gathers the app and all it needs in 1 folder, and
`--component c_api` does the same for the C API.

### Exporting the models

The ONNX files of the models come from [`tools/export`](tools/export), a Python project for
[uv](https://docs.astral.sh/uv/). It also exports a model folder of your own, trained with the same network:

```sh
cd tools/export
uv run export.py CloudHolic/harmonyrl-smooth <output folder>
```

## Limitations

- One call to `harmonize` covers up to 32 bars, and the windows of `harmonize_sheet` do not see each other beyond their
  overlap, so song-level structure such as repeated verses is not modeled.
- A new chord can sound abrupt against the kept chords around it. Redraw, or ask for more candidates.
- The model reads the whole melody before it writes a chord, so it cannot follow a live performance.

## License

The code is MIT licensed. The app also contains work under other licenses, such as the LGPL-licensed
[Verovio](https://www.verovio.org) as a separate shared library;
[`THIRD_PARTY_NOTICES.txt`](apps/standalone/THIRD_PARTY_NOTICES.txt) lists them.

The model weights are not part of this repository. They are CC BY-NC-SA 3.0, following their training data:
[Hooktheory](https://www.hooktheory.com) melodies and chords as released with
[Sheet Sage](https://github.com/chrisdonahue/sheetsage) (Donahue, Thickstun, Liang,
"[Melody Transcription via Generative Pre-Training](https://arxiv.org/abs/2212.01884)", ISMIR 2022).
