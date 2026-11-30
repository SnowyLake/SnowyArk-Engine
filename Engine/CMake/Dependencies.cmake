find_package(EnTT CONFIG REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_package(tinyobjloader CONFIG REQUIRED)
# Header package version. Runtime still needs a 1.4 loader and GPU; see Engine/Docs/getting-started/building.md.
find_package(Vulkan 1.4 REQUIRED)

# WHY: Even with NO_CACHE, find_program accepts a previously cached SDK compiler and skips the vcpkg-only search.
unset(SNOWYARK_SLANGC CACHE)
find_program(SNOWYARK_SLANGC slangc
    PATHS "${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}/tools/shader-slang"
    NO_DEFAULT_PATH NO_CACHE REQUIRED
)
