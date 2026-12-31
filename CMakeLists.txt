cmake_minimum_required(VERSION 3.24)
project(WILDLENS LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set(TP ${CMAKE_SOURCE_DIR}/third_party)

# ---- third-party (vendored, pinned; see third_party/ and assets/manifest.csv) ----
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/glfw EXCLUDE_FROM_ALL)
set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/meshoptimizer EXCLUDE_FROM_ALL)

add_library(glad STATIC ${TP}/glad/src/gl.c)
target_include_directories(glad PUBLIC ${TP}/glad/include)

add_library(imgui STATIC
  ${TP}/imgui/imgui.cpp ${TP}/imgui/imgui_draw.cpp ${TP}/imgui/imgui_tables.cpp ${TP}/imgui/imgui_widgets.cpp
  ${TP}/imgui/backends/imgui_impl_glfw.cpp ${TP}/imgui/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${TP}/imgui ${TP}/imgui/backends)
target_link_libraries(imgui PUBLIC glfw)

add_library(wl_common INTERFACE)
target_include_directories(wl_common INTERFACE src ${TP}/glm ${TP}/stb ${TP}/cgltf ${TP}/miniaudio)
target_compile_definitions(wl_common INTERFACE GLFW_INCLUDE_NONE GLM_ENABLE_EXPERIMENTAL GLM_FORCE_DEPTH_ZERO_TO_ONE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
if(MSVC)
  target_compile_options(wl_common INTERFACE /W3 /MP /utf-8 /permissive- /Zc:__cplusplus)
endif()

# ---- asset cooker (offline tool; run through `wl_cook assets_src assets`) ----
add_executable(wl_cook tools/cook/cook_main.cpp)
target_link_libraries(wl_cook PRIVATE wl_common meshoptimizer)
option(WL_TOOLS_ONLY "Build only the asset cooker" OFF)
if(WL_TOOLS_ONLY)
  return()
endif()

# ---- pure logic library: optics, exposure, scoring, behaviour, navigation, controls (no GL; unit-tested) ----
add_library(wl_logic STATIC
  src/core/bindings.cpp
  src/engine/assets/manifest.cpp
  src/engine/rng_scatter.cpp
  src/player/navigation/mapview.cpp
  src/player/navigation/pathfind.cpp
  src/player/navigation/nearby.cpp
  src/camera/optics/optics.cpp
  src/camera/rig/camera_rig.cpp
  src/camera/photography/evaluate.cpp
  src/camera/photography/png_meta.cpp
  src/wildlife/shared/perception.cpp
  src/wildlife/shared/behaviour.cpp
  src/environment/reserve.cpp
  src/environment/weather/environment.cpp
  src/audio/spatial.cpp
  src/audio/calls.cpp
  src/ui/controls/controls.cpp)
target_link_libraries(wl_logic PUBLIC wl_common)

# The mixer (miniaudio's device layer plus the DSP): a library of its own so the tests can run the real mixer without a sound card.
add_library(wl_audio STATIC src/audio/audio.cpp)
target_link_libraries(wl_audio PUBLIC wl_logic)

add_executable(wl_tests tests/tests.cpp)
target_link_libraries(wl_tests PRIVATE wl_logic wl_audio)
enable_testing()
add_test(NAME logic COMMAND wl_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# ---- the game ----
add_executable(wildlens
  src/main.cpp
  src/core/platform.cpp
  src/engine/assets/assets.cpp
  src/engine/game.cpp
  src/wildlife/shared/animation.cpp
  src/wildlife/shared/wildlife.cpp
  src/environment/world.cpp
  src/environment/terrain/terrain_gen.cpp
  src/environment/terrain/terrain_render.cpp
  src/environment/vegetation/vegetation.cpp
  src/environment/sky/sky.cpp
  src/rendering/gl.cpp
  src/rendering/renderer/renderer.cpp
  src/rendering/post_processing/post.cpp
  src/camera/photography/capture.cpp
  src/camera/photography/stb_write_decl.cpp
  src/ui/hud/hud.cpp
  src/ui/navigation/nav_ui.cpp
  src/ui/controls/controls_ui.cpp)
target_link_libraries(wildlens PRIVATE wl_logic wl_audio glad glfw imgui)
if(MSVC)
  # Keep symbols in optimised builds so the crash handler can print a readable stack.
  target_compile_options(wildlens PRIVATE $<$<CONFIG:Release>:/Zi>)
  target_link_options(wildlens PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF>)
endif()
target_compile_definitions(wildlens PRIVATE WL_ROOT="${CMAKE_SOURCE_DIR}")
# A windowed program: no console window opens beside the game (a click in that console used to pause the game through Windows
# QuickEdit). main() stays the entry point; start-up errors are shown in a message box and written to wildlens.log.
if(WIN32)
  set_target_properties(wildlens PROPERTIES WIN32_EXECUTABLE TRUE)
  if(MSVC)
    target_link_options(wildlens PRIVATE /ENTRY:mainCRTStartup)
  endif()
endif()
if(MSVC)
  set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT wildlens)
endif()
