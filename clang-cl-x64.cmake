# clang-cl cross-compile toolchain: build Windows x64 binaries from Linux
# using the MSVC ABI. This is the cross route JUCE 8 supports (JUCE 8 removed
# MinGW support — see juce_TargetPlatform.h). Requires:
#   * clang + lld installed (clang-cl, lld-link, llvm-lib, llvm-rc)
#   * an xwin splat of the MSVC CRT + Windows SDK, pointed to by
#     -DXWIN_SPLAT_DIR=<dir> (default below). Get one with:
#         xwin --accept-license --arch x86_64 splat --output <dir>
# Usage:
#   cmake -S . -B build-windows-clang -DCMAKE_TOOLCHAIN_FILE=cmake/clang-cl-x64.cmake -DCMAKE_BUILD_TYPE=Release
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT DEFINED XWIN_SPLAT_DIR)
    set(XWIN_SPLAT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../msvc-splat")
endif()
get_filename_component(XWIN_SPLAT_DIR "${XWIN_SPLAT_DIR}" ABSOLUTE)

set(CMAKE_C_COMPILER   clang-cl)
set(CMAKE_CXX_COMPILER clang-cl)
set(CMAKE_LINKER       lld-link)
set(CMAKE_AR           llvm-lib)
set(CMAKE_RC_COMPILER  llvm-rc)

set(CMAKE_C_FLAGS_INIT   "-vctoolsdir ${XWIN_SPLAT_DIR}/crt -winsdkdir ${XWIN_SPLAT_DIR}/sdk")
set(CMAKE_CXX_FLAGS_INIT "-vctoolsdir ${XWIN_SPLAT_DIR}/crt -winsdkdir ${XWIN_SPLAT_DIR}/sdk")

set(CMAKE_FIND_ROOT_PATH "${XWIN_SPLAT_DIR}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
