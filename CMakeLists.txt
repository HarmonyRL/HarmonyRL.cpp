cmake_minimum_required(VERSION 3.28)
project("HarmonyRL.cpp" VERSION 0.1.0 LANGUAGES CXX)

if(MSVC)
	add_compile_options(/utf-8)
endif()

option(HARMONYRL_BUILD_C_API "Build the C API as a shared library" OFF)
if(HARMONYRL_BUILD_C_API)
	# Every static library goes into the shared one.
	set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

include(FetchContent)

FetchContent_Declare(nlohmann_json
	URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
	URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
	FIND_PACKAGE_ARGS 3.12.0 NAMES nlohmann_json
)
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(mx
	URL https://github.com/webern/mx/archive/refs/tags/v0.7.6.tar.gz
	URL_HASH SHA256=fef6461e8da10be6202c66c2e83c96c03fa2b05fd6c8e8dcf73455204e5a0496
	EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(mx)

get_property(mx_targets DIRECTORY ${mx_SOURCE_DIR} PROPERTY BUILDSYSTEM_TARGETS)
set_target_properties(${mx_targets} PROPERTIES EXPORT_COMPILE_COMMANDS OFF)

include(cmake/onnxruntime.cmake)
include(cmake/package.cmake)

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

if(HARMONYRL_BUILD_C_API)
	add_library(harmonyrl_c SHARED src/c_api.cpp)
	add_library(harmonyrl::harmonyrl_c ALIAS harmonyrl_c)

	set_target_properties(harmonyrl_c PROPERTIES CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES OFF)
	target_include_directories(harmonyrl_c
		PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
		PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
	)
	target_link_libraries(harmonyrl_c PRIVATE harmonyrl)
	target_compile_options(harmonyrl_c PRIVATE $<TARGET_PROPERTY:harmonyrl,COMPILE_OPTIONS>)

	# Only the C functions are exported, not those of the static libraries inside.
	if(WIN32)
		add_custom_command(TARGET harmonyrl_c POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different -t $<TARGET_FILE_DIR:harmonyrl_c> $<TARGET_RUNTIME_DLLS:harmonyrl_c>
			COMMAND_EXPAND_LISTS
		)
	elseif(APPLE)
		target_link_options(harmonyrl_c PRIVATE "LINKER:-exported_symbol,_harmonyrl_*")
	else()
		target_link_options(harmonyrl_c PRIVATE "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/cmake/harmonyrl_c.map")
	endif()

	set_target_properties(harmonyrl_c PROPERTIES INSTALL_RPATH ${package_rpath})
	install(TARGETS harmonyrl_c
	  COMPONENT c_api
		RUNTIME DESTINATION bin
		LIBRARY DESTINATION lib
		ARCHIVE DESTINATION lib
	)
	install(FILES include/harmonyrl/harmonyrl.h DESTINATION include/harmonyrl COMPONENT c_api)
	install_library_parts(c_api $<IF:$<PLATFORM_ID:Windows>,bin,lib>)
endif()

option(HARMONYRL_BUILD_STANDALONE "Build the standalone app" OFF)
if(HARMONYRL_BUILD_STANDALONE)
	add_subdirectory(apps/standalone)
endif()
