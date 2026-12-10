cmake_minimum_required(VERSION 3.28)
project("HarmonyRL.cpp" VERSION 0.1.0 LANGUAGES CXX)

if(MSVC)
	add_compile_options(/utf-8)
endif()

include(FetchContent)

FetchContent_Declare(nlohmann_json
	URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
	URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
	FIND_PACKAGE_ARGS 3.12.0 NAMES nlohmann_json
)
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(mx
	URL https://github.com/webern/mx/archive/refs/tags/v0.7.4.tar.gz
	URL_HASH SHA256=a2c4fc6856f87728d59a1e234b079f45ae304988871e6976f4695286606e25f3
	EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(mx)

get_property(mx_targets DIRECTORY ${mx_SOURCE_DIR} PROPERTY BUILDSYSTEM_TARGETS)
set_target_properties(${mx_targets} PROPERTIES EXPORT_COMPILE_COMMANDS OFF)

include(cmake/onnxruntime.cmake)

add_library(harmonyrl
	src/harmonizer.cpp
	src/ingest/chords.cpp
	src/ingest/common.cpp
	src/ingest/midi.cpp
	src/ingest/musicxml.cpp
	src/ingest/musicxml/harmony.cpp
	src/ingest/musicxml/marks.cpp
	src/ingest/musicxml/measures.cpp
	src/ingest/sheet.cpp
	src/models/config.cpp
	src/models/features.cpp
	src/models/onnx.cpp
	src/models/policy.cpp
	src/models/random.cpp
	src/render/midi.cpp
	src/render/score.cpp
	src/render/score/harmony.cpp
	src/render/score/notes.cpp
	src/render/sheet.cpp
	src/render/symbol.cpp
	src/render/voicing.cpp
	src/schema/fraction.cpp
	src/schema/key.cpp
	src/schema/melody.cpp
	src/schema/meter.cpp
	src/schema/pitch.cpp
	src/schema/validate.cpp
	src/schema/vocab.cpp
	src/sheet_ops.cpp
	src/smf.cpp
)
add_library(harmonyrl::harmonyrl ALIAS harmonyrl)

target_compile_features(harmonyrl PUBLIC cxx_std_23)
set_target_properties(harmonyrl PROPERTIES CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES OFF)
target_include_directories(harmonyrl
	PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
	PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(harmonyrl PRIVATE mx nlohmann_json::nlohmann_json onnxruntime::onnxruntime)

if(MSVC)
	target_compile_options(harmonyrl PRIVATE /W4)
else()
	target_compile_options(harmonyrl PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(HARMONYRL_BUILD_STANDALONE "Build the standalone app" OFF)
if(HARMONYRL_BUILD_STANDALONE)
	add_subdirectory(apps/standalone)
endif()
