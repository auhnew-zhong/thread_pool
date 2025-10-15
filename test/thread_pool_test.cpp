#include <gtest/gtest.h>
#include <vector>
#include <future>
#include <chrono>
#include <atomic>
#include "../include/thread_pool.h"

// Test basic functionality
TEST(ThreadPoolTest, BasicFunctionality) {
    tp::ThreadPool pool(4);
    
    // Test that we can submit a task and get a result
    auto future = pool.enqueue([]() { return 42; });
    EXPECT_EQ(future.get(), 42);
}

// Test with multiple tasks
TEST(ThreadPoolTest, MultipleTasks) {
    tp::ThreadPool pool(4);
    std::vector<std::future<int>> results;
    
    // Submit 100 tasks
    for (int i = 0; i < 100; ++i) {
        results.push_back(pool.enqueue([i]() { return i * i; }));
    }
    
    // Verify results
    for (int i = 0; i < 100; ++i) {
        EXPECT_EQ(results[i].get(), i * i);
    }
}

// Test pause/resume functionality
TEST(ThreadPoolTest, PauseResume) {
    tp::ThreadPool pool(4);
    std::atomic<int> counter(0);
    std::vector<std::future<void>> tasks;
    
    // Submit tasks that increment counter
    for (int i = 0; i < 10; ++i) {
        tasks.push_back(pool.enqueue([&counter]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            counter++;
        }));
    }
    
    // Pause the pool
    pool.pause();
    
    // Submit more tasks (these should not start yet)
    for (int i = 0; i < 10; ++i) {
        tasks.push_back(pool.enqueue([&counter]() {
            counter++;
        }));
    }
    
    // Wait a bit to ensure first batch had time to complete
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    
    // Counter should be around 10 (some tasks may have completed before pause)
    int count_after_pause = counter.load();
    
    // Resume the pool
    pool.resume();
    
    // Wait for all tasks to complete
    for (auto& task : tasks) {
        task.get();
    }
    
    // Counter should now be 20
    EXPECT_EQ(counter.load(), 20);
    
    // Verify that count_after_pause was less than 20
    EXPECT_LT(count_after_pause, 20);
}

// Test wait_for_tasks functionality
TEST(ThreadPoolTest, WaitForTasks) {
    tp::ThreadPool pool(4);
    std::atomic<int> counter(0);
    
    // Submit tasks with delays
    for (int i = 0; i < 10; ++i) {
        pool.enqueue([&counter, i]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(i * 10));
            counter++;
        });
    }
    
    // Wait for tasks to complete
    pool.wait_for_tasks();
    
    // All tasks should be done
    EXPECT_EQ(counter.load(), 10);
}

// Test thread count
TEST(ThreadPoolTest, ThreadCount) {
    const size_t thread_count = 6;
    tp::ThreadPool pool(thread_count);
    
    EXPECT_EQ(pool.get_thread_count(), thread_count);
}

int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
} 