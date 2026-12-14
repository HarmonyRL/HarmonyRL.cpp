# HarmonyRL.cpp

[English](README.md) | 한국어

Python 없이 C++로 멜로디에 맞는 코드 진행을 만듭니다. HarmonyRL은 MusicXML이나 MIDI에서 리드시트를 읽어 멜로디 밑에
코드를 쓰고, 나머지는 그대로 두고 고른 마디만 다시 뽑을 수 있습니다.

이 저장소는 Python 라이브러리 [HarmonyRL](https://github.com/HarmonyRL/HarmonyRL)의 모델을
[ONNX Runtime](https://onnxruntime.ai)으로 CPU에서 실행합니다. 들어 있는 것은 다음과 같습니다.

- Windows, macOS, Linux용 **데스크톱 앱**
- **C++ 라이브러리** `harmonyrl`
- 다른 언어에서 쓸 수 있도록 공유 라이브러리로 만든 **C API** `harmonyrl_c`

## 모델

| 모델 | 스타일 |
|---|---|
| [`CloudHolic/harmonyrl-chromatic`](https://huggingface.co/CloudHolic/harmonyrl-chromatic) | 조성 밖 코드가 많은 풍부한 리하모니제이션 |
| [`CloudHolic/harmonyrl-smooth`](https://huggingface.co/CloudHolic/harmonyrl-smooth) | 협화적이고 해결되는 진행 |
| [`CloudHolic/harmonyrl-base`](https://huggingface.co/CloudHolic/harmonyrl-base) | 학습 데이터에 가까움 |

앱은 모델을 직접 내려받습니다. 라이브러리에서 쓰려면 모델의 `onnx` 폴더를 받으세요.
[Hugging Face CLI](https://huggingface.co/docs/huggingface_hub/guides/cli)로는 이렇게 받습니다.

```sh
hf download CloudHolic/harmonyrl-chromatic --include "onnx/*" --local-dir harmonyrl-chromatic
```

그러면 열 모델 폴더는 `harmonyrl-chromatic/onnx`입니다.

## 앱

[릴리스](https://github.com/HarmonyRL/HarmonyRL.cpp/releases)에서 시스템에 맞는 `HarmonyRL` 압축 파일을 받아 푸세요.
폴더 안의 파일은 한곳에 두어야 합니다.

1. 처음 실행하면 Hugging Face 액세스 토큰으로 모델을 내려받거나, 가지고 있는 모델 폴더를 엽니다.
2. MusicXML이나 MIDI 파일을 열거나 창에 끌어다 놓습니다.
3. **Generate whole sheet**를 누릅니다. 일부 마디만 다시 뽑으려면 마디를 클릭하거나 드래그한 뒤 **Regenerate**를
   누릅니다.
4. 후보를 클릭해 비교하고, **Keep**으로 하나를 고릅니다.
5. **Save**는 MusicXML로, **Export MIDI**는 MIDI로 씁니다. 둘 다 멜로디와 코드만 담고, 연 파일에 있던 가사나 다른
   파트는 담지 않습니다.

### 실행하기

앱에 서명이 없어서 Windows와 macOS가 처음에 실행을 막습니다.

- **Windows**: SmartScreen 창에서 **추가 정보**를 누르고 **실행**을 누릅니다.
- **macOS** (14 이상, Apple Silicon): 터미널에서 내려받은 파일 표시를 지우고 앱을 실행합니다.

  ```sh
  cd HarmonyRL-v0.1.0-macos-arm64
  xattr -dr com.apple.quarantine .
  ./HarmonyRL
  ```

- **Linux** (Ubuntu 24.04 또는 그만큼 새로운 시스템): Vulkan 드라이버가 필요합니다. Ubuntu에서는 `libvulkan1`과
  `mesa-vulkan-drivers`, 또는 GPU 제조사의 드라이버입니다. 파일 대화상자는 `xdg-desktop-portal`이 띄우며, 없으면 앱이
  경로를 글자로 입력받습니다.

## C++ 라이브러리

CMake 프로젝트에 이렇게 추가합니다.

```cmake
include(FetchContent)
FetchContent_Declare(harmonyrl
	GIT_REPOSITORY https://github.com/HarmonyRL/HarmonyRL.cpp
	GIT_TAG v0.1.0
)
FetchContent_MakeAvailable(harmonyrl)

target_link_libraries(my_app PRIVATE harmonyrl::harmonyrl)
```

Windows에서는 `onnxruntime.dll`이 프로그램 옆에 있어야 합니다.

```cmake
if(WIN32)
	add_custom_command(TARGET my_app POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different -t $<TARGET_FILE_DIR:my_app> $<TARGET_RUNTIME_DLLS:my_app>
		COMMAND_EXPAND_LISTS
	)
endif()
```

### 사용법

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

실패할 수 있는 함수는 모두 `Error`를 담은 `std::expected`를 돌려줍니다. 이미 코드 심벌이 있는 리드시트도 같은
방식으로 씁니다. 읽은 뒤 `bars`를 주면 그 마디만 채웁니다.

`HarmonyRL::harmonize`는 32마디 이하의 `Melody` 하나를 받으며 파일이 필요 없습니다. `harmonize_sheet`는 더 긴 구간을
겹치는 32마디 창으로 나눕니다. 둘 다 끝날 때까지 돌아오지 않으므로, 창이 있는 프로그램에서는 worker thread에서 부르세요.

### 생성 설정

각 모델은 기본값을 `generation_config.json`에 담아 배포합니다. 호출에 준 옵션은 그 호출에서만 기본값을 덮어쓰고,
`model.generation_config`는 이후 호출에 쓸 값을 유지합니다.

| 설정 | 의미 |
|---|---|
| `temperature` | 샘플링 온도. 낮을수록 안전하고, 높을수록 다양합니다 |
| `pool` | 유지하는 코드 사이의 마디를 다시 채울 때 후보 하나당 뽑는 초안 수. 그 마디 뒤의 코드가 어떤 초안을 돌려줄지 가늠합니다 |
| `max_duplicates` | 서로 다른 후보를 찾는 탐색이 멈추기 전까지 허용하는 중복 뽑기 수 |

후보는 항상 서로 다르므로, 호출은 `candidates`(최대 16)보다 적게 돌려줄 수 있습니다. `seed`를 주면 같은 컴퓨터에서 호출
결과가 재현되지만, Python 라이브러리와 같은 결과가 나오지는 않습니다.

## C API

[릴리스](https://github.com/HarmonyRL/HarmonyRL.cpp/releases)의 `harmonyrl_c` 압축 파일에는 헤더, 공유 라이브러리, ONNX
Runtime이 들어 있습니다. 두 라이브러리는 같은 폴더에 두어야 합니다.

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

모든 함수의 설명은 [`harmonyrl.h`](include/harmonyrl/harmonyrl.h)에 있습니다. `harmonyrl_sheet_new`로 음표 배열에서
악보를 만들 수도 있습니다.

## 파일

| 형식 | 읽기 | 쓰기 |
|---|---|---|
| MusicXML (`.musicxml`, `.xml`) | 멜로디와 코드 심벌 | 멜로디와 코드 심벌 |
| MIDI (`.mid`, `.midi`) | 멜로디 | 멜로디와 코드 |

- 악보는 박자표가 바뀌는 곳과, MusicXML에서는 리허설 마크에서 구간으로 나뉩니다. `bars`의 마디 번호는 모든 구간에 걸쳐
  셉니다.
- 가장 멜로디다운 파트(MusicXML)나 트랙(MIDI)을 읽습니다. 다른 것을 고르려면 `ReadOptions::part`를 주세요.
- 곡 전체에 조성 하나를 조표와 음으로 정합니다. 조표가 실제 음악과 다르면 `ReadOptions::key`를 주세요.
- 모델이 정확히 표기할 수 없는 코드 심벌은 근사하고, 그 마디를 `SheetImport::approximated`에 남깁니다. 반복 기호는
  펼치지 않고 적힌 대로 읽으며, `SheetImport::warnings`에 알립니다.
- 여러 번에 걸쳐 코드를 다듬으려면 MusicXML로 쓰고 다시 읽으세요. MIDI 출력에는 코드가 음표로만 남습니다.

## 빌드

CMake 3.28 이상, Git, C++23 컴파일러가 필요합니다. 나머지 의존성은 CMake가 내려받습니다.

| 시스템 | 컴파일러 | 패키지 |
|---|---|---|
| Windows | Visual Studio 2026 (MSVC 14.52 이상) | 없음 |
| macOS 14 이상, Apple Silicon | Xcode 26 | 없음 |
| Linux | GCC 14 이상 | 앱을 빌드할 때만, 아래 참고 |

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DHARMONYRL_BUILD_STANDALONE=ON -DHARMONYRL_BUILD_C_API=ON
cmake --build build --config Release --parallel
```

| 옵션 | 빌드하는 것 |
|---|---|
| `HARMONYRL_BUILD_STANDALONE` | 앱. 기본은 꺼짐 |
| `HARMONYRL_BUILD_C_API` | `harmonyrl_c`. 기본은 꺼짐 |

Ubuntu 24.04에서는 다음 패키지를 설치하고, 기본 컴파일러가 더 오래된 버전이므로 첫 `cmake` 명령에
`CC=gcc-14 CXX=g++-14`를 주세요.

```sh
sudo apt install gcc-14 g++-14 cmake ninja-build git ca-certificates pkg-config \
  libx11-dev libxrandr-dev libxcb-present-dev libfontconfig-dev libdbus-1-dev \
  libwayland-dev libxkbcommon-dev wayland-protocols
```

`cmake --install build --component standalone --prefix <폴더>`는 앱과 필요한 파일을 한 폴더에 모읍니다.
`--component c_api`는 C API를 같은 방식으로 모읍니다.

### 모델 내보내기

모델의 ONNX 파일은 [uv](https://docs.astral.sh/uv/)용 Python 프로젝트 [`tools/export`](tools/export)로 만듭니다. 같은
네트워크로 학습한 자신의 모델 폴더도 내보낼 수 있습니다.

```sh
cd tools/export
uv run export.py CloudHolic/harmonyrl-smooth <출력 폴더>
```

## 한계

- `harmonize` 한 번은 32마디까지 다루고, `harmonize_sheet`의 창은 겹치는 부분 너머로는 서로를 보지 못하므로 반복되는 절
  같은 곡 전체의 구조는 모델링하지 않습니다.
- 새 코드가 주변의 유지된 코드와 어울리지 않고 튈 수 있습니다. 다시 뽑거나 후보를 더 요청하세요.
- 모델은 멜로디 전체를 먼저 읽고 코드를 쓰므로, 실시간 연주를 따라갈 수 없습니다.

## 라이선스

코드는 MIT 라이선스입니다. 앱에는 다른 라이선스의 결과물도 들어 있습니다. 예를 들어 LGPL인
[Verovio](https://www.verovio.org)는 별도의 공유 라이브러리로 들어 있습니다. 전체 목록은
[`THIRD_PARTY_NOTICES.txt`](apps/standalone/THIRD_PARTY_NOTICES.txt)에 있습니다.

모델 가중치는 이 저장소에 들어 있지 않습니다. 가중치는 학습 데이터를 따라 CC BY-NC-SA 3.0입니다. 학습 데이터는
[Sheet Sage](https://github.com/chrisdonahue/sheetsage)와 함께 공개된 [Hooktheory](https://www.hooktheory.com)의 멜로디와
코드입니다(Donahue, Thickstun, Liang,
"[Melody Transcription via Generative Pre-Training](https://arxiv.org/abs/2212.01884)", ISMIR 2022).
