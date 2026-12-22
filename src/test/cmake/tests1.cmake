# CMake script for tests1
#
# requires
#   ${7ZIP_EXECUTABLE}
#   ${ARCH}
#   ${CMAKE_GENERATOR_PLATFORM}
#   ${EXE_ARCH}

set(TESTS1_EXE_MANIFEST "${CMAKE_BINARY_DIR}/tests1.exe.manifest")
set(TESTS1_MANIFEST_RC "${CMAKE_BINARY_DIR}/tests1_manifest.rc")

# Create a custom command for tests1.exe.manifest generation
add_custom_command(
  OUTPUT "${TESTS1_EXE_MANIFEST}"
  COMMAND ${CMAKE_COMMAND}
    "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
    -DEXE_NAME=tests1.exe
    "-DEXE_ARCH=${EXE_ARCH}"
    "-DOUTPUT_FILE=${TESTS1_EXE_MANIFEST}"
    -P "${CMAKE_SOURCE_DIR}/src/main/cmake/manifest.cmake"
  COMMAND ${CMAKE_COMMAND} -E touch "${TESTS1_EXE_MANIFEST}"
  DEPENDS
    "${CMAKE_SOURCE_DIR}/src/main/cmake/manifest.cmake"
    "${CMAKE_SOURCE_DIR}/src/main/cmake/manifest.in"
  COMMENT "Generating tests1.exe.manifest"
  VERBATIM
)

add_custom_command(
  OUTPUT "${TESTS1_MANIFEST_RC}"
  COMMAND ${CMAKE_COMMAND}
    "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
    "-DOUTPUT_FILE=${TESTS1_MANIFEST_RC}"
    "-DMANIFEST_FILE=${TESTS1_EXE_MANIFEST}"
    -P "${CMAKE_SOURCE_DIR}/src/main/cmake/manifest_resource.cmake"
  COMMAND ${CMAKE_COMMAND} -E touch "${TESTS1_MANIFEST_RC}"
  DEPENDS
    "${CMAKE_SOURCE_DIR}/src/main/cmake/manifest_resource.cmake"
    "${CMAKE_SOURCE_DIR}/src/main/cmake/manifest_resource.in"
    "${TESTS1_EXE_MANIFEST}"
  COMMENT "Generating tests1_manifest.rc"
  VERBATIM
)

# Create a custom target that depends on the generated file
add_custom_target(generate_tests1_exe_manifest
  DEPENDS
    "${TESTS1_MANIFEST_RC}"
)

# Find GoogleTest's package(required)
find_package(GTest CONFIG REQUIRED)

find_package(miniz-cpp CONFIG REQUIRED)

# Find OpenCppCoverage for coverage test
find_program(OpenCppCoverage_EXECUTABLE OpenCppCoverage
  PATHS
    "$ENV{ProgramFiles}/OpenCppCoverage"
)

if(OpenCppCoverage_EXECUTABLE)
  message(STATUS "Found OpenCppCoverage: ${OpenCppCoverage_EXECUTABLE}")
endif()

find_program(UV_EXECUTABLE
  NAMES uv
  REQUIRED
)

# define precompiled headers
set(TESTS1_PCH_HEADER ${CMAKE_SOURCE_DIR}/src/test/resources/pch.h)

# define header files of tests1
file(GLOB_RECURSE TESTS1_HEADERS
  ${CMAKE_SOURCE_DIR}/src/test/cpp/tests1/*.hpp
  ${CMAKE_SOURCE_DIR}/src/test/cpp/tests1/*.h
  ${CMAKE_SOURCE_DIR}/src/test/cpp/mock/*.hpp
  ${CMAKE_SOURCE_DIR}/src/test/cpp/*.hpp
  ${CMAKE_SOURCE_DIR}/src/test/cpp/*.h
  ${CMAKE_SOURCE_DIR}/src/test/resources/*.hpp
  ${CMAKE_SOURCE_DIR}/src/test/resources/*.h
)

# define source files of tests1
file(GLOB_RECURSE TESTS1_SOURCES
  ${CMAKE_SOURCE_DIR}/src/test/cpp/tests1/*.cpp
  ${CMAKE_SOURCE_DIR}/src/test/cpp/mock/*.cpp
  ${CMAKE_SOURCE_DIR}/src/test/cpp/*.cpp
  ${CMAKE_SOURCE_DIR}/src/test/resources/*.cpp
)

if(MSVC)
  # coverage.cppのみC++17準拠にする
  set_source_files_properties(
    ${CMAKE_SOURCE_DIR}/src/test/resources/coverage.cpp
    PROPERTIES
      COMPILE_FLAGS "/std:c++17"
      SKIP_PRECOMPILE_HEADERS ON
  )
endif(MSVC)

if(MINGW)
  # coverage.cppをリストから削除
  list(REMOVE_ITEM TESTS1_SOURCES ${CMAKE_SOURCE_DIR}/src/test/resources/coverage.cpp)
endif(MINGW)

# define resource files of tests1
set(TESTS1_RESOURCE_SCRIPTS ${CMAKE_SOURCE_DIR}/src/test/resources/tests1/tests1_rc.rc)

set(TEST_RESOURCE_DIR "${CMAKE_SOURCE_DIR}/src/test/resources/tests1/test-plugin")
set(TEST_RESOURCE_ZIP "${CMAKE_BINARY_DIR}/resources.ja-JP.zip")
set(TEST_DLLPLUGIN_DIR "${CMAKE_SOURCE_DIR}/src/test/resources/tests1/test-dllplugin")
set(TEST_DLLPLUGIN_ZIP "${CMAKE_BINARY_DIR}/resources-dllplugin.zip")
set(TEST_OUTLINE_DIR "${CMAKE_SOURCE_DIR}/src/test/resources/tests1/test-outline")
set(TEST_OUTLINE_ZIP "${CMAKE_BINARY_DIR}/outline.zip")
set(TESTS1_RESOURCE_STAGE_DIR "${CMAKE_BINARY_DIR}/tests1_resources")
set(TEST_OUTLINE_STAGE_DIR "${TESTS1_RESOURCE_STAGE_DIR}/outline")

if(MINGW)
  set_property(DIRECTORY APPEND PROPERTY
    ADDITIONAL_CLEAN_FILES "${TESTS1_RESOURCE_STAGE_DIR}"
  )
endif()

file(GLOB_RECURSE TEST_RESOURCE_FILES CONFIGURE_DEPENDS
  "${TEST_RESOURCE_DIR}/*"
)
file(GLOB_RECURSE TEST_DLLPLUGIN_FILES CONFIGURE_DEPENDS
  "${TEST_DLLPLUGIN_DIR}/*"
)
set(TEST_OUTLINE_FILES
  "${TEST_OUTLINE_DIR}/Asm.asm.txt"
  "${TEST_OUTLINE_DIR}/VisualBasic.bas.txt"
  "${TEST_OUTLINE_DIR}/VisualBasic.cls.txt"
  "${TEST_OUTLINE_DIR}/Cobol.cbl.txt"
  "${TEST_OUTLINE_DIR}/Cpp.cpp.txt"
  "${TEST_OUTLINE_DIR}/DosBatch.bat.txt"
  "${TEST_OUTLINE_DIR}/Awk.awk.txt"
  "${TEST_OUTLINE_DIR}/Csv.csv.txt"
  "${TEST_OUTLINE_DIR}/Html.html.txt"
  "${TEST_OUTLINE_DIR}/Java.java.txt"
  "${TEST_OUTLINE_DIR}/Python.py.txt"
  "${TEST_OUTLINE_DIR}/OraclePLSQL.sql.txt"
  "${TEST_OUTLINE_DIR}/Tex.tex.txt"
  "${TEST_OUTLINE_DIR}/Perl.pl.txt"
  "${TEST_OUTLINE_DIR}/Text.txt.txt"
  "${TEST_OUTLINE_DIR}/RuleFile.txt.txt"
  "${TEST_OUTLINE_DIR}/RuleFile.rule.txt"
  "${TEST_OUTLINE_DIR}/RuleFileRegex.txt.txt"
  "${TEST_OUTLINE_DIR}/RuleFileRegex.rule.txt"
  "${TEST_OUTLINE_DIR}/RuleFileRegexReplace.txt.txt"
  "${TEST_OUTLINE_DIR}/RuleFileRegexReplace.rule.txt"
)

if(MINGW)
  # Convert RC files to UTF-8 for MinGW
  convert_rc_files_to_utf8(TESTS1_RESOURCE_SCRIPTS "ja-JP" ${CMAKE_BINARY_DIR})
endif()

# Create a custom command for test_resource_zip generation
add_custom_command(
  OUTPUT "${TEST_RESOURCE_ZIP}"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${TESTS1_RESOURCE_STAGE_DIR}/test-plugin"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${TESTS1_RESOURCE_STAGE_DIR}/test-plugin"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${TEST_RESOURCE_DIR}"
    "${TESTS1_RESOURCE_STAGE_DIR}/test-plugin"
  COMMAND ${CMAKE_COMMAND} -E remove -f "${TEST_RESOURCE_ZIP}"
  COMMAND ${7ZIP_EXECUTABLE}
    u -tzip -r -mcu=on
    "${TEST_RESOURCE_ZIP}"
    "${TESTS1_RESOURCE_STAGE_DIR}/test-plugin"
    > NUL
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${TESTS1_RESOURCE_STAGE_DIR}/test-plugin"
  DEPENDS ${TEST_RESOURCE_FILES}
  COMMENT "Generating resources.ja-JP.zip"
)

add_custom_target(test_resource_zip
  DEPENDS "${TEST_RESOURCE_ZIP}"
)

# Create a custom command for outline.zip generation
add_custom_command(
  OUTPUT "${TEST_OUTLINE_ZIP}"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${TEST_OUTLINE_STAGE_DIR}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${TEST_OUTLINE_STAGE_DIR}"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Asm.asm.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.asm"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/VisualBasic.bas.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.bas"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/VisualBasic.cls.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.cls"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Cobol.cbl.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.cbl"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Cpp.cpp.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.cpp"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/DosBatch.bat.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.bat"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Awk.awk.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.awk"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Csv.csv.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.csv"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Html.html.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.html"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Java.java.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.java"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Python.py.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.py"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/OraclePLSQL.sql.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.sql"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Tex.tex.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.tex"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Perl.pl.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.pl"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/Text.txt.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.txt"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/RuleFile.txt.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.cr1"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/RuleFile.rule.txt"
    "${TEST_OUTLINE_STAGE_DIR}/rule.rule"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/RuleFileRegex.txt.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.cr2"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/RuleFileRegex.rule.txt"
    "${TEST_OUTLINE_STAGE_DIR}/rule_regex.rule"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/RuleFileRegexReplace.txt.txt"
    "${TEST_OUTLINE_STAGE_DIR}/test_source.cr3"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${TEST_OUTLINE_DIR}/RuleFileRegexReplace.rule.txt"
    "${TEST_OUTLINE_STAGE_DIR}/rule_regex_replace.rule"
  COMMAND ${CMAKE_COMMAND} -E remove -f "${TEST_OUTLINE_ZIP}"
  COMMAND ${7ZIP_EXECUTABLE}
    u -tzip -r -mcu=on
    "${TEST_OUTLINE_ZIP}"
    "${TEST_OUTLINE_STAGE_DIR}"
    > NUL
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${TEST_OUTLINE_STAGE_DIR}"
  DEPENDS ${TEST_OUTLINE_FILES}
  COMMENT "Generating outline.zip"
)

add_custom_target(test_outline_zip
  DEPENDS "${TEST_OUTLINE_ZIP}"
)

# Create a custom command for test_dllplugin_zip generation
add_custom_command(
  OUTPUT "${TEST_DLLPLUGIN_ZIP}"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${TESTS1_RESOURCE_STAGE_DIR}/test-dllplugin"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${TESTS1_RESOURCE_STAGE_DIR}/test-dllplugin"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${TEST_DLLPLUGIN_DIR}"
    "${TESTS1_RESOURCE_STAGE_DIR}/test-dllplugin"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${OUTPUT_DIRECTORY}/dll_plugin1.dll"
    "${TESTS1_RESOURCE_STAGE_DIR}/test-dllplugin/dll_plugin1.dll"
  COMMAND ${CMAKE_COMMAND} -E remove -f "${TEST_DLLPLUGIN_ZIP}"
  COMMAND ${7ZIP_EXECUTABLE}
    u -tzip -r -mcu=on
    "${TEST_DLLPLUGIN_ZIP}"
    "${TESTS1_RESOURCE_STAGE_DIR}/test-dllplugin"
    > NUL
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${TESTS1_RESOURCE_STAGE_DIR}/test-dllplugin"
  DEPENDS
    ${TEST_DLLPLUGIN_FILES}
    "${OUTPUT_DIRECTORY}/dll_plugin1.dll"
  COMMENT "Generating resources-dllplugin.zip"
)

add_custom_target(test_dllplugin_zip
  DEPENDS "${TEST_DLLPLUGIN_ZIP}"
)

# define executable
add_executable(tests1
  ${TESTS1_PCH_HEADER}
  ${TESTS1_HEADERS}
  ${TESTS1_SOURCES}
  ${TESTS1_RESOURCE_SCRIPTS}
)

if(MSVC)
  target_link_options(tests1 PRIVATE /MANIFEST:NO)
  set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/test/cpp/tests1/test-csakuraenvironment.cpp"
    "${CMAKE_SOURCE_DIR}/src/test/cpp/tests1/test-grep-cmdline.cpp"
    "${CMAKE_SOURCE_DIR}/src/test/cpp/tests1/test-window.cpp"
    PROPERTIES
      COMPILE_OPTIONS "/bigobj"
  )
endif()

# Enable precompiled headers
target_precompile_headers(tests1 PRIVATE ${TESTS1_PCH_HEADER})

# add definitions for project
target_compile_definitions(tests1
  PRIVATE
    _CONSOLE
    _SILENCE_TR1_NAMESPACE_DEPRECATION_WARNING
)

# add include directories for project
target_include_directories(tests1
  PRIVATE
    ${CMAKE_SOURCE_DIR}/src/test/cpp/tests1
    ${CMAKE_SOURCE_DIR}/src/test/cpp/mock
    ${CMAKE_SOURCE_DIR}/src/test/resources/tests1
    ${CMAKE_SOURCE_DIR}/src/test/cpp
    ${CMAKE_SOURCE_DIR}/src/test/resources
)

# link libraries
target_link_libraries(tests1
  PRIVATE
    sakura_core
    GTest::gtest
    GTest::gmock
    miniz-cpp::miniz-cpp
)

set_target_properties(tests1
  PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIRECTORY}"
    ARCHIVE_OUTPUT_DIRECTORY "${OUTPUT_DIRECTORY}"
)

add_custom_command(TARGET tests1 PRE_LINK
  COMMAND ${CMAKE_COMMAND} -E remove -f $<TARGET_FILE:tests1>
)

target_sources(tests1
  PRIVATE
    "${TESTS1_MANIFEST_RC}"
)

if(MINGW)
  # Add include directories for tests1
  target_include_directories(tests1
    PRIVATE
      "$<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/tests1_ja-JP>"
      "$<BUILD_INTERFACE:${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/cmigemo>"
  )
  target_link_options(tests1
    PRIVATE
      -mconsole
  )
endif(MINGW)

# Add dependencies
add_dependencies(tests1
  sakura
  sakura_lang_en_US
  sakura_lang_zh_CN
  generate_tests1_exe_manifest
  test_resource_zip
  test_outline_zip
  test_dllplugin_zip
  ppa_stub
)
