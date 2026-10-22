file(GLOB_RECURSE testSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)

add_executable(SnowyArkTests ${testSources})
target_include_directories(SnowyArkTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(SnowyArkTests SYSTEM BEFORE PRIVATE "${Vulkan_INCLUDE_DIRS}")

target_link_libraries(
    SnowyArkTests
    PRIVATE
        SnowyArk
        SnowyArkEditorUI
        imgui::imgui
        SnowyArkWarnings
        Vulkan::Vulkan
)

# Backend-only occlusion queries verify depth and sampled colors without adding a query/readback API to GAL.
target_compile_definitions(SnowyArkTests PRIVATE VULKAN_HPP_NO_STRUCT_CONSTRUCTORS VK_USE_PLATFORM_WIN32_KHR)

add_test(NAME SnowyArkTests COMMAND SnowyArkTests)
add_test(NAME SnowyArkLogTests
    COMMAND "${CMAKE_COMMAND}" "-DSNOWYARK_TEST_EXECUTABLE=$<TARGET_FILE:SnowyArkTests>" -P "${CMAKE_CURRENT_SOURCE_DIR}/Core/LogOutput.cmake"
)

snowyark_add_slang_shader(SnowyArkTextureProbeShader
    OUTPUT_NAME "TextureProbe.spv"
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Shaders/TextureProbe.slang"
)

snowyark_add_slang_shader(SnowyArkColorProbeShader
    OUTPUT_NAME "ColorProbe.spv"
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Shaders/ColorProbe.slang"
)

option(SNOWYARK_GPU_TESTS "Run windowed Vulkan regression checks with CTest" OFF)
if(SNOWYARK_GPU_TESTS)
    add_test(NAME SnowyArkGpuTests COMMAND SnowyArkTests --gpu)
    set_tests_properties(SnowyArkGpuTests PROPERTIES LABELS "GPU" TIMEOUT 30 FAIL_REGULAR_EXPRESSION "Vulkan:")
endif()

snowyark_deploy_sample_assets(SnowyArkTests)
add_custom_target(SnowyArkTestAssets
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:SnowyArkTests>/Shaders/Passes"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_PROPERTY:SnowyArkTextureProbeShader,SNOWYARK_SHADER_OUTPUT>"
        "$<TARGET_PROPERTY:SnowyArkColorProbeShader,SNOWYARK_SHADER_OUTPUT>"
        "$<TARGET_FILE_DIR:SnowyArkTests>/Shaders/Passes"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:SnowyArkTests>/Textures"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/Assets/Textures/Checker.png"
        "$<TARGET_FILE_DIR:SnowyArkTests>/Textures/Checker.png"
    DEPENDS SnowyArkTextureProbeShader SnowyArkColorProbeShader
)
add_dependencies(SnowyArkTests SnowyArkTestAssets)
snowyark_deploy_validation(SnowyArkTests)
