/**
 * @file thread_pool.h
 * @brief 高性能线程池库的头文件
 * @details 该文件定义了一个功能完整的线程池类ThreadPool，提供了以下核心功能：
 *          - 可配置的工作线程数量
 *          - 线程安全的任务队列管理
 *          - 支持任意函数签名的任务提交
 *          - 异步任务执行和结果获取
 *          - 线程池的暂停/恢复控制
 *          - 优雅的资源管理和清理
 *          
 * @example 基本使用示例：
 * @code
 * #include "thread_pool.h"
 * 
 * // 创建包含4个工作线程的线程池
 * tp::ThreadPool pool(4);
 * 
 * // 提交一个简单任务
 * auto result = pool.enqueue([](int x) { return x * x; }, 42);
 * 
 * // 获取结果
 * std::cout << "Result: " << result.get() << std::endl;  // 输出: Result: 1764
 * @endcode
 * 
 * @note 线程安全性：
 *       - 所有公共接口都是线程安全的
 *       - 可以从多个线程同时提交任务
 *       - 内部使用互斥锁和条件变量保证同步
 * 
 * @warning 注意事项：
 *          - 析构时会等待所有任务完成，可能会阻塞
 *          - 不要在任务中直接或间接地销毁线程池对象
 *          - 建议根据CPU核心数设置合适的线程数量
 * 
 * @author ThreadPool Library
 * @version 1.0
 * @date 2024
 */

#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <vector>        // std::vector - 存储工作线程
#include <queue>         // std::queue - 任务队列
#include <memory>        // std::shared_ptr, std::make_shared - 智能指针管理
#include <thread>        // std::thread - 线程支持
#include <mutex>         // std::mutex, std::unique_lock - 互斥锁
#include <condition_variable>  // std::condition_variable - 条件变量
#include <future>        // std::future, std::packaged_task - 异步结果处理
#include <functional>    // std::function, std::bind - 函数对象
#include <stdexcept>     // std::runtime_error - 异常处理
#include <atomic>        // std::atomic - 原子操作

namespace tp {

/**
 * @class ThreadPool
 * @brief 高性能线程池实现
 * @details ThreadPool类提供了一个完整的线程池解决方案，具有以下特性：
 * 
 * **核心功能：**
 * - 预创建固定数量的工作线程，避免频繁创建/销毁线程的开销
 * - 线程安全的任务队列，支持多生产者多消费者模式
 * - 支持任意可调用对象（函数、lambda、函数对象等）
 * - 通过std::future获取异步执行结果
 * 
 * **高级功能：**
 * - 暂停/恢复功能：可以动态控制线程池的执行状态
 * - 任务监控：实时查询待处理任务数量和活跃任务数量
 * - 优雅关闭：析构时等待所有任务完成再退出
 * 
 * **性能特性：**
 * - 使用原子变量减少锁竞争
 * - 条件变量实现高效的线程同步
 * - 移动语义优化任务传递性能
 * 
 * **线程安全保证：**
 * - 所有公共接口都是线程安全的
 * - 内部使用互斥锁保护共享数据
 * - 支持多线程并发提交任务
 */
class ThreadPool {
public:
    /**
     * @brief 构造一个新的线程池
     * @param threads 要创建的工作线程数量
     * @details 构造函数会立即创建指定数量的工作线程，这些线程会一直运行
     *          直到线程池被销毁。建议根据以下原则设置线程数量：
     *          - CPU密集型任务：线程数 = CPU核心数
     *          - I/O密集型任务：线程数 = CPU核心数 * 2
     *          - 混合型任务：根据实际测试调整
     * 
     * @throws std::bad_alloc 如果内存不足无法创建线程
     * @throws std::system_error 如果系统无法创建线程
     * 
     * @note 线程创建是在构造函数中同步进行的，构造完成后线程池即可使用
     */
    explicit ThreadPool(size_t threads);

