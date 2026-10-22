cmake_minimum_required(VERSION 3.24)

if(WIN32 AND CMAKE_GENERATOR MATCHES "^Ninja")
    # Compiler identification does not use CMAKE_CXX_COMPILER_LAUNCHER.
    set(ENV{VSLANG} 1033)
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    list(APPEND VCPKG_MANIFEST_FEATURES validation)
endif()

project(SnowyArk VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

include("${CMAKE_CURRENT_SOURCE_DIR}/CMake/MsvcDependencies.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/CMake/ProjectOptions.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/CMake/Warnings.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/CMake/Dependencies.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/CMake/Shaders.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/CMake/Assets.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/CMake/VulkanValidation.cmake")

add_subdirectory(Source/Runtime)
add_subdirectory(Source/Editor)

if(BUILD_TESTING)
    add_subdirectory(Tests)
endif()
