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
    REF 5d6b7a7831fd9cdde1e68ac558dbbe9348003641
    SHA512 d39f1a0ed90336eee2bcacf333c9411636652fb8f641b4261cfa55ff782cbec3294b6793536110e489b0e1c1876e99d706b1fb2e35e8d30eb0c87b5d14b6da80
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
