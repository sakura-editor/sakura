get_filename_component(REPO_ROOT "${CURRENT_PORT_DIR}/../../../.." ABSOLUTE)
set(MINIZ_CPP_ROOT "${REPO_ROOT}/externals/miniz-cpp")

if(NOT EXISTS "${MINIZ_CPP_ROOT}/zip_file.hpp")
  message(FATAL_ERROR "miniz-cpp source not found: ${MINIZ_CPP_ROOT}")
endif()

set(VCPKG_BUILD_TYPE release)

vcpkg_cmake_configure(
  SOURCE_PATH "${CURRENT_PORT_DIR}"
  OPTIONS
    "-DMINIZ_CPP_ROOT=${MINIZ_CPP_ROOT}"
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH share/miniz-cpp)

configure_file("${CMAKE_CURRENT_LIST_DIR}/usage" "${CURRENT_PACKAGES_DIR}/share/${PORT}/usage" COPYONLY)

file(INSTALL
  "${MINIZ_CPP_ROOT}/LICENSE.md"
  DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}"
  RENAME copyright
)
