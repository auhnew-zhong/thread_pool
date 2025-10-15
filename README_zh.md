# C++ 线程池

一个现代 C++11 线程池实现。

## 特性

- 简单直观的 API
- 支持提交具有任意函数签名和参数的任务
- 为每个任务返回 `std::future` 以异步获取结果
- 能够暂停/恢复线程池
- 等待所有任务完成
- 线程安全

## 要求

- 兼容 C++11 的编译器
- CMake 3.10 或更高版本
- pthread 库

## 构建

```bash
mkdir build
cd build
cmake ..
make
```

## 安装

```bash
make install
```

## 使用方法

### 基本示例

```cpp
#include <thread_pool.h>
#include <iostream>
#include <vector>

int main() {
    // 创建一个具有 4 个工作线程的线程池
    tp::ThreadPool pool(4);
    
    // 提交任务并获取 future
    auto result = pool.enqueue([](int a, int b) {
        return a + b;
    }, 2, 3);
    
    // 获取结果
    std::cout << "结果: " << result.get() << std::endl;
    
    // 提交多个任务
    std::vector<std::future<int>> results;
    
    for (int i = 0; i < 10; ++i) {
        results.push_back(pool.enqueue([i] {
            return i * i;
        }));
    }
    
    // 获取所有结果
    for (auto& r : results) {
        std::cout << r.get() << " ";
    }
    
    return 0;
}
```

### 高级功能

```cpp
// 暂停线程池
pool.pause();

// 恢复线程池
pool.resume();

// 等待所有任务完成
pool.wait_for_tasks();

// 获取待处理任务数量
size_t pending = pool.get_pending_tasks();

// 获取工作线程数量
size_t threads = pool.get_thread_count();
```

## 许可证

本项目采用 MIT 许可证 - 详情请参阅 LICENSE 文件 