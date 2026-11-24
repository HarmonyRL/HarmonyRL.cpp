FetchContent_Declare(onnxruntime
	URL https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.32.0/microsoft.ml.onnxruntime.1.32.0.nupkg
	URL_HASH SHA256=a9150bc2992cbbb6722070da9910e1ffa989a8bfc67bdd5bb8e745ca755641db
	# A .nupkg is a zip archive, but CMake only extracts files with an archive extension.
	DOWNLOAD_NAME onnxruntime-1.32.0.zip
	FIND_PACKAGE_ARGS 1.32.0 NAMES onnxruntime
)
FetchContent_MakeAvailable(onnxruntime)

if(NOT TARGET onnxruntime::onnxruntime)
	if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
		set(onnxruntime_arch x64)
	elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
		set(onnxruntime_arch arm64)
	endif()

	if(WIN32)
		set(onnxruntime_os win)
	elseif(APPLE)
		set(onnxruntime_os osx)
	elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
		set(onnxruntime_os linux)
	endif()

	set(onnxruntime_native "${onnxruntime_SOURCE_DIR}/runtimes/${onnxruntime_os}-${onnxruntime_arch}/native")
	if(NOT IS_DIRECTORY "${onnxruntime_native}")
		message(FATAL_ERROR
			"The ONNX Runtime NuGet package has no library for "
			"${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR}; install ONNX Runtime and point "
			"CMAKE_PREFIX_PATH to it."
		)
	endif()

	add_library(onnxruntime::onnxruntime SHARED IMPORTED GLOBAL)
	set_target_properties(onnxruntime::onnxruntime PROPERTIES
		INTERFACE_INCLUDE_DIRECTORIES "${onnxruntime_SOURCE_DIR}/build/native/include"
	)

	if(WIN32)
		set_target_properties(onnxruntime::onnxruntime PROPERTIES
			IMPORTED_LOCATION "${onnxruntime_native}/onnxruntime.dll"
			IMPORTED_IMPLIB "${onnxruntime_native}/onnxruntime.lib"
		)
	else()
		if(APPLE)
			set(onnxruntime_file libonnxruntime.dylib)
			set(onnxruntime_soname libonnxruntime.1.dylib)
		else()
			set(onnxruntime_file libonnxruntime.so)
			set(onnxruntime_soname libonnxruntime.so.1)
		endif()

		# The loader looks for the library by its SONAME, which the package does not ship as a file.
		file(MAKE_DIRECTORY "${onnxruntime_BINARY_DIR}")
		file(CREATE_LINK
			"${onnxruntime_native}/${onnxruntime_file}"
			"${onnxruntime_BINARY_DIR}/${onnxruntime_soname}"
			SYMBOLIC
		)
		set_target_properties(onnxruntime::onnxruntime PROPERTIES
			IMPORTED_LOCATION "${onnxruntime_BINARY_DIR}/${onnxruntime_soname}"
		)
	endif()
endif()
