/**
 * @file thread_pool.cpp
 * @brief 线程池的实现文件
 * @details 该文件包含了ThreadPool类的所有成员函数的具体实现，
 *          提供了一个高效的线程池管理系统，支持任务队列、线程同步、
 *          暂停/恢复功能以及优雅的资源清理。
 * @author ThreadPool Library
 * @version 1.0
 */

#include "../include/thread_pool.h"
#include <cstddef> // for size_t

namespace tp {

/**
 * @brief ThreadPool构造函数
 * @param threads 要创建的工作线程数量
 * @details 构造函数执行以下操作：
 *          1. 初始化线程池状态变量（stop=false, paused=false, active_tasks=0）
 *          2. 创建指定数量的工作线程
 *          3. 每个工作线程运行一个无限循环，等待并执行任务
 *          
 *          工作线程的执行逻辑：
 *          - 使用条件变量等待任务或停止信号
 *          - 当有任务且未暂停时，从队列中取出任务执行
 *          - 支持暂停功能，暂停时不会取新任务但会完成当前任务
 *          - 收到停止信号且队列为空时退出线程
 */
ThreadPool::ThreadPool(size_t threads)
    : stop(false), paused(false), active_tasks(0) {
    
    // 创建指定数量的工作线程
    for (size_t i = 0; i < threads; ++i) {
        workers.emplace_back([this] {
            // 工作线程的主循环
            while (true) {
                std::function<void()> task;
                
                {
                    // 获取队列互斥锁
                    std::unique_lock<std::mutex> lock(this->queue_mutex);
                    
                    // 等待工作或停止信号
                    // 条件：收到停止信号 或者 (有任务且未暂停)
                    this->condition.wait(lock, [this] {
                        return this->stop || (!this->tasks.empty() && !this->paused);
                    });
                    
                    // 如果收到停止信号且没有更多任务，则退出线程
                    if (this->stop && this->tasks.empty()) {
                        return;
                    }
                    
                    // 如果处于暂停状态，继续等待
                    if (this->paused) {
                        continue;
                    }
                    
                    // 从队列中获取任务
                    task = std::move(this->tasks.front());
                    this->tasks.pop();
                }
                
                // 在锁外执行任务，避免阻塞其他线程
                task();
            }
        });
    }
}

/**
 * @brief 获取队列中等待执行的任务数量
 * @return size_t 等待执行的任务数量
 * @details 该函数是线程安全的，使用互斥锁保护对任务队列的访问。
 *          返回的是当前时刻队列中的任务数量，由于多线程环境，
 *          该值可能在函数返回后立即发生变化。
 */
size_t ThreadPool::get_pending_tasks() const {
    std::unique_lock<std::mutex> lock(queue_mutex);
    return tasks.size();
}

/**
 * @brief 获取线程池中的工作线程数量
 * @return size_t 工作线程的数量
 * @details 返回在构造函数中创建的工作线程数量。
 *          该值在线程池的生命周期内保持不变。
 */
size_t ThreadPool::get_thread_count() const {
    return workers.size();
}

/**
 * @brief 暂停线程池
 * @details 设置暂停标志为true。暂停后：
 *          - 工作线程将完成当前正在执行的任务
 *          - 不会从队列中取出新的任务执行
 *          - 新提交的任务仍会被添加到队列中
 *          - 可以通过resume()函数恢复执行
 */
void ThreadPool::pause() {
    paused = true;
}

/**
 * @brief 恢复线程池执行
 * @details 清除暂停标志并通知所有等待的工作线程。
 *          恢复后，工作线程将继续从队列中取出并执行任务。
 */
void ThreadPool::resume() {
    paused = false;
    condition.notify_all();  // 唤醒所有等待的工作线程
}

/**
 * @brief 等待所有任务完成
 * @details 阻塞调用线程，直到满足以下条件：
 *          1. 任务队列为空（tasks.empty()）
 *          2. 没有正在执行的任务（active_tasks == 0）
 *          
 *          该函数使用条件变量实现等待，当任务完成时会收到通知。
 *          注意：如果线程池处于暂停状态，该函数可能会无限等待。
 */
void ThreadPool::wait_for_tasks() {
    std::unique_lock<std::mutex> lock(queue_mutex);
    tasks_done_condition.wait(lock, [this] {
        return tasks.empty() && active_tasks == 0;
    });
}

/**
 * @brief ThreadPool析构函数
 * @details 执行线程池的优雅关闭流程：
 *          1. 设置停止标志，防止新任务被添加
 *          2. 通知所有工作线程检查停止条件
 *          3. 等待所有工作线程完成当前任务并退出
 *          4. 确保所有线程资源被正确释放
 *          
 *          析构过程是线程安全的，确保不会出现资源泄漏或竞态条件。
 */
ThreadPool::~ThreadPool() {
    {
        // 获取锁并设置停止标志
        std::unique_lock<std::mutex> lock(queue_mutex);
        stop = true;
    }
    
    // 通知所有工作线程检查停止条件
    condition.notify_all();
    
    // 等待所有工作线程完成并回收资源
    for (std::thread &worker : workers) {
        if (worker.joinable()) {
            worker.join();  // 等待线程结束
        }
    }
}

} // namespace tp