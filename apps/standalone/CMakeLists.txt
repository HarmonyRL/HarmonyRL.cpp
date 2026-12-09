include(FetchContent)

FetchContent_Declare(verovio
	URL https://github.com/rism-digital/verovio/archive/refs/tags/version-6.4.1.tar.gz
	URL_HASH SHA256=401e555ab19825d6843f662c8d4e40a310f0f63f349461d24b685d6e32209fbc
	SOURCE_SUBDIR cmake
	EXCLUDE_FROM_ALL
)
block(PROPAGATE verovio_SOURCE_DIR)
	set(BUILD_AS_LIBRARY ON)
	# Verovio's CMake exports no symbols from its Windows DLL.
	set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)
	# Kept out of compile_commands.json, or clangd gives the app's headers the flags of a Verovio source.
	set(CMAKE_EXPORT_COMPILE_COMMANDS OFF)
	FetchContent_MakeAvailable(verovio)
endblock()

add_library(harmonyrl_app STATIC
	engraving.cpp
)
target_compile_features(harmonyrl_app PUBLIC cxx_std_23)
set_target_properties(harmonyrl_app PROPERTIES CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES OFF)
# Verovio gives its include folders only to its own directory.
target_include_directories(harmonyrl_app SYSTEM PRIVATE
	${verovio_SOURCE_DIR}/include
	${verovio_SOURCE_DIR}/include/vrv
	${verovio_SOURCE_DIR}/include/crc
	${verovio_SOURCE_DIR}/include/hum
	${verovio_SOURCE_DIR}/include/json
	${verovio_SOURCE_DIR}/include/midi
	${verovio_SOURCE_DIR}/include/pugi
	${verovio_SOURCE_DIR}/include/tuning-library
	${verovio_SOURCE_DIR}/include/zip
	${verovio_SOURCE_DIR}/libmei/addons
	${verovio_SOURCE_DIR}/libmei/dist
)
target_link_libraries(harmonyrl_app
	PUBLIC harmonyrl::harmonyrl
	PRIVATE nlohmann_json::nlohmann_json verovio
)

if(MSVC)
	target_compile_options(harmonyrl_app PRIVATE /W4)
else()
	target_compile_options(harmonyrl_app PRIVATE -Wall -Wextra -Wpedantic)
endif()
