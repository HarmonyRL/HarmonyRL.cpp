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
	# A format the app never loads, with half the code of the library.
	set(NO_HUMDRUM_SUPPORT ON)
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

if(NOT WIN32)
	FetchContent_Declare(mbedtls
		URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.3.0/mbedtls-4.3.0.tar.bz2
		URL_HASH SHA256=1c87cba094cb40f097ebe0eba440a74939b71dab4e1d0d566bc90749ff381d18
		EXCLUDE_FROM_ALL
	)
	block(PROPAGATE mbedtls_SOURCE_DIR)
		set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
		set(ENABLE_PROGRAMS OFF)
		set(ENABLE_TESTING OFF)
		# Warnings of newer compilers must not stop the build.
		set(MBEDTLS_FATAL_WARNINGS OFF)
		set(CMAKE_EXPORT_COMPILE_COMMANDS OFF)
		FetchContent_MakeAvailable(mbedtls)
	endblock()
endif()

FetchContent_Declare(curl
	URL https://github.com/curl/curl/releases/download/curl-8_24_0/curl-8.24.0.tar.xz
	URL_HASH SHA256=fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174
	EXCLUDE_FROM_ALL
	FIND_PACKAGE_ARGS NAMES CURL
)
block()
	# Let these settings stand over curl's cache entries, and FindMbedTLS take the variables below rather than search.
	set(CMAKE_POLICY_DEFAULT_CMP0125 NEW)
	set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
	set(BUILD_SHARED_LIBS OFF)
	set(BUILD_STATIC_LIBS ON)
	set(BUILD_CURL_EXE OFF)
	set(BUILD_TESTING OFF)
	set(BUILD_EXAMPLES OFF)
	set(BUILD_LIBCURL_DOCS OFF)
	set(BUILD_MISC_DOCS OFF)
	set(ENABLE_CURL_MANUAL OFF)
	set(CURL_DISABLE_INSTALL ON)
	# Its warnings would also cover the mbedTLS headers.
	set(PICKY_COMPILER OFF)
	# HTTPS only, with no optional libraries.
	foreach(protocol DICT FILE FTP GOPHER IMAP IPFS LDAP MQTT POP3 RTSP SMTP TELNET TFTP WEBSOCKETS)
		set(CURL_DISABLE_${protocol} ON)
	endforeach()
	set(CURL_USE_LIBPSL OFF)
	set(CURL_USE_LIBSSH2 OFF)
	set(USE_LIBIDN2 OFF)
	set(USE_NGHTTP2 OFF)
	set(CURL_ZLIB OFF)
	set(CURL_BROTLI OFF)
	set(CURL_ZSTD OFF)
	# The app gives the CA certificates of the OS; Schannel finds them itself. In the cache, as curl reads 'none' from
	# there and then removes it.
	set(CURL_CA_BUNDLE none CACHE STRING "")
	set(CURL_CA_PATH none CACHE STRING "")
	set(CURL_DISABLE_CA_SEARCH ON)
	if(WIN32)
		set(CURL_USE_SCHANNEL ON)
	else()
		set(CURL_USE_MBEDTLS ON)
		set(MBEDTLS_INCLUDE_DIR ${mbedtls_SOURCE_DIR}/include)
		set(MBEDTLS_LIBRARY MbedTLS::mbedtls)
		set(MBEDX509_LIBRARY MbedTLS::mbedx509)
		set(MBEDCRYPTO_LIBRARY TF-PSA-Crypto::tfpsacrypto)
	endif()
	set(CMAKE_EXPORT_COMPILE_COMMANDS OFF)
	FetchContent_MakeAvailable(curl)
endblock()

set(font_dir ${CMAKE_CURRENT_BINARY_DIR}/fonts)
set(font_url https://raw.githubusercontent.com/notofonts/noto-cjk/523d033d6cb47f4a80c58a35753646f5c3608a78)
# Not the variable font, which Visage draws in its thinnest weight.
file(DOWNLOAD ${font_url}/Sans/SubsetOTF/KR/NotoSansKR-Regular.otf ${font_dir}/NotoSansKR.otf
	EXPECTED_HASH SHA256=69975a0ac8472717870aefeab0a4d52739308d90856b9955313b2ad5e0148d68
)
file(DOWNLOAD ${font_url}/LICENSE ${font_dir}/OFL.txt
	EXPECTED_HASH SHA256=6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2
)

add_library(harmonyrl_app STATIC
	core/dialogs.cpp
	core/document.cpp
	core/download.cpp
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
	ui/setup_view.cpp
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
	PRIVATE CURL::libcurl nfd nlohmann_json::nlohmann_json verovio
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
	COMMAND ${CMAKE_COMMAND} -E copy_if_different -t ${app_dir}/resources ${font_dir}/NotoSansKR.otf ${font_dir}/OFL.txt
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

foreach(dependency visage freetype nfd curl)
  FetchContent_GetProperties(${dependency})
endforeach()

set_target_properties(harmonyrl_standalone PROPERTIES INSTALL_RPATH ${package_rpath})
install(TARGETS harmonyrl_standalone RUNTIME DESTINATION . COMPONENT standalone)
install(TARGETS verovio
  RUNTIME DESTINATION . COMPONENT standalone
  LIBRARY DESTINATION . COMPONENT standalone
)
install(DIRECTORY ${app_dir}/resources DESTINATION . COMPONENT standalone)
install(FILES THIRD_PARTY_NOTICES.txt DESTINATION . COMPONENT standalone)
install_library_parts(standalone .)

install_license(standalone verovio-gpl ${verovio_SOURCE_DIR} COPYING)
install_license(standalone verovio-lgpl ${verovio_SOURCE_DIR} COPYING.LESSER)
install_license(standalone jsonxx ${verovio_SOURCE_DIR} include/json/LICENSE)
install_license(standalone tuning-library ${verovio_SOURCE_DIR} include/tuning-library/LICENSE.md)
install_license(standalone visage ${visage_SOURCE_DIR} LICENSE)
install_license(standalone lucide ${visage_SOURCE_DIR} visage_windowing/cursors/LICENSE)
install_license(standalone stb ${visage_SOURCE_DIR} visage_graphics/third_party/stb/LICENSE)
install_license(standalone apache-2.0 ${visage_SOURCE_DIR} visage_graphics/fonts/LICENSE)
install_license(standalone freetype ${freetype_SOURCE_DIR} docs/FTL.TXT)
install_license(standalone nativefiledialog-extended ${nfd_SOURCE_DIR} LICENSE)
install_license(standalone curl "${curl_SOURCE_DIR}" COPYING)
if(NOT WIN32)
	install_license(standalone mbedtls ${mbedtls_SOURCE_DIR} LICENSE)
endif()
