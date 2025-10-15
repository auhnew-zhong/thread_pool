#include <iostream>
#include <vector>
#include <chrono>
#include <string>
#include <future>
#include <thread>
#include <random>
#include <iomanip>
#include "../include/thread_pool.h"

// Simulate a complex task with random duration
std::vector<double> process_data(int task_id, int vector_size) {
    // Random number generator
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<> dis(0.0, 1.0);
    
    // Simulate processing time (between 100-500ms)
    std::uniform_int_distribution<> delay(100, 500);
    std::this_thread::sleep_for(std::chrono::milliseconds(delay(gen)));
    
    // Generate result vector
    std::vector<double> result(vector_size);
    for (int i = 0; i < vector_size; ++i) {
        result[i] = dis(gen);
    }
    
    return result;
}

int main() {
    // Create thread pool with hardware concurrency
    unsigned int num_threads = std::thread::hardware_concurrency();
    std::cout << "Creating thread pool with " << num_threads << " threads\n";
    tp::ThreadPool pool(num_threads);
    
    // Vector to store futures
    std::vector<std::future<std::vector<double>>> results;
    
    const int num_tasks = 20;
    const int vector_size = 1000;
    
    std::cout << "Submitting " << num_tasks << " tasks...\n";
    
    auto start_time = std::chrono::high_resolution_clock::now();
    
    // Submit tasks
    for (int i = 0; i < num_tasks; ++i) {
        results.push_back(
            pool.enqueue(process_data, i, vector_size)
        );
    }
    
    std::cout << "All tasks submitted. Pending tasks: " << pool.get_pending_tasks() << "\n";
    std::cout << "Pausing thread pool...\n";
    
    // Pause the thread pool
    pool.pause();
    std::this_thread::sleep_for(std::chrono::seconds(1));
    
    std::cout << "Resuming thread pool...\n";
    // Resume the thread pool
    pool.resume();
    
    // Process results as they complete
    std::cout << "\nProcessing results:\n";
    for (int i = 0; i < num_tasks; ++i) {
        auto& result = results[i];
        auto data = result.get();
        
        // Calculate average of the result vector
        double sum = 0.0;
        for (const auto& val : data) {
            sum += val;
        }
        double avg = sum / data.size();
        
        std::cout << "Task " << std::setw(2) << i 
                  << " completed with " << data.size() 
                  << " values, average: " << std::fixed << std::setprecision(4) << avg << "\n";
    }
    
    // Wait for all tasks to complete
    pool.wait_for_tasks();
    
    auto end_time = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = end_time - start_time;
    
    std::cout << "\nAll tasks completed in " << elapsed.count() << " seconds\n";
    
    return 0;
} 