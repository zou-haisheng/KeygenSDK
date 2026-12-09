# Build KeygenSDK from the upstream GitHub repository as a vcpkg port.
#
# SHA512 of the v1.1.0 archive:
# https://github.com/zou-haisheng/KeygenSDK/archive/refs/tags/v1.1.0.tar.gz
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO zou-haisheng/KeygenSDK
    REF v1.1.0
    SHA512 832c854b9657e3c75ad139c23c651fbf5ba794a28d533bda127bd4fddb50124d608276cd2f62ef2f9c654dcb1510d9a2d4f13d97cf3289e837352499ce728b8a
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
