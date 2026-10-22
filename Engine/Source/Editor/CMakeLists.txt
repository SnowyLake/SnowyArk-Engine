find_package(imgui CONFIG REQUIRED GLOBAL)

file(GLOB_RECURSE editorUISources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/*.h"
    "${PROJECT_SOURCE_DIR}/Source/Runtime/GAL/Vulkan/UI/*.cpp"
    "${PROJECT_SOURCE_DIR}/Source/Runtime/GAL/Vulkan/UI/*.h"
    "${PROJECT_SOURCE_DIR}/Source/Runtime/Platform/Windows/UI/*.cpp"
    "${PROJECT_SOURCE_DIR}/Source/Runtime/Platform/Windows/UI/*.h"
)
if(NOT WIN32)
    list(FILTER editorUISources EXCLUDE REGEX "/Platform/Windows/")
endif()

add_library(SnowyArkEditorUI STATIC ${editorUISources})
target_link_libraries(SnowyArkEditorUI PUBLIC SnowyArk PRIVATE imgui::imgui glfw Vulkan::Vulkan SnowyArkWarnings)
target_include_directories(SnowyArkEditorUI SYSTEM BEFORE PRIVATE "${Vulkan_INCLUDE_DIRS}")
target_compile_definitions(SnowyArkEditorUI PRIVATE VULKAN_HPP_NO_STRUCT_CONSTRUCTORS VK_USE_PLATFORM_WIN32_KHR GLFW_INCLUDE_NONE)

file(GLOB_RECURSE editorSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)
list(FILTER editorSources EXCLUDE REGEX "/Editor/UI/")

add_executable(SnowyArkEditor ${editorSources})

target_link_libraries(
    SnowyArkEditor
    PRIVATE
        SnowyArkEditorUI
        SnowyArkWarnings
)

snowyark_add_slang_shader(SnowyArkTriangleShader
    OUTPUT_NAME Triangle.spv
    SOURCES "${PROJECT_SOURCE_DIR}/Assets/Shaders/Passes/Triangle.slang"
)
snowyark_add_slang_shader(SnowyArkCompositeShader
    OUTPUT_NAME Composite.spv
    SOURCES "${PROJECT_SOURCE_DIR}/Assets/Shaders/Passes/Composite.slang"
)
add_custom_target(SnowyArkEditorAssets
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:SnowyArkEditor>/Shaders/Passes"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_PROPERTY:SnowyArkTriangleShader,SNOWYARK_SHADER_OUTPUT>"
        "$<TARGET_FILE_DIR:SnowyArkEditor>/Shaders/Passes/Triangle.spv"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_PROPERTY:SnowyArkCompositeShader,SNOWYARK_SHADER_OUTPUT>"
        "$<TARGET_FILE_DIR:SnowyArkEditor>/Shaders/Passes/Composite.spv"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:SnowyArkEditor>/Textures"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/Assets/Textures/Checker.png"
        "$<TARGET_FILE_DIR:SnowyArkEditor>/Textures/Checker.png"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/Assets/Textures/VikingRoom.png"
        "$<TARGET_FILE_DIR:SnowyArkEditor>/Textures/VikingRoom.png"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:SnowyArkEditor>/Models"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/Assets/Models/VikingRoom.obj"
        "${PROJECT_SOURCE_DIR}/Assets/Models/VikingRoom.LICENSE.txt"
        "$<TARGET_FILE_DIR:SnowyArkEditor>/Models"
    DEPENDS SnowyArkCompositeShader SnowyArkTriangleShader
    COMMENT "Copying shaders, textures and models next to SnowyArkEditor"
)
add_dependencies(SnowyArkEditor SnowyArkEditorAssets)
snowyark_deploy_validation(SnowyArkEditor)
