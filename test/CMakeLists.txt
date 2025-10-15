# Tests CMakeLists.txt

# Find GTest package
find_package(GTest QUIET)

if(NOT GTest_FOUND)
    # 使用本地已下载的googletest
    set(GOOGLETEST_ROOT "$ENV{HOME}/googletest-main")
    
    # 添加子目录
    if(EXISTS ${GOOGLETEST_ROOT})
        message(STATUS "Using local googletest from: ${GOOGLETEST_ROOT}")
        add_subdirectory(${GOOGLETEST_ROOT} ${CMAKE_BINARY_DIR}/googletest-build)
    else()
        message(FATAL_ERROR "Local googletest not found at: ${GOOGLETEST_ROOT}")
    endif()
endif()

# Basic thread pool test
add_executable(thread_pool_test thread_pool_test.cpp)
target_link_libraries(thread_pool_test PRIVATE thread_pool GTest::gtest GTest::gtest_main)

# Add test to CTest
add_test(NAME thread_pool_test COMMAND thread_pool_test)

# Install test
install(TARGETS thread_pool_test
        RUNTIME DESTINATION bin) 