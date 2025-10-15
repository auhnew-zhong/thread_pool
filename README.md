# C++ Thread Pool

A modern C++11 thread pool implementation.

## Features

- Simple and intuitive API
- Supports task submission with arbitrary function signatures and arguments
- Returns `std::future` for each task to get results asynchronously
- Ability to pause/resume the thread pool
- Wait for all tasks to complete
- Thread-safe

## Requirements

- C++11 compatible compiler
- CMake 3.10 or higher
- pthread library

## Building

```bash
mkdir build
cd build
cmake ..
make
```

## Installation

```bash
make install
```

## Usage

### Basic Example

```cpp
#include <thread_pool.h>
#include <iostream>
#include <vector>

int main() {
    // Create a thread pool with 4 worker threads
    tp::ThreadPool pool(4);
    
    // Submit a task and get future
    auto result = pool.enqueue([](int a, int b) {
        return a + b;
    }, 2, 3);
    
    // Get the result
    std::cout << "Result: " << result.get() << std::endl;
    
    // Submit multiple tasks
    std::vector<std::future<int>> results;
    
    for (int i = 0; i < 10; ++i) {
        results.push_back(pool.enqueue([i] {
            return i * i;
        }));
    }
    
    // Get all results
    for (auto& r : results) {
        std::cout << r.get() << " ";
    }
    
    return 0;
}
```

### Advanced Features

```cpp
// Pause the thread pool
pool.pause();

// Resume the thread pool
pool.resume();

// Wait for all tasks to complete
pool.wait_for_tasks();

// Get number of pending tasks
size_t pending = pool.get_pending_tasks();

// Get number of worker threads
size_t threads = pool.get_thread_count();
```

## License

This project is licensed under the MIT License - see the LICENSE file for details. 