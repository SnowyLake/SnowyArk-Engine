function(snowyark_deploy_sample_assets target)
    add_custom_target(${target}Assets
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/Shaders/Passes"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_PROPERTY:SnowyArkTriangleShader,SNOWYARK_SHADER_OUTPUT>"
            "$<TARGET_PROPERTY:SnowyArkCompositeShader,SNOWYARK_SHADER_OUTPUT>"
            "$<TARGET_PROPERTY:SnowyArkImGuiShader,SNOWYARK_SHADER_OUTPUT>"
            "$<TARGET_FILE_DIR:${target}>/Shaders/Passes"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/Textures"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/Assets/Textures/VikingRoom.png"
            "$<TARGET_FILE_DIR:${target}>/Textures/VikingRoom.png"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/Models"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/Assets/Models/VikingRoom.obj"
            "${PROJECT_SOURCE_DIR}/Assets/Models/VikingRoom.LICENSE.txt"
            "$<TARGET_FILE_DIR:${target}>/Models"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/Licenses/Hazel"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/ThirdParty/Hazel/LICENSE.txt"
            "${PROJECT_SOURCE_DIR}/ThirdParty/Hazel/NOTICE.txt"
            "$<TARGET_FILE_DIR:${target}>/Licenses/Hazel"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/Licenses/ImGui" "$<TARGET_FILE_DIR:${target}>/Licenses/ImGuizmo"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/imgui/copyright"
            "$<TARGET_FILE_DIR:${target}>/Licenses/ImGui/LICENSE.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/imguizmo/copyright"
            "$<TARGET_FILE_DIR:${target}>/Licenses/ImGuizmo/LICENSE.txt"
        DEPENDS SnowyArkCompositeShader SnowyArkTriangleShader SnowyArkImGuiShader
        COMMENT "Deploying sample assets for ${target}"
    )
    add_dependencies(${target} ${target}Assets)
endfunction()
