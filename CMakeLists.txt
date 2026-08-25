cmake_minimum_required(VERSION 3.20)
project(SmartFS VERSION 0.1.0 LANGUAGES CXX)

# Require C++20 as per the design documents
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Find libfuse3 using pkg-config
find_package(PkgConfig REQUIRED)
pkg_check_modules(FUSE3 REQUIRED IMPORTED_TARGET fuse3)

# Add our source files to an executable target
add_executable(
    smartfs
    src/main.cpp
    src/state.cpp
    src/passthrough.cpp
    src/virtual_registry.cpp
    src/nodes/yd_node.cpp
)
target_include_directories(smartfs PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(smartfs PkgConfig::FUSE3)