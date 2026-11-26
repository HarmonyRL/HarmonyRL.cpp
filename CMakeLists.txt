cmake_minimum_required(VERSION 3.24)
project("HarmonyRL.cpp" VERSION 0.1.0 LANGUAGES CXX)

include(FetchContent)

FetchContent_Declare(nlohmann_json
	URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
	URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
	FIND_PACKAGE_ARGS 3.12.0 NAMES nlohmann_json
)
FetchContent_MakeAvailable(nlohmann_json)

include(cmake/onnxruntime.cmake)

add_library(harmonyrl
	src/config.cpp
	src/features.cpp
	src/fraction.cpp
	src/harmonizer.cpp
	src/ingest.cpp
	src/key.cpp
	src/melody.cpp
	src/meter.cpp
	src/onnx.cpp
	src/pitch.cpp
	src/policy.cpp
	src/random.cpp
	src/sheet_ops.cpp
	src/symbol.cpp
	src/validate.cpp
	src/vocab.cpp
	src/voicing.cpp
)
add_library(harmonyrl::harmonyrl ALIAS harmonyrl)

target_compile_features(harmonyrl PUBLIC cxx_std_23)
set_target_properties(harmonyrl PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(harmonyrl
	PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
	PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(harmonyrl PRIVATE nlohmann_json::nlohmann_json onnxruntime::onnxruntime)

if(MSVC)
	target_compile_options(harmonyrl PRIVATE /W4)
else()
	target_compile_options(harmonyrl PRIVATE -Wall -Wextra -Wpedantic)
endif()
