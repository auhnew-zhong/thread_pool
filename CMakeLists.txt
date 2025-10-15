cmake_minimum_required(VERSION 3.10)
project(thread_pool VERSION 1.0.0 LANGUAGES CXX)

# 设置安装路径为根目录
set(CMAKE_INSTALL_PREFIX "${CMAKE_SOURCE_DIR}/install")

# Set C++ standard
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Include directories
include_directories(include)

# Library source files
set(SOURCES
    src/thread_pool.cpp
)

# Create library
add_library(thread_pool STATIC ${SOURCES})
target_link_libraries(thread_pool PRIVATE pthread)

# Install targets
install(TARGETS thread_pool
        ARCHIVE DESTINATION lib
        LIBRARY DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)

# Examples
option(BUILD_EXAMPLES "Build example applications" ON)
if(BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# Tests
option(BUILD_TESTS "Build test applications" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()