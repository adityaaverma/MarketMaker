cmake_minimum_required(VERSION 3.20)
project(engine CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Writes build/compile_commands.json so the editor sees the real flags/includes.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Sanitizers apply to everything, including GoogleTest, so the whole test
# binary is instrumented the same way.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
    add_compile_options(-O3)
endif()

# Warnings are attached to our own targets only. Applied globally, -Werror
# would also hit GoogleTest's sources, which we do not control.
set(ENGINE_WARNINGS -Wall -Wextra -Wpedantic -Werror)

# The engine is header-only for now, so it is an INTERFACE library: it has no
# sources of its own, it only hands its include path to whoever links it.
add_library(engine INTERFACE)
target_include_directories(engine INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

# TODO (Phase 1): add_executable for apps/replay_main.cpp, validate_main.cpp,
# sample_main.cpp once they have a main(); add_subdirectory(bench) wired to
# Google Benchmark.

enable_testing()
add_subdirectory(tests)
