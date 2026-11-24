cmake_minimum_required(VERSION 3.24)
project("HarmonyRL.cpp" VERSION 0.1.0 LANGUAGES CXX)

include(FetchContent)
include(cmake/onnxruntime.cmake)

add_library(harmonyrl
	src/fraction.cpp
	src/key.cpp
	src/melody.cpp
	src/meter.cpp
	src/onnx.cpp
	src/pitch.cpp
	src/validate.cpp
)
add_library(harmonyrl::harmonyrl ALIAS harmonyrl)

target_compile_features(harmonyrl PUBLIC cxx_std_23)
set_target_properties(harmonyrl PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(harmonyrl
	PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
	PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(harmonyrl PRIVATE onnxruntime::onnxruntime)

if(MSVC)
	target_compile_options(harmonyrl PRIVATE /W4)
else()
	target_compile_options(harmonyrl PRIVATE -Wall -Wextra -Wpedantic)
endif()
