cmake_minimum_required(VERSION 3.15)
project(raytracer_sdl LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---------------------------------------------------------------------------
# Core ray tracing library (SDL-free, embeddable in the game)
# ---------------------------------------------------------------------------
add_library(raytracer STATIC
    src/RayTracer.cpp
    src/Sphere.cpp
    src/ImageIO.cpp
)

# Consumers include either <raytracer/RayTracer.h> or the flat headers.
target_include_directories(raytracer PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include/raytracer
)

# Vendored single-header image decoder (PNG/JPG/...), used only by ImageIO.cpp.
target_include_directories(raytracer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

# Renderer uses std::thread.
find_package(Threads REQUIRED)
target_link_libraries(raytracer PUBLIC Threads::Threads)

# Provide a namespaced alias so the game can do: target_link_libraries(game raytracer::raytracer)
add_library(raytracer::raytracer ALIAS raytracer)

# Compiler checks for memory errors and undefined behavior (used by CI):
#   cmake -S . -B build-asan -DRAYTRACER_SANITIZE=ON
option(RAYTRACER_SANITIZE "Build with address and undefined sanitizers" OFF)
if(RAYTRACER_SANITIZE)
    target_compile_options(raytracer PUBLIC
        -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    target_link_options(raytracer PUBLIC -fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# Headless tools and tests (no SDL needed)
# ---------------------------------------------------------------------------
# Off by default when another project embeds the library with add_subdirectory.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(RAYTRACER_IS_TOP_LEVEL ON)
else()
    set(RAYTRACER_IS_TOP_LEVEL OFF)
endif()
option(RAYTRACER_BUILD_TOOLS "Build render_level" ${RAYTRACER_IS_TOP_LEVEL})
option(RAYTRACER_BUILD_TESTS "Build the tests" ${RAYTRACER_IS_TOP_LEVEL})

# An app that uses the SDL-free game headers (levels, assets, rules).
function(add_game_app name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE raytracer)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/game)
    # Let the app find its assets/ and maps/ regardless of the working dir.
    target_compile_definitions(${name} PRIVATE
        PROJECT_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
    # Some older GCC/Clang need an explicit lib for <filesystem>.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND
       CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
        target_link_libraries(${name} PRIVATE stdc++fs)
    endif()
endfunction()

if(RAYTRACER_BUILD_TOOLS)
    add_game_app(render_level tools/render_level.cpp)
endif()

if(RAYTRACER_BUILD_TESTS)
    enable_testing()
    foreach(name raytracer renderer map game)
        add_game_app(test_${name} tests/test_${name}.cpp)
        add_test(NAME ${name} COMMAND test_${name})
        set_tests_properties(${name} PROPERTIES TIMEOUT 120)
    endforeach()
endif()

# ---------------------------------------------------------------------------
# Optional SDL2 demo / driver (only built when SDL2 is available)
# ---------------------------------------------------------------------------
find_package(SDL2 QUIET)

if(SDL2_FOUND)
    add_executable(raytracer_demo examples/demo_main.cpp)
    target_link_libraries(raytracer_demo PRIVATE raytracer ${SDL2_LIBRARIES})
    target_include_directories(raytracer_demo PRIVATE ${SDL2_INCLUDE_DIRS})
    # Some SDL2 installs export a target instead of variables.
    if(TARGET SDL2::SDL2)
        target_link_libraries(raytracer_demo PRIVATE SDL2::SDL2)
    endif()
    message(STATUS "SDL2 found: building raytracer_demo")

    # Shared setup for the SDL apps (game + editor).
    function(add_sdl_app name)
        add_game_app(${name} ${ARGN})
        target_link_libraries(${name} PRIVATE ${SDL2_LIBRARIES})
        target_include_directories(${name} PRIVATE ${SDL2_INCLUDE_DIRS})
        if(TARGET SDL2::SDL2)
            target_link_libraries(${name} PRIVATE SDL2::SDL2)
        endif()
    endfunction()

    # The ray-traced FPS game (level-select menu + play).
    add_sdl_app(fps_game game/main.cpp)
    message(STATUS "SDL2 found: building fps_game")

    # The level editor / dev view.
    add_sdl_app(level_editor game/editor_main.cpp)
    message(STATUS "SDL2 found: building level_editor")
else()
    message(STATUS "SDL2 not found: skipping SDL apps (core library still builds)")
endif()
