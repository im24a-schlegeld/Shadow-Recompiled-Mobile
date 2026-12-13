if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
    message(FATAL_ERROR "Shadow Recompiled requires the Android arm64-v8a ABI")
endif()

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(SDL_SHARED ON CACHE BOOL "Build the SDLActivity JNI library")
set(SDL_STATIC OFF CACHE BOOL "Disable the redundant static SDL build")
set(MSDF_ATLAS_USE_VCPKG OFF CACHE BOOL "Use the Android FreeType target")

set(SHADOW_ANDROID_CORE_BUILD "${CMAKE_SOURCE_DIR}/out/android-core/build/ShadowRecompLib" CACHE PATH
    "Build directory of the recompiled Android game code")
set(SHADOW_ANDROID_RENDERER_BUILD "${CMAKE_SOURCE_DIR}/out/android-renderer/build/plume" CACHE PATH
    "Build directory of the Android Plume archive")
set(SHADOW_HOST_FILE_TO_C "" CACHE FILEPATH "Native file_to_c executable for this build host")
set(SHADOW_ANDROID_DXC "${CMAKE_SOURCE_DIR}/out/android-deps/dxc-android/lib/libdxcompiler.so"
    CACHE FILEPATH "DXC shared library cross-compiled for Android arm64-v8a")
set(DXC_ROOT "${SHADOW_RECOMP_TOOLS_ROOT}/XShaderRecomp/thirdparty/dxc-bin")
set(DIRECTX_DXC_TOOL "${DXC_ROOT}/bin/x64/dxc.exe" CACHE FILEPATH "Windows x64 DXC for offline shaders")
add_library(Microsoft::DirectXShaderCompiler SHARED IMPORTED GLOBAL)
set_target_properties(Microsoft::DirectXShaderCompiler PROPERTIES
    IMPORTED_LOCATION "${SHADOW_ANDROID_DXC}"
    INTERFACE_INCLUDE_DIRECTORIES "${DXC_ROOT}/inc")

include(FetchContent)
set(FT_DISABLE_ZLIB ON CACHE BOOL "")
set(FT_DISABLE_BZIP2 ON CACHE BOOL "")
set(FT_DISABLE_PNG ON CACHE BOOL "")
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "")
set(FT_DISABLE_BROTLI ON CACHE BOOL "")
FetchContent_Declare(freetype
    GIT_REPOSITORY https://github.com/freetype/freetype.git
    GIT_TAG VER-2-13-3
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(freetype)
add_library(Freetype::Freetype ALIAS freetype)
