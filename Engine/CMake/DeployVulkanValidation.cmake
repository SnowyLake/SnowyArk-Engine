if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW)
endif()

set(layer "${LAYER_BIN}/VkLayer_khronos_validation.dll")
set(manifest "${LAYER_BIN}/VkLayer_khronos_validation.json")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM windows+pe)
set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL dumpbin)
file(GET_RUNTIME_DEPENDENCIES
    LIBRARIES "${layer}"
    DIRECTORIES "${LAYER_BIN}"
    RESOLVED_DEPENDENCIES_VAR dependencies
    UNRESOLVED_DEPENDENCIES_VAR unresolved
    PRE_EXCLUDE_REGEXES "api-ms-" "ext-ms-"
    POST_EXCLUDE_REGEXES ".*[/\\\\][Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\\\].*"
)
if(unresolved)
    message(FATAL_ERROR "Unresolved validation layer dependencies: ${unresolved}")
endif()

file(MAKE_DIRECTORY "${DESTINATION}")
foreach(dependency IN LISTS dependencies)
    cmake_path(IS_PREFIX LAYER_BIN "${dependency}" NORMALIZE fromPackage)
    if(NOT fromPackage)
        message(FATAL_ERROR "Validation dependency is outside the vcpkg package directory: ${dependency}")
    endif()
    get_filename_component(fileName "${dependency}" NAME)
    file(COPY_FILE "${dependency}" "${DESTINATION}/${fileName}" ONLY_IF_DIFFERENT)
endforeach()
file(COPY_FILE "${layer}" "${DESTINATION}/VkLayer_khronos_validation.dll" ONLY_IF_DIFFERENT)
file(COPY_FILE "${manifest}" "${DESTINATION}/VkLayer_khronos_validation.json" ONLY_IF_DIFFERENT)
