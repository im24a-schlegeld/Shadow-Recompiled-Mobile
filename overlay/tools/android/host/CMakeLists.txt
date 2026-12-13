cmake_minimum_required(VERSION 3.22)
project(ShadowAndroidHostTools LANGUAGES C CXX)

get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "")
set(ZSTD_BUILD_SHARED OFF CACHE BOOL "")
add_subdirectory("${root}/tools/XShaderRecomp/thirdparty/zstd/build/cmake" zstd)
add_subdirectory("${root}/tools/file_to_c" file_to_c)
