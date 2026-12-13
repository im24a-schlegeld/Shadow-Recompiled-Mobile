add_subdirectory(${SHADOW_RECOMP_TOOLS_ROOT}/bc_diff)
# Retain XboxUtils for the runtime, without building the legacy CLI/analyzer.
add_subdirectory(${SHADOW_RECOMP_TOOLS_ROOT}/XboxRecomp EXCLUDE_FROM_ALL)
add_subdirectory(${SHADOW_RECOMP_TOOLS_ROOT}/XShaderRecomp)

if(ANDROID)
    add_executable(file_to_c IMPORTED GLOBAL)
    set_target_properties(file_to_c PROPERTIES IMPORTED_LOCATION "${SHADOW_HOST_FILE_TO_C}")
else()
    add_subdirectory(${SHADOW_RECOMP_TOOLS_ROOT}/file_to_c)
endif()
