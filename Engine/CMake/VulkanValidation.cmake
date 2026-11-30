function(snowyark_deploy_validation targetName)
    if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        return()
    endif()

    # WHY: GPU tests fail on any validation warning, including the debug layer's warning about its own build. Deploy the optimized layer even for Develop.
    set(layerBin "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin")
    get_filename_component(msvcBin "${CMAKE_LINKER}" DIRECTORY)
    find_program(SNOWYARK_DUMPBIN dumpbin PATHS "${msvcBin}" NO_DEFAULT_PATH REQUIRED)
    add_custom_target("${targetName}Validation"
        COMMAND "${CMAKE_COMMAND}"
            "-DLAYER_BIN=${layerBin}"
            "-DDESTINATION=$<TARGET_FILE_DIR:${targetName}>/VulkanLayers"
            "-DCMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND=${SNOWYARK_DUMPBIN}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/DeployVulkanValidation.cmake"
        COMMENT "Deploying project-local Vulkan validation for ${targetName}"
        VERBATIM
    )
    add_dependencies("${targetName}" "${targetName}Validation")
endfunction()
