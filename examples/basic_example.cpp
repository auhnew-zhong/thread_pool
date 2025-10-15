#include <iostream>
#include <vector>
#include <chrono>
#include <string>
#include <future>
#include <thread>
#include "../include/thread_pool.h"

// Function to simulate work
int fibonacci(int n) {
    if (n < 2) return n;
    return fibonacci(n-1) + fibonacci(n-2);
}

int main() {
    // Create thread pool with 4 worker threads
    tp::ThreadPool pool(4);
    
    // Prepare a vector to hold futures
    std::vector<std::future<int>> results;

    std::cout << "Submitting tasks to thread pool...\n";
    
    // Submit tasks to the thread pool
    for (int i = 25; i < 35; ++i) {
        auto task = pool.enqueue([i] {
            std::cout << "Calculating fibonacci(" << i << ") on thread " 
                      << std::this_thread::get_id() << "\n";
            auto start = std::chrono::high_resolution_clock::now();
            int result = fibonacci(i);
            auto end = std::chrono::high_resolution_clock::now();
            std::chrono::duration<double, std::milli> elapsed = end - start;
            std::cout << "fibonacci(" << i << ") = " << result 
                      << " (took " << elapsed.count() << " ms)\n";
            return result;
        });
        results.push_back(std::move(task));
    }
    
    std::cout << "All tasks submitted. Waiting for results...\n";
    
    // Get results from all the tasks
    for (auto& result : results) {
        std::cout << "Result: " << result.get() << "\n";
    }
    
    std::cout << "All tasks completed.\n";
    
    return 0;
} 