cmake_minimum_required(VERSION 3.20)
project(miniz-cpp LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(NOT DEFINED MINIZ_CPP_ROOT)
  message(FATAL_ERROR "MINIZ_CPP_ROOT is required")
endif()

add_library(miniz-cpp INTERFACE)
add_library(miniz-cpp::miniz-cpp ALIAS miniz-cpp)

target_compile_features(miniz-cpp INTERFACE cxx_std_14)

target_include_directories(miniz-cpp
  INTERFACE
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)

install(FILES
  "${MINIZ_CPP_ROOT}/zip_file.hpp"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/miniz-cpp"
)

install(TARGETS miniz-cpp EXPORT miniz-cpp-targets
)

install(EXPORT miniz-cpp-targets
  NAMESPACE miniz-cpp::
  DESTINATION share/miniz-cpp
  FILE miniz-cpp-targets.cmake
)

configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/miniz-cpp-config.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/miniz-cpp-config.cmake"
  INSTALL_DESTINATION share/miniz-cpp
)

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/miniz-cpp-config-version.cmake"
  VERSION 0.13.0
  COMPATIBILITY ExactVersion
)

install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/miniz-cpp-config.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/miniz-cpp-config-version.cmake"
  DESTINATION share/miniz-cpp
)
