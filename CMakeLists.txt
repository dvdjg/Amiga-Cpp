cmake_minimum_required(VERSION 3.20)

project(amiga_cpp_headers
	VERSION 0.1.0
	DESCRIPTION "Header-only C++23 logical subset of Amiga-Cpp"
	LANGUAGES CXX)

# El manifiesto es la fuente unica de los modulos y categorias del subconjunto.
# Los modulos son header-only y no dependen de engine/src/platform ni de support/.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/header_only.json" _amiga_cpp_manifest)
string(JSON _amiga_cpp_module_count LENGTH "${_amiga_cpp_manifest}" modules)
string(JSON _amiga_cpp_test_category_count LENGTH "${_amiga_cpp_manifest}" test_categories)

add_library(amiga_cpp_headers INTERFACE)
add_library(AmigaCpp::headers ALIAS amiga_cpp_headers)
set_target_properties(amiga_cpp_headers PROPERTIES EXPORT_NAME headers)

target_compile_features(amiga_cpp_headers INTERFACE cxx_std_23)
target_include_directories(amiga_cpp_headers INTERFACE
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/engine/include>
	$<INSTALL_INTERFACE:include>)

if(MSVC)
	# MSVC 14.52+ admite /std:c++23; 14.51 cae a /std:c++latest (cxx_std_23 de CMake
	# ya traduce al dialecto disponible, se anade solo la higiene de conformidad).
	target_compile_options(amiga_cpp_headers INTERFACE
		$<$<COMPILE_LANGUAGE:CXX>:/permissive- /Zc:__cplusplus /utf-8>)
endif()

option(AMIGA_CPP_HEADER_ONLY_BUILD_TESTS "Compila los tests host del subconjunto" OFF)

if(AMIGA_CPP_HEADER_ONLY_BUILD_TESTS)
	enable_testing()
	foreach(_idx RANGE 1 ${_amiga_cpp_test_category_count})
		math(EXPR _i "${_idx} - 1")
		string(JSON _cat GET "${_amiga_cpp_manifest}" test_categories ${_i})
		file(GLOB_RECURSE _tests
			LIST_DIRECTORIES false
			"${CMAKE_CURRENT_SOURCE_DIR}/tests/host/${_cat}/*/src/main.cpp")
		foreach(_src IN LISTS _tests)
			get_filename_component(_test_dir "${_src}" DIRECTORY)
			get_filename_component(_test_dir "${_test_dir}" DIRECTORY)
			get_filename_component(_name "${_test_dir}" NAME)
			set(_target "host_${_name}")
			add_executable(${_target} "${_src}")
			target_link_libraries(${_target} PRIVATE amiga_cpp_headers)
			if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
				target_compile_options(${_target} PRIVATE
					-fconstexpr-ops-limit=2000000000
					-fconstexpr-loop-limit=100000000)
			elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
				target_compile_options(${_target} PRIVATE
					-fconstexpr-steps=2000000000)
			endif()
			add_test(NAME ${_target} COMMAND ${_target})
			set_tests_properties(${_target} PROPERTIES
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
		endforeach()
	endforeach()
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(_install_cmakedir "${CMAKE_INSTALL_LIBDIR}/cmake/AmigaCppHeaders")

foreach(_idx RANGE 1 ${_amiga_cpp_module_count})
	math(EXPR _i "${_idx} - 1")
	string(JSON _module GET "${_amiga_cpp_manifest}" modules ${_i})
	install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/engine/include/${_module}/"
		DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/${_module}"
		FILES_MATCHING PATTERN "*.hpp")
endforeach()

# Dependencias header-only sueltas y modulos condicionales (cpu/m68k se incluye
# desde core solo bajo `__mc68000__`; se instala para no romper builds Amiga).
string(JSON _amiga_cpp_extra_header_count LENGTH "${_amiga_cpp_manifest}" extra_headers)
foreach(_idx RANGE 1 ${_amiga_cpp_extra_header_count})
	math(EXPR _i "${_idx} - 1")
	string(JSON _extra_header GET "${_amiga_cpp_manifest}" extra_headers ${_i})
	get_filename_component(_extra_dir "${_extra_header}" DIRECTORY)
	install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/engine/include/${_extra_header}"
		DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/${_extra_dir}")
endforeach()
string(JSON _amiga_cpp_extra_module_count LENGTH "${_amiga_cpp_manifest}" install_extra_modules)
foreach(_idx RANGE 1 ${_amiga_cpp_extra_module_count})
	math(EXPR _i "${_idx} - 1")
	string(JSON _extra_module GET "${_amiga_cpp_manifest}" install_extra_modules ${_i})
	install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/engine/include/${_extra_module}/"
		DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/${_extra_module}"
		FILES_MATCHING PATTERN "*.hpp")
endforeach()

install(TARGETS amiga_cpp_headers EXPORT AmigaCppHeadersTargets)
install(EXPORT AmigaCppHeadersTargets
	FILE AmigaCppHeadersTargets.cmake
	NAMESPACE AmigaCpp::
	DESTINATION "${_install_cmakedir}")

configure_package_config_file(
	"${CMAKE_CURRENT_SOURCE_DIR}/cmake/amiga_cpp_headersConfig.cmake.in"
	"${CMAKE_CURRENT_BINARY_DIR}/AmigaCppHeadersConfig.cmake"
	INSTALL_DESTINATION "${_install_cmakedir}")
write_basic_package_version_file(
	"${CMAKE_CURRENT_BINARY_DIR}/AmigaCppHeadersConfigVersion.cmake"
	VERSION ${PROJECT_VERSION}
	COMPATIBILITY SameMajorVersion)
install(FILES
	"${CMAKE_CURRENT_BINARY_DIR}/AmigaCppHeadersConfig.cmake"
	"${CMAKE_CURRENT_BINARY_DIR}/AmigaCppHeadersConfigVersion.cmake"
	DESTINATION "${_install_cmakedir}")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/header_only.json"
	DESTINATION "${CMAKE_INSTALL_DATADIR}/amiga_cpp_headers")
install(FILES
	"${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
	DESTINATION "${CMAKE_INSTALL_DATADIR}/amiga_cpp_headers")