    /**
     * @brief 向线程池提交一个任务
     * @tparam F 可调用对象类型（函数、lambda、函数对象等）
     * @tparam Args 参数类型包
     * @param f 要执行的可调用对象
     * @param args 传递给可调用对象的参数
     * @return std::future<return_type> 用于获取任务执行结果的future对象
     * 
     * @details 该函数是线程池的核心接口，支持提交任何可调用对象：
     *          - 普通函数
     *          - 成员函数（需要绑定对象）
     *          - lambda表达式
     *          - 函数对象
     *          - std::function对象
     * 
     * @example 使用示例：
     * @code
     * ThreadPool pool(4);
     * 
     * // 提交lambda表达式
     * auto future1 = pool.enqueue([](int x) { return x * 2; }, 21);
     * 
     * // 提交普通函数
     * auto future2 = pool.enqueue(std::sqrt, 16.0);
     * 
     * // 提交成员函数
     * std::string str = "hello";
     * auto future3 = pool.enqueue(&std::string::size, &str);
     * 
     * // 获取结果
     * std::cout << future1.get() << std::endl;  // 42
     * std::cout << future2.get() << std::endl;  // 4.0
     * std::cout << future3.get() << std::endl;  // 5
     * @endcode
     * 
     * @throws std::runtime_error 如果线程池已经停止
     * 
     * @note 线程安全：可以从多个线程同时调用此函数
     * @note 性能：使用完美转发和移动语义优化参数传递
     */
    template<class F, class... Args>
    auto enqueue(F&& f, Args&&... args) 
        -> std::future<typename std::result_of<F(Args...)>::type>;

    /**
     * @brief 获取队列中等待执行的任务数量
     * @return size_t 当前队列中的任务数量
     * @details 返回当前时刻任务队列中等待执行的任务数量。由于多线程环境的
     *          并发性，返回值可能在函数返回后立即发生变化。
     * 
     * @note 线程安全：使用互斥锁保护，可以安全地从任何线程调用
     * @note 性能：该操作的时间复杂度为O(1)
     */
    size_t get_pending_tasks() const;

    /**
     * @brief 获取线程池中的工作线程数量
     * @return size_t 工作线程的数量
     * @details 返回在构造函数中创建的工作线程数量，该值在线程池的
     *          整个生命周期内保持不变。
     * 
     * @note 该函数不需要加锁，因为线程数量是不可变的
     */
    size_t get_thread_count() const;

    /**
     * @brief 暂停线程池的任务执行
     * @details 设置暂停标志，暂停后的行为：
     *          - 正在执行的任务会继续完成
     *          - 工作线程不会从队列中取出新任务
     *          - 新提交的任务仍会被添加到队列中
     *          - 可以通过resume()恢复执行
     * 
     * @note 暂停操作是异步的，不会等待当前任务完成
     * @note 线程安全：可以从任何线程调用
     * 
     * @see resume() 恢复线程池执行
     */
    void pause();

    /**
     * @brief 恢复线程池的任务执行
     * @details 清除暂停标志并唤醒所有等待的工作线程，恢复后：
     *          - 工作线程重新开始从队列中取出任务执行
     *          - 队列中的任务会被立即处理
     * 
     * @note 如果线程池没有暂停，调用此函数无副作用
     * @note 线程安全：可以从任何线程调用
     * 
     * @see pause() 暂停线程池执行
     */
    void resume();

    /**
     * @brief 等待所有任务完成
     * @details 阻塞调用线程，直到满足以下所有条件：
     *          1. 任务队列为空（没有等待执行的任务）
     *          2. 没有正在执行的任务（active_tasks == 0）
     * 
     * @warning 注意事项：
     *          - 如果线程池处于暂停状态，此函数可能无限等待
     *          - 如果在等待期间有新任务被提交，等待会继续
     *          - 不要在任务内部调用此函数，可能导致死锁
     * 
     * @note 线程安全：可以从多个线程同时调用
     * @note 实现：使用条件变量实现高效等待
     */
    void wait_for_tasks();

    /**
     * @brief 销毁线程池
     * @details 执行优雅的关闭流程：
     *          1. 设置停止标志，阻止新任务提交
     *          2. 唤醒所有工作线程检查停止条件
     *          3. 等待所有工作线程完成当前任务并退出
     *          4. 回收所有线程资源
     * 
     * @note 析构函数会等待所有任务完成，可能会阻塞较长时间
     * @note 不要在任务中直接或间接销毁线程池对象
     */
    ~ThreadPool();

private:
    // ========== 线程管理 ==========
    /**
     * @brief 工作线程容器
     * @details 存储所有工作线程对象，线程数量在构造时确定且不可更改
     */
    std::vector<std::thread> workers;
    
