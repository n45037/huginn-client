# Huginn Client — the native, TeamSpeak-style desktop client for the Huginn network.
# Copyright (C) 2026 Artemii Fedotov (n45037)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published
# by the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_find_acquire_program(PYTHON3)

# The pinned pffft port fetches from bitbucket.org/jpommier/pffft, whose
# workspace was deactivated in December 2026 (HTTP 410). This overlay serves
# the copy of pffft that WebRTC itself builds: the Chromium third_party tree at
# the revision pinned by the webrtc port. Gitiles archive tarballs are
# regenerated per request, so the stable raw-blob endpoints are downloaded and
# decoded by name. Remove this overlay once the vcpkg port is fixed upstream.
set(PFFFT_CHROMIUM_REVISION "7048751cc7450f6e937418379d2a95551973625f")
set(PFFFT_BASE_URL "https://chromium.googlesource.com/chromium/src/third_party/+/${PFFFT_CHROMIUM_REVISION}/pffft")

vcpkg_download_distfile(
    PFFFT_C_B64
    URLS "${PFFFT_BASE_URL}/src/pffft.c?format=TEXT"
    FILENAME "chromium-pffft-${PFFFT_CHROMIUM_REVISION}-pffft.c.b64"
    SHA512 37b8b21efe8854f40f5b48f1ff9470114dfb79e6cfa6c72bffd77ce04c01a8b7a4a88699195923f61d5f107ecf339ff71a0832d9075e3f41863a159718262680
)

vcpkg_download_distfile(
    PFFFT_H_B64
    URLS "${PFFFT_BASE_URL}/src/pffft.h?format=TEXT"
    FILENAME "chromium-pffft-${PFFFT_CHROMIUM_REVISION}-pffft.h.b64"
    SHA512 31ff7efa5b32f7d6997c49492cfc135c887e0ab6e40a2518e87a22c57d7d947ee422ad95ac66ea1409dbaf00e39ad908201395db070490cfa3a16c3e11999a18
)

vcpkg_download_distfile(
    PFFFT_LICENSE_B64
    URLS "${PFFFT_BASE_URL}/LICENSE?format=TEXT"
    FILENAME "chromium-pffft-${PFFFT_CHROMIUM_REVISION}-LICENSE.b64"
    SHA512 6432d5b5939df176923095dddbb6d2a9e8f84c29623f680437f9108371c63fbf235395d5ab7c2a8da1e2a36e7cc46c4d16999ef59c38091dba2bd2d34bbc916c
)

set(SOURCE_PATH "${CURRENT_BUILDTREES_DIR}/src/pffft")
file(MAKE_DIRECTORY "${SOURCE_PATH}/src")

vcpkg_execute_required_process(
    COMMAND "${PYTHON3}" "${CMAKE_CURRENT_LIST_DIR}/decode.py"
        "${PFFFT_C_B64}" "${SOURCE_PATH}/src/pffft.c"
        "${PFFFT_H_B64}" "${SOURCE_PATH}/src/pffft.h"
        "${PFFFT_LICENSE_B64}" "${SOURCE_PATH}/LICENSE"
    WORKING_DIRECTORY "${CURRENT_BUILDTREES_DIR}"
    LOGNAME decode-pffft
)

file(COPY "${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt" DESTINATION "${SOURCE_PATH}")

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS_DEBUG
        -DDISABLE_INSTALL_HEADERS=ON
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup()

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
