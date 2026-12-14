# HarmonyRL.cpp

English | [한국어](README.ko.md)

Chord progressions for a melody, in C++ and without Python. HarmonyRL reads a lead sheet from MusicXML or MIDI, writes
chords for the melody, and can redraw only the bars you choose while keeping the rest.

This repository runs the models of the Python library [HarmonyRL](https://github.com/HarmonyRL/HarmonyRL) on the CPU
with [ONNX Runtime](https://onnxruntime.ai). It provides:

- a **desktop app** for Windows, macOS and Linux
- a **C++ library**, `harmonyrl`
- a **C API**, `harmonyrl_c`, a shared library that other languages can call

## Models

| Model | Style |
|---|---|
| [`CloudHolic/harmonyrl-chromatic`](https://huggingface.co/CloudHolic/harmonyrl-chromatic) | rich reharmonization, many chords from outside the key |
| [`CloudHolic/harmonyrl-smooth`](https://huggingface.co/CloudHolic/harmonyrl-smooth) | consonant, resolving progressions |
| [`CloudHolic/harmonyrl-base`](https://huggingface.co/CloudHolic/harmonyrl-base) | close to the training data |

The app can download the models for you. To use one with the library, download the `onnx` folder of its repository, for
example with the [Hugging Face CLI](https://huggingface.co/docs/huggingface_hub/guides/cli):

```sh
hf download CloudHolic/harmonyrl-chromatic --include "onnx/*" --local-dir harmonyrl-chromatic
```

The model folder to pass to the library is then `harmonyrl-chromatic/onnx`.

## App

Download the `HarmonyRL` archive for your system from the
[releases page](https://github.com/HarmonyRL/HarmonyRL.cpp/releases) and unpack it. The app needs the other files in its
folder, so do not move the executable on its own.

1. On the first start, the app asks for a model. Download one with a Hugging Face access token, or choose a model folder
   you already have.
2. Open a MusicXML or MIDI file, or drop it on the window.
3. Press **Generate whole sheet** to write chords for the whole piece. To redraw only some bars, click or drag over them
   and press **Regenerate**.
4. Click the candidates to compare them, then press **Keep** to use the one you like.
5. **Save** writes MusicXML and **Export MIDI** writes MIDI. The saved file has only the melody and chords, without the
   lyrics or other instruments of the original.

### Running the app

The app is not signed, so Windows and macOS block it the first time.

- **Windows**: in the SmartScreen window, choose **More info**, then **Run anyway**.
- **macOS** (14 or later, Apple silicon): in Terminal, remove the quarantine attribute that macOS puts on downloaded
  files, then start the app.

  ```sh
  cd HarmonyRL-v0.1.0-macos-arm64
  xattr -dr com.apple.quarantine .
  ./HarmonyRL
  ```

- **Linux** (Ubuntu 24.04, or a distribution at least as recent): the app needs a Vulkan driver. On Ubuntu, install
  `libvulkan1` and either `mesa-vulkan-drivers` or the driver from your GPU vendor. File dialogs need
  `xdg-desktop-portal`; without it, you type file paths into the app instead.

## C++ library

Add the library to your CMake project:

```cmake
include(FetchContent)
FetchContent_Declare(harmonyrl
	GIT_REPOSITORY https://github.com/HarmonyRL/HarmonyRL.cpp
	GIT_TAG v0.1.0
)
FetchContent_MakeAvailable(harmonyrl)

target_link_libraries(my_app PRIVATE harmonyrl::harmonyrl)
```

On Windows, `onnxruntime.dll` must be in the same folder as your executable. This copies it there on each build:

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

Every function that can fail returns a `std::expected`, which holds an `Error` on failure. Lead sheets that already have
chord symbols work the same way: read the file, then pass `bars` to rewrite only the chords of those bars.

`HarmonyRL::harmonize` works without files and takes a single `Melody` of up to 32 bars. `harmonize_sheet` handles longer
pieces by splitting them into overlapping 32-bar windows. Both return only when generation is finished, so a program with
a GUI should call them from a separate thread.

### Generation settings

Each model comes with default settings in its `generation_config.json`. Options passed to a call apply to that call only.
To change the defaults for all later calls, edit `model.generation_config`.

| Setting | Meaning |
|---|---|
| `temperature` | Sampling temperature. Lower values give safer chords, higher values more varied ones |
| `pool` | Number of drafts drawn per candidate when only some bars are redrawn. Drafts that lead well into the chords after them are more likely to be chosen |
| `max_duplicates` | Number of repeated results after which the search for different candidates stops |

Candidates are always different from each other, so you may get fewer than the number you ask for in `candidates` (at
most 16). With the same `seed`, a call gives the same results on the same machine, but not the same results as the
Python library.

## C API

The `harmonyrl_c` archives on the [releases page](https://github.com/HarmonyRL/HarmonyRL.cpp/releases) contain the header,
the shared library and ONNX Runtime. Keep the 2 libraries in the same folder.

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

Every function is documented in [`harmonyrl.h`](include/harmonyrl/harmonyrl.h). Instead of reading a file, you can also
build a sheet from an array of notes with `harmonyrl_sheet_new`.

## File formats

| Format | Read | Write |
|---|---|---|
| MusicXML (`.musicxml`, `.xml`) | melody and chord symbols | melody and chord symbols |
| MIDI (`.mid`, `.midi`) | melody | melody and chords |

- A piece is split into sections (`SheetPart`) wherever the time signature changes and, in MusicXML, at rehearsal marks.
  The bar numbers in `bars` start at 0 and count through the whole piece, across sections.
- The melody is taken from the part (MusicXML) or track (MIDI) that looks most like one. Set `ReadOptions::part` to
  choose it yourself.
- The whole piece gets a single key, estimated from the key signature and the notes. If the key signature does not match
  the music, set `ReadOptions::key`.
- Chord symbols that the model cannot represent are replaced with the closest chord, and their bars are listed in
  `SheetImport::approximated`. Repeats are not expanded; `SheetImport::warnings` tells you when a file has them.
- To refine chords over several sessions, save as MusicXML and open that file again. Chords saved as MIDI cannot be read
  back.

## Building

You need Git, CMake 3.28 or later, and a C++23 compiler. CMake downloads the other dependencies.

| System | Requirements |
|---|---|
| Windows | Visual Studio 2026 (MSVC 14.52), CMake 4.2 |
| macOS, Apple silicon | Xcode 26.4 or its Command Line Tools |
| Linux | GCC 14 |

These are the oldest versions we have built with. Older compilers support only parts of C++23 and may fail.

To build the app on Linux, you also need pkg-config and the development packages of:

- libX11, libXrandr, libxcb-present, Fontconfig and D-Bus
- for native Wayland windows: Wayland, libxkbcommon and wayland-protocols 1.32 or later

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DHARMONYRL_BUILD_STANDALONE=ON -DHARMONYRL_BUILD_C_API=ON
cmake --build build --config Release --parallel
```

| Option | Builds | Default |
|---|---|---|
| `HARMONYRL_BUILD_STANDALONE` | the app | `OFF` |
| `HARMONYRL_BUILD_C_API` | the C API | `OFF` |

To collect the app and everything it needs in one folder, install the `standalone` component, or `c_api` for the C API:

```sh
cmake --install build --component standalone --prefix <folder>
```

### Exporting models

The ONNX files were made with [`tools/export`](tools/export), a Python project that runs with
[uv](https://docs.astral.sh/uv/). You can also use it to export a model you trained yourself with the same architecture.

```sh
cd tools/export
uv run export.py CloudHolic/harmonyrl-smooth <output folder>
```

## Limitations

- `harmonize` handles up to 32 bars at a time. When `harmonize_sheet` splits a longer piece, each window sees the others
  only where they overlap, so structure across the whole song, such as repeated verses, is not taken into account.
- When only some bars are redrawn, the new chords may not connect smoothly with the ones around them. Try again, or ask
  for more candidates.
- The model has to read the whole melody before it can write chords, so it cannot accompany a live performance.

## License

The source code is MIT licensed. The app also includes components under other licenses, such as
[Verovio](https://www.verovio.org), a separate shared library under the LGPL. The full list is in
[`THIRD_PARTY_NOTICES.txt`](apps/standalone/THIRD_PARTY_NOTICES.txt).

The model weights are not part of this repository. They are licensed CC BY-NC-SA 3.0, following their training data:
[Hooktheory](https://www.hooktheory.com) melodies and chords as released with
[Sheet Sage](https://github.com/chrisdonahue/sheetsage) (Donahue, Thickstun, Liang,
"[Melody Transcription via Generative Pre-Training](https://arxiv.org/abs/2212.01884)", ISMIR 2022).
