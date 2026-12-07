# vcpkg port for ndsmath (the C++ implementation of ndslive-math).
#
# RELEASE CHECKLIST (see README.md in this directory):
#   1. Bump "version" in vcpkg.json to match the release tag.
#   2. Pin the versioned source commit; switch to "v${VERSION}" after tagging.
#   3. Whenever REF changes, replace SHA512 with the new archive hash. The easiest
#      way: set it to "0", run `vcpkg install ndsmath --overlay-ports=...`, and
#      copy the actual hash vcpkg prints back into this file.

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO ndsev/ndslive-math
    REF "v${VERSION}"
    SHA512 1c887233a226f24dbe763eb0d4952e0df2cf1f6cc17218ccbc3464e7704fb867cfd455fbcd7462d0c3e3bf048490df81ed4a773af41779bbaa89c4126c10d7c3
    HEAD_REF main
)

# The CMake project lives in the cpp/ subdirectory of the repository.
vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}/cpp"
    OPTIONS
        -DNDSMATH_BUILD_TESTS=OFF
        -DNDSMATH_INSTALL=ON
)

vcpkg_cmake_install()

# Move the exported package config to the vcpkg-standard location and drop the
# duplicate debug headers.
vcpkg_cmake_config_fixup(PACKAGE_NAME ndsmath CONFIG_PATH lib/cmake/ndsmath)
vcpkg_copy_pdbs()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/cpp/LICENSE")
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
