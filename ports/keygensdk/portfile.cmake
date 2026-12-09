# Build KeygenSDK from the upstream GitHub repository as a vcpkg port.
#
# SHA512 of the v1.1.0 archive:
# https://github.com/zou-haisheng/KeygenSDK/archive/refs/tags/v1.1.0.tar.gz
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO zou-haisheng/KeygenSDK
    REF v1.1.0
    SHA512 e033f7109bd008212691f4e63e6f59472d3d0d5e32b94f2029dc90cff5e8128dfef113542020e2a90368e5aacd60da23538da4357a957aa7ebb93c3314683c2b
    HEAD_REF master
)

# Respect the triplet's static/dynamic choice.
if(VCPKG_LIBRARY_LINKAGE STREQUAL "dynamic")
    set(KEYGENSDK_BUILD_SHARED ON)
else()
    set(KEYGENSDK_BUILD_SHARED OFF)
endif()

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DKEYGENSDK_BUILD_TESTS=OFF
        -DKEYGENSDK_BUILD_EXAMPLE=OFF
        -DKEYGENSDK_BUILD_SHARED=${KEYGENSDK_BUILD_SHARED}
)

vcpkg_cmake_install()

# Move the CMake package config from lib/cmake/KeygenSDK to share/KeygenSDK
# so that `find_package(KeygenSDK CONFIG REQUIRED)` works from the vcpkg tree.
vcpkg_cmake_config_fixup(
    CONFIG_PATH lib/cmake/KeygenSDK
    PACKAGE_NAME KeygenSDK
)

# Keep only one copy of headers/docs (Debug and Release installs overlap).
file(REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
    "${CURRENT_PACKAGES_DIR}/debug/share"
)

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
