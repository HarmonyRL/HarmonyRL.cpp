# `cmake --install` with a component makes the folder of a release archive.

if(APPLE)
	set(package_rpath @loader_path)
else()
	set(package_rpath $ORIGIN)
endif()

# Does nothing if `source` is empty, as it is for a dependency found on the system rather than downloaded.
function(install_license component name source file)
	if(source)
		install(FILES ${source}/${file} DESTINATION licenses RENAME ${name}.txt COMPONENT ${component})
	endif()
endfunction()

# Installs the shared libraries that harmonyrl needs to `directory`, and the licenses of all it is made of.
function(install_library_parts component directory)
	if(MSVC)
		# The Visual C++ runtime, which a PC may lack.
		set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP ON)
		include(InstallRequiredSystemLibraries)
		install(PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION ${directory} COMPONENT ${component})
	endif()

	if(onnxruntime_native AND WIN32)
	  install(PROGRAMS ${onnxruntime_native}/onnxruntime.dll DESTINATION ${directory} COMPONENT ${component})
	elseif(onnxruntime_native)
	  install(PROGRAMS ${onnxruntime_native}/${onnxruntime_file}
			DESTINATION ${directory}
			RENAME ${onnxruntime_soname}
			COMPONENT ${component}
		)
	endif()

	install_license(${component} onnxruntime "${onnxruntime_SOURCE_DIR}" LICENSE)
	install_license(${component} onnxruntime-third-party "${onnxruntime_SOURCE_DIR}" ThirdPartyNotices.txt)
	install_license(${component} nlohmann-json "${nlohmann_json_SOURCE_DIR}" LICENSE.MIT)
	install_license(${component} mx ${mx_SOURCE_DIR} LICENSE)
	install(DIRECTORY ${mx_SOURCE_DIR}/docs/Licenses/ DESTINATION licenses/mx COMPONENT ${component})
	install(FILES ${PROJECT_SOURCE_DIR}/LICENSE DESTINATION . COMPONENT ${component})
endfunction()
