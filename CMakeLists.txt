cmake_minimum_required(VERSION 3.24)
project(NMN_GrassSystem VERSION 1.0.2 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
option(NMN_BUILD_PLUGIN "Build the SKSE DLL (needs extern/CommonLibSSE-NG and the vcpkg toolchain)" ON)
find_package(ZLIB REQUIRED)

# Placement, terrain and files: no game and no graphics device needed.
add_library(NMN_GrassCore STATIC src/GrassWorld.cpp src/Density.cpp src/SceneTops.cpp src/FarTerrainCache.cpp src/FarSource.cpp src/FarGroundMap.cpp src/PlantFile.cpp src/GrassAreas.cpp)
target_link_libraries(NMN_GrassCore PUBLIC ZLIB::ZLIB)
target_compile_definitions(NMN_GrassCore PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_include_directories(NMN_GrassCore PUBLIC src)
target_compile_options(NMN_GrassCore PRIVATE /W4 /permissive- /EHsc)
add_library(NMN_FarPlacement STATIC src/FarPlacement.cpp)
target_link_libraries(NMN_FarPlacement PUBLIC NMN_GrassCore)
target_compile_options(NMN_FarPlacement PRIVATE /W4 /permissive- /EHsc)

# Everything drawn or computed on the graphics card.
add_library(NMN_GrassGPU STATIC src/GrassPipeline.cpp src/MeshPlantDraw.cpp src/GrassSelection.cpp src/GrassTelemetry.cpp src/GrassPrograms.cpp src/ShaderCache.cpp src/EarlyGrass.cpp src/HeightCapture.cpp src/FarObjectMap.cpp src/FarGround.cpp src/ContactGpu.cpp src/MarksGpu.cpp src/BloodGpu.cpp src/SurfaceAtlas.cpp src/DdsImage.cpp src/TreeCards.cpp src/TreeCrowns.cpp)
target_include_directories(NMN_GrassGPU PUBLIC src)
# The version names the shader cache's folder.
target_compile_definitions(NMN_GrassGPU PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN PRIVATE NMN_GRASS_VERSION="${NMN_GrassSystem_VERSION}")
target_link_libraries(NMN_GrassGPU PUBLIC d3d11 d3dcompiler dxguid bcrypt version)

if(NMN_BUILD_PLUGIN)
  # One DLL for SE, AE and VR.
  set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
  set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
  set(ENABLE_SKYRIM_VR ON CACHE BOOL "" FORCE)
  set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(SKSE_SUPPORT_XBYAK ON CACHE BOOL "" FORCE)
  add_subdirectory(extern/CommonLibSSE-NG CommonLibSSE EXCLUDE_FROM_ALL)
  find_package(spdlog CONFIG REQUIRED)
  add_library(NMN_GrassSystem SHARED src/Plugin.cpp src/MeshPlants.cpp src/PlantTextures.cpp src/DistantTrees.cpp src/GrassEnvironment.cpp src/GrassGround.cpp src/FarRegion.cpp src/SceneCapture.cpp src/FarObjects.cpp src/ContactGather.cpp src/ActorShapes.cpp src/Blasts.cpp src/Landings.cpp src/NearTrees.cpp src/Swings.cpp src/Wounds.cpp src/SunShadow.cpp src/GameFog.cpp src/SettingsMenu.cpp)
  target_compile_options(NMN_GrassSystem PRIVATE /permissive- /Zc:preprocessor /EHsc /bigobj)
  # The version the plugin declares is the project's.
  target_compile_definitions(NMN_GrassSystem PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE
    NMN_PLUGIN_VERSION=${NMN_GrassSystem_VERSION_MAJOR},${NMN_GrassSystem_VERSION_MINOR},${NMN_GrassSystem_VERSION_PATCH},0)
  target_link_libraries(NMN_GrassSystem PRIVATE NMN_GrassCore NMN_GrassGPU NMN_FarPlacement CommonLibSSE spdlog::spdlog
    advapi32 bcrypt dbghelp dxgi ole32 version delayimp)
  # CommonLib links openvr_api.lib for VR; SE and AE have no such DLL, so it must only load on demand.
  target_link_options(NMN_GrassSystem PRIVATE /DELAYLOAD:openvr_api.dll)
endif()

enable_testing()
# Compile the pipeline with draw observation only for the D3D11 checks.
add_executable(NMN_GrassCheck src/GrassPipeline.cpp tools/GrassCheck.cpp tools/SelectionCheck.cpp tools/GroundCheck.cpp tools/FarCacheCheck.cpp tools/FarSourceCheck.cpp tools/CaptureCheck.cpp tools/TreeCardsCheck.cpp tools/OptimizationCheck.cpp)
target_link_libraries(NMN_GrassCheck PRIVATE NMN_GrassCore NMN_GrassGPU NMN_FarPlacement)
target_compile_definitions(NMN_GrassCheck PRIVATE NMN_TEST_OUTPUT="${CMAKE_CURRENT_BINARY_DIR}/NMN_GrassPreview.ppm" NMN_LOOKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/dist/GrassLooks" NMN_PLANTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/dist/Plants")
foreach(part core selection draw plants trees optimized)
    add_test(NAME NMN_GrassCheck_${part} COMMAND NMN_GrassCheck ${part})
endforeach()
