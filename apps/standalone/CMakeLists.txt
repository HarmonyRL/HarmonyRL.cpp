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

FetchContent_Declare(visage
	URL https://github.com/VitalAudio/visage/archive/refs/tags/v1.0.0.tar.gz
	URL_HASH SHA256=4ad2deb0ac069c1ac070652691d7eef8ee47961748bc3859d14f49d3bd0a7335
	EXCLUDE_FROM_ALL
)
block()
	# Kept out of compile_commands.json for the same reason as Verovio.
	set(CMAKE_EXPORT_COMPILE_COMMANDS OFF)
	FetchContent_MakeAvailable(visage)
endblock()

FetchContent_Declare(nfd
	URL https://github.com/btzy/nativefiledialog-extended/archive/refs/tags/v1.4.1.tar.gz
	URL_HASH SHA256=4a01eafa921169f009f3e83bea8e287d9e5d0b94ca9064cf7f0a546652d7c884
	EXCLUDE_FROM_ALL
)
block()
	# Let these settings stand over the options of its older CMake code.
	set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
	# Through xdg-desktop-portal on Linux, rather than GTK, which would be a large dependency.
	set(NFD_PORTAL ON)
	# The release archive lacks the Wayland protocol files; the portal needs no parent window anyway.
	set(NFD_WAYLAND OFF)
	set(CMAKE_EXPORT_COMPILE_COMMANDS OFF)
	FetchContent_MakeAvailable(nfd)
endblock()

set(font_dir ${CMAKE_CURRENT_BINARY_DIR}/fonts)
set(font_url https://raw.githubusercontent.com/google/fonts/b38c5c93af322c45f633e17ac440ec1e6c94d489/ofl/notosanskr)
file(DOWNLOAD ${font_url}/NotoSansKR%5Bwght%5D.ttf ${font_dir}/NotoSansKR.ttf
	EXPECTED_HASH SHA256=194018e6b2b293a7964f037b25c0249ce1418bc9ab3c971060a03aa57861e252
)
file(DOWNLOAD ${font_url}/OFL.txt ${font_dir}/OFL.txt
	EXPECTED_HASH SHA256=1c05c68c34f9708415aada51f17e1b0092d2cea709bf4a94cd38114f9e73d7d9
)

add_library(harmonyrl_app STATIC
	core/dialogs.cpp
	core/document.cpp
	core/engraving.cpp
	core/labels.cpp
	core/paths.cpp
	core/settings.cpp
	core/worker.cpp
	ui/candidate_list.cpp
	ui/main_editor.cpp
	ui/panel.cpp
	ui/path_prompt.cpp
	ui/save_prompt.cpp
	ui/sheet_view.cpp
)
target_compile_features(harmonyrl_app PUBLIC cxx_std_23)
set_target_properties(harmonyrl_app PROPERTIES CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES OFF)
target_include_directories(harmonyrl_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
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
	PUBLIC harmonyrl::harmonyrl visage
	PRIVATE nfd nlohmann_json::nlohmann_json verovio
)

add_executable(harmonyrl_standalone
	main.cpp
)
set_target_properties(harmonyrl_standalone PROPERTIES
	OUTPUT_NAME HarmonyRL
	WIN32_EXECUTABLE ON
	CXX_EXTENSIONS OFF
	CXX_SCAN_FOR_MODULES OFF
)
if(MSVC)
	target_sources(harmonyrl_standalone PRIVATE windows.manifest)
	# Keeps main() as the entry point of a GUI executable.
	target_link_options(harmonyrl_standalone PRIVATE /ENTRY:mainCRTStartup)
endif()
target_link_libraries(harmonyrl_standalone PRIVATE harmonyrl_app)

set(verovio_data ${verovio_SOURCE_DIR}/data)
set(app_dir $<TARGET_FILE_DIR:harmonyrl_standalone>)
add_custom_command(TARGET harmonyrl_standalone POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${verovio_data}/Bravura ${app_dir}/resources/verovio/Bravura
	COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${verovio_data}/Leipzig ${app_dir}/resources/verovio/Leipzig
	COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${verovio_data}/text ${app_dir}/resources/verovio/text
	COMMAND ${CMAKE_COMMAND} -E copy_if_different -t ${app_dir}/resources/verovio
		${verovio_data}/Bravura.xml ${verovio_data}/Bravura.css ${verovio_data}/Leipzig.xml ${verovio_data}/Leipzig.css
	COMMAND ${CMAKE_COMMAND} -E copy_if_different -t ${app_dir}/resources ${font_dir}/NotoSansKR.ttf ${font_dir}/OFL.txt
	# Empty where the loader finds shared libraries by RPATH.
	COMMAND ${CMAKE_COMMAND} -E copy_if_different -t ${app_dir} $<TARGET_RUNTIME_DLLS:harmonyrl_standalone>
	COMMAND_EXPAND_LISTS
)

if(MSVC)
	target_compile_options(harmonyrl_app PRIVATE /W4)
	target_compile_options(harmonyrl_standalone PRIVATE /W4)
else()
	target_compile_options(harmonyrl_app PRIVATE -Wall -Wextra -Wpedantic)
	target_compile_options(harmonyrl_standalone PRIVATE -Wall -Wextra -Wpedantic)
endif()
