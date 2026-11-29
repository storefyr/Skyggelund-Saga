# ============================================================================
#  Skyggelund Saga — synergi-node (proof-of-concept for rolle-synergi)
#
#  Native build (kræver libsdl2-dev + pkg-config):
#    cmake -S synergi-node -B build && cmake --build build
#    ./build/synergi_node --selftest
#
#  Cross til aarch64 (Jolla Phone 2026) — samme tilgang som Fastgrundr:
#    cmake -S synergi-node -B build-aarch64 \
#      -DCMAKE_TOOLCHAIN_FILE=<fastgrundr>/cmake/aarch64-cross.toolchain.cmake
# ============================================================================
cmake_minimum_required(VERSION 3.16)
project(synergi_node LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

add_executable(synergi_node main.cpp)
target_link_libraries(synergi_node PRIVATE PkgConfig::SDL2)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(synergi_node PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Installation (bruges af RPM-spec'ens %install)
install(TARGETS synergi_node RUNTIME DESTINATION bin)
