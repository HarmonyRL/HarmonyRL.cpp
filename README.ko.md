# HarmonyRL.cpp

[English](README.md) | 한국어

Python 없이 C++만으로 멜로디에 어울리는 코드 진행을 만듭니다. MusicXML이나 MIDI로 된 리드시트를 읽어 멜로디에 코드를
붙이고, 원하는 마디만 골라 나머지는 그대로 둔 채 다시 생성할 수 있습니다.

이 저장소는 Python 라이브러리 [HarmonyRL](https://github.com/HarmonyRL/HarmonyRL)의 모델을
[ONNX Runtime](https://onnxruntime.ai)을 이용해 CPU에서 실행합니다. 구성은 다음과 같습니다.

- Windows, macOS, Linux용 **데스크톱 앱**
- **C++ 라이브러리** `harmonyrl`
- 다른 언어에서도 호출할 수 있는 공유 라이브러리 형태의 **C API** `harmonyrl_c`

## 모델

| 모델 | 스타일 |
|---|---|
| [`CloudHolic/harmonyrl-chromatic`](https://huggingface.co/CloudHolic/harmonyrl-chromatic) | 조성 밖의 코드를 많이 쓰는 풍부한 리하모니제이션 |
| [`CloudHolic/harmonyrl-smooth`](https://huggingface.co/CloudHolic/harmonyrl-smooth) | 협화적이고 자연스럽게 해결되는 진행 |
| [`CloudHolic/harmonyrl-base`](https://huggingface.co/CloudHolic/harmonyrl-base) | 학습 데이터에 가까운 진행 |

앱에서는 모델을 바로 내려받을 수 있습니다. 라이브러리에서 사용하려면 모델 저장소의 `onnx` 폴더를 내려받으세요. 예를 들어
[Hugging Face CLI](https://huggingface.co/docs/huggingface_hub/guides/cli)를 사용하면 다음과 같습니다.

```sh
hf download CloudHolic/harmonyrl-chromatic --include "onnx/*" --local-dir harmonyrl-chromatic
```

이때 라이브러리에 넘겨줄 모델 폴더는 `harmonyrl-chromatic/onnx`입니다.

## 앱

[릴리스 페이지](https://github.com/HarmonyRL/HarmonyRL.cpp/releases)에서 운영체제에 맞는 `HarmonyRL` 압축 파일을 내려받아
압축을 풉니다. 앱을 실행하려면 폴더 안의 다른 파일도 필요하므로 실행 파일만 따로 옮기지 마세요.

1. 처음 실행하면 모델을 설정하는 창이 나타납니다. Hugging Face 액세스 토큰을 입력해 모델을 내려받거나, 이미 받아 둔 모델
   폴더를 선택하세요.
2. MusicXML이나 MIDI 파일을 열거나 창으로 끌어다 놓습니다.
3. **Generate whole sheet**를 누르면 곡 전체의 코드를 생성합니다. 일부만 다시 생성하려면 원하는 마디를 클릭하거나
   드래그해 선택한 다음 **Regenerate**를 누릅니다.
4. 후보를 하나씩 클릭해 비교해 보고, 마음에 드는 후보에서 **Keep**을 누릅니다.
5. **Save**를 누르면 MusicXML로, **Export MIDI**를 누르면 MIDI로 저장합니다. 저장한 파일에는 멜로디와 코드만 들어가며,
   원본에 있던 가사나 다른 악기 파트는 포함되지 않습니다.

### 앱 실행하기

서명되지 않은 앱이라 Windows와 macOS에서는 처음 실행할 때 차단됩니다.

- **Windows**: SmartScreen 창에서 **추가 정보**를 누른 다음 **실행**을 누릅니다.
- **macOS** (14 이상, Apple Silicon): 터미널에서 다음과 같이 내려받은 파일에 붙은 격리 속성을 제거한 뒤 실행합니다.

  ```sh
  cd HarmonyRL-v0.1.0-macos-arm64
  xattr -dr com.apple.quarantine .
  ./HarmonyRL
  ```

- **Linux** (Ubuntu 24.04 또는 그 이후에 나온 배포판): Vulkan 드라이버가 필요합니다. Ubuntu에서는 `libvulkan1`과 함께
  `mesa-vulkan-drivers` 또는 GPU 제조사의 드라이버를 설치하세요. 파일 대화상자를 사용하려면 `xdg-desktop-portal`이
  필요하며, 없으면 파일 경로를 앱에 직접 입력해야 합니다.

## C++ 라이브러리

CMake 프로젝트에 다음과 같이 추가합니다.

```cmake
include(FetchContent)
FetchContent_Declare(harmonyrl
	GIT_REPOSITORY https://github.com/HarmonyRL/HarmonyRL.cpp
	GIT_TAG v0.1.0
)
FetchContent_MakeAvailable(harmonyrl)

target_link_libraries(my_app PRIVATE harmonyrl::harmonyrl)
```

Windows에서는 `onnxruntime.dll`이 실행 파일과 같은 폴더에 있어야 합니다. 다음 설정을 추가하면 빌드할 때마다 자동으로
복사됩니다.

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

실패할 수 있는 함수는 모두 `std::expected`를 반환하며, 실패하면 여기에 `Error`가 담깁니다. 이미 코드 심벌이 있는
리드시트도 같은 방법으로 사용합니다. 파일을 읽은 뒤 `bars`로 마디를 지정하면 그 마디의 코드만 새로 생성합니다.

`HarmonyRL::harmonize`는 파일 없이 사용할 수 있으며, 최대 32마디의 `Melody` 하나를 받습니다. 이보다 긴 곡은
`harmonize_sheet`가 서로 겹치는 32마디 단위로 나누어 처리합니다. 두 함수 모두 생성이 끝나야 반환되므로, GUI
프로그램에서는 별도의 스레드에서 호출하세요.

### 생성 설정

모델마다 기본 설정이 `generation_config.json`에 들어 있습니다. 함수를 호출할 때 넘긴 옵션은 그 호출에만 적용됩니다. 이후의
모든 호출에 적용할 기본값을 바꾸려면 `model.generation_config`를 수정하세요.

| 설정 | 의미 |
|---|---|
| `temperature` | 샘플링 온도. 낮을수록 무난한 코드가, 높을수록 다양한 코드가 나옵니다 |
| `pool` | 일부 마디만 다시 생성할 때 후보 하나를 고르기 위해 만드는 초안의 수. 뒤에 오는 코드와 잘 이어지는 초안일수록 선택될 확률이 높습니다 |
| `max_duplicates` | 서로 다른 후보를 찾을 때 허용하는 중복 횟수. 중복된 결과가 이만큼 나오면 탐색을 멈춥니다 |

후보는 항상 서로 다르기 때문에, `candidates`로 요청한 수(최대 16개)보다 적게 나올 수도 있습니다. `seed`를 같은 값으로
지정하면 같은 컴퓨터에서는 같은 결과가 나오지만, Python 라이브러리의 결과와는 다릅니다.

## C API

[릴리스 페이지](https://github.com/HarmonyRL/HarmonyRL.cpp/releases)의 `harmonyrl_c` 압축 파일에는 헤더, 공유 라이브러리,
ONNX Runtime이 들어 있습니다. 공유 라이브러리와 ONNX Runtime은 같은 폴더에 있어야 합니다.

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

각 함수의 설명은 [`harmonyrl.h`](include/harmonyrl/harmonyrl.h)에 있습니다. 파일을 읽는 대신 `harmonyrl_sheet_new`에 음표
배열을 넘겨 악보를 만들 수도 있습니다.

## 파일 형식

| 형식 | 읽기 | 쓰기 |
|---|---|---|
| MusicXML (`.musicxml`, `.xml`) | 멜로디와 코드 심벌 | 멜로디와 코드 심벌 |
| MIDI (`.mid`, `.midi`) | 멜로디 | 멜로디와 코드 |

- 박자표가 바뀌는 곳마다 곡을 여러 구간(`SheetPart`)으로 나눕니다. MusicXML은 리허설 마크가 있는 곳에서도 나눕니다.
  `bars`에 쓰는 마디 번호는 구간과 관계없이 곡의 첫 마디를 0으로 하여 셉니다.
- 멜로디는 MusicXML의 파트나 MIDI의 트랙 중에서 가장 멜로디다운 것을 자동으로 고릅니다. 직접 고르려면
  `ReadOptions::part`를 지정하세요.
- 조성은 조표와 음표를 바탕으로 곡 전체에 하나만 정합니다. 조표가 실제 조성과 다르면 `ReadOptions::key`로 직접
  지정하세요.
- 모델이 표현할 수 없는 코드 심벌은 가장 가까운 코드로 바꾸고, 해당 마디를 `SheetImport::approximated`에 기록합니다.
  도돌이표 같은 반복 기호는 펼치지 않으며, 파일에 반복 기호가 있으면 `SheetImport::warnings`로 알려 줍니다.
- 코드를 여러 번에 걸쳐 다듬으려면 MusicXML로 저장한 뒤 그 파일을 다시 여세요. MIDI로 저장한 코드는 다시 읽어 올 수
  없습니다.

## 빌드

Git, CMake 3.28 이상, C++23 컴파일러가 필요합니다. 나머지 의존성은 CMake가 자동으로 내려받습니다.

| 운영체제 | 필요한 것 |
|---|---|
| Windows | Visual Studio 2026 (MSVC 14.52), CMake 4.2 |
| macOS, Apple Silicon | Xcode 26.4 또는 해당 버전의 Command Line Tools |
| Linux | GCC 14 |

표의 버전은 실제로 빌드를 확인한 가장 낮은 버전입니다. 이보다 오래된 컴파일러는 C++23을 일부만 지원하므로 빌드에 실패할 수
있습니다.

Linux에서 앱을 빌드하려면 pkg-config와 다음 라이브러리의 개발 패키지도 필요합니다.

- libX11, libXrandr, libxcb-present, Fontconfig, D-Bus
- Wayland를 직접 지원하려면: Wayland, libxkbcommon, wayland-protocols 1.32 이상

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DHARMONYRL_BUILD_STANDALONE=ON -DHARMONYRL_BUILD_C_API=ON
cmake --build build --config Release --parallel
```

| 옵션 | 빌드 대상 | 기본값 |
|---|---|---|
| `HARMONYRL_BUILD_STANDALONE` | 앱 | `OFF` |
| `HARMONYRL_BUILD_C_API` | C API | `OFF` |

앱과 실행에 필요한 파일을 한 폴더에 모으려면 `standalone` 컴포넌트를 설치합니다. C API는 `c_api`를 지정하세요.

```sh
cmake --install build --component standalone --prefix <폴더>
```

### 모델 내보내기

모델의 ONNX 파일은 [uv](https://docs.astral.sh/uv/)로 실행하는 Python 프로젝트 [`tools/export`](tools/export)로
만들었습니다. 같은 구조로 직접 학습한 모델도 내보낼 수 있습니다.

```sh
cd tools/export
uv run export.py CloudHolic/harmonyrl-smooth <출력 폴더>
```

## 한계

- `harmonize`는 한 번에 최대 32마디를 처리합니다. `harmonize_sheet`가 긴 곡을 나누어 처리할 때도 서로 겹치는 마디 말고는
  다른 부분을 참고하지 못하므로, 반복되는 절처럼 곡 전체에 걸친 구조는 반영되지 않습니다.
- 일부 마디만 다시 생성하면 새 코드가 앞뒤 코드와 매끄럽게 이어지지 않을 수 있습니다. 그럴 때는 다시 생성하거나 후보 수를
  늘려 보세요.
- 멜로디 전체를 읽은 다음에야 코드를 만들 수 있으므로 실시간 연주 반주에는 사용할 수 없습니다.

## 라이선스

소스 코드는 MIT 라이선스로 배포합니다. 앱에는 LGPL 라이선스의 공유 라이브러리인 [Verovio](https://www.verovio.org)를
비롯해 다른 라이선스를 따르는 구성 요소도 들어 있습니다. 전체 목록은
[`THIRD_PARTY_NOTICES.txt`](apps/standalone/THIRD_PARTY_NOTICES.txt)에서 확인할 수 있습니다.

모델 가중치는 이 저장소에 포함되어 있지 않으며, 학습 데이터의 라이선스에 따라 CC BY-NC-SA 3.0으로 배포합니다. 학습 데이터는
[Sheet Sage](https://github.com/chrisdonahue/sheetsage)와 함께 공개된 [Hooktheory](https://www.hooktheory.com)의 멜로디와
코드입니다(Donahue, Thickstun, Liang,
"[Melody Transcription via Generative Pre-Training](https://arxiv.org/abs/2212.01884)", ISMIR 2022).