    // ========== 任务管理 ==========
    /**
     * @brief 任务队列
     * @details 存储待执行的任务，使用std::function<void()>统一任务接口。
     *          所有任务都被包装成无参数无返回值的可调用对象。
     */
    std::queue<std::function<void()>> tasks;
    
    // ========== 同步机制 ==========
    /**
     * @brief 队列互斥锁
     * @details 保护任务队列和相关状态变量的并发访问，使用mutable
     *          允许在const成员函数中使用。
     */
    mutable std::mutex queue_mutex;
    
    /**
     * @brief 任务通知条件变量
     * @details 用于在有新任务时唤醒等待的工作线程，以及在停止时
     *          通知所有线程退出。
     */
    std::condition_variable condition;
    
    // ========== 状态管理 ==========
    /**
     * @brief 停止标志
     * @details 原子布尔值，指示线程池是否应该停止。设置为true后，
     *          工作线程会在完成当前任务后退出。
     */
    std::atomic<bool> stop;
    
    /**
     * @brief 暂停标志
     * @details 原子布尔值，指示线程池是否处于暂停状态。暂停时，
     *          工作线程不会取出新任务，但会完成当前任务。
     */
    std::atomic<bool> paused;
    
    /**
     * @brief 活跃任务计数器
     * @details 原子计数器，记录当前正在执行的任务数量。用于
     *          wait_for_tasks()函数判断所有任务是否完成。
     */
    std::atomic<size_t> active_tasks;
    
    /**
     * @brief 任务完成通知条件变量
     * @details 当所有任务完成时（队列为空且无活跃任务），用于
     *          通知wait_for_tasks()函数中等待的线程。
     */
    std::condition_variable tasks_done_condition;
};

// ========== 模板函数实现 ==========
/**
 * @brief enqueue函数的模板实现
 * @details 该实现使用了现代C++的多个高级特性：
 * 
 * **完美转发（Perfect Forwarding）：**
 * - 使用std::forward保持参数的值类别（左值/右值）
 * - 避免不必要的拷贝，提高性能
 * 
 * **类型推导：**
 * - 使用std::result_of推导函数返回类型
 * - 支持任意函数签名的自动类型推导
 * 
 * **异步结果处理：**
 * - 使用std::packaged_task包装任务
 * - 通过std::future提供异步结果访问
 * 
 * **异常安全：**
 * - 在线程池停止时抛出异常，防止任务丢失
 * - 使用RAII确保资源正确管理
 * 
 * **线程安全：**
 * - 使用互斥锁保护共享状态
 * - 原子操作管理任务计数
 */
template<class F, class... Args>
auto ThreadPool::enqueue(F&& f, Args&&... args) 
    -> std::future<typename std::result_of<F(Args...)>::type> {
    
    // 推导函数返回类型
    using return_type = typename std::result_of<F(Args...)>::type;

    // 创建packaged_task，绑定函数和参数
    // 使用std::bind和完美转发保持参数的值类别
    auto task = std::make_shared<std::packaged_task<return_type()>>(
        std::bind(std::forward<F>(f), std::forward<Args>(args)...)
    );
    
    // 获取future对象，用于异步获取结果
    std::future<return_type> res = task->get_future();
    
    {
        // 获取队列锁，保护共享状态
        std::unique_lock<std::mutex> lock(queue_mutex);

        // 检查线程池是否已停止，防止在停止后提交任务
        if (stop) {
            throw std::runtime_error("enqueue on stopped ThreadPool");
        }

        // 将任务包装成lambda并添加到队列
        // lambda中包含任务计数管理和完成通知逻辑
        tasks.emplace([task, this]() {
            // 增加活跃任务计数
            active_tasks++;
            
            // 执行实际任务
            (*task)();
            
            // 减少活跃任务计数
            active_tasks--;
            
            // 如果所有任务都完成了，通知等待的线程
            if (active_tasks == 0 && tasks.empty()) {
                tasks_done_condition.notify_all();
            }
        });
    }
    
    // 通知一个工作线程有新任务可用
    condition.notify_one();
    
    // 返回future对象，调用者可以用它获取结果
    return res;
}

} // namespace tp

#endif // THREAD_POOL_H