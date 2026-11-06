function(snowyark_add_slang_shader targetName)
    cmake_parse_arguments(SHADER "" "OUTPUT_NAME" "SOURCES;ENTRY_POINTS" ${ARGN})
    if(NOT SHADER_OUTPUT_NAME)
        set(SHADER_OUTPUT_NAME "${targetName}.spv")
    endif()
    if(NOT SHADER_ENTRY_POINTS)
        set(SHADER_ENTRY_POINTS MainVertex MainFragment)
    endif()
    set(entryArgs)
    foreach(entryPoint IN LISTS SHADER_ENTRY_POINTS)
        list(APPEND entryArgs -entry "${entryPoint}")
    endforeach()

    set(outputDir "${CMAKE_CURRENT_BINARY_DIR}/Shaders/Passes")
    set(outputFile "${outputDir}/${SHADER_OUTPUT_NAME}")

    add_custom_command(
        OUTPUT "${outputFile}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${outputDir}"
        COMMAND "${SNOWYARK_SLANGC}"
            ${SHADER_SOURCES}
            -target spirv
            -profile spirv_1_4
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            ${entryArgs}
            -o "${outputFile}"
        DEPENDS ${SHADER_SOURCES} "${SNOWYARK_SLANGC}"
        COMMENT "Compiling Slang shader ${SHADER_OUTPUT_NAME}"
        VERBATIM
    )

    add_custom_target("${targetName}" DEPENDS "${outputFile}")
    set_property(TARGET "${targetName}" PROPERTY SNOWYARK_SHADER_OUTPUT "${outputFile}")
endfunction()
