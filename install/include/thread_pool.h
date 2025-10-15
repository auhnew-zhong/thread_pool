#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <vector>
#include <queue>
#include <memory>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <future>
#include <functional>
#include <stdexcept>
#include <atomic>

namespace tp {

class ThreadPool {
public:
    /**
     * @brief Construct a new Thread Pool
     * 
     * @param threads Number of worker threads to create
     */
    explicit ThreadPool(size_t threads);

    /**
     * @brief Add a new task to the thread pool
     * 
     * @tparam F Function type
     * @tparam Args Argument types
     * @param f Function to execute
     * @param args Arguments to pass to the function
     * @return std::future<typename std::result_of<F(Args...)>::type> Future object for the task result
     */
    template<class F, class... Args>
    auto enqueue(F&& f, Args&&... args) 
        -> std::future<typename std::result_of<F(Args...)>::type>;

    /**
     * @brief Get the number of tasks waiting in the queue
     * 
     * @return size_t Number of pending tasks
     */
    size_t get_pending_tasks() const;

    /**
     * @brief Get the number of worker threads
     * 
     * @return size_t Number of worker threads
     */
    size_t get_thread_count() const;

    /**
     * @brief Pause the thread pool (workers will finish current tasks but not take new ones)
     */
    void pause();

    /**
     * @brief Resume the thread pool
     */
    void resume();

    /**
     * @brief Wait for all tasks to complete
     */
    void wait_for_tasks();

    /**
     * @brief Destroy the Thread Pool
     */
    ~ThreadPool();

private:
    // Worker threads
    std::vector<std::thread> workers;
    
    // Task queue
    std::queue<std::function<void()>> tasks;
    
    // Synchronization
    mutable std::mutex queue_mutex;
    std::condition_variable condition;
    
    // Pool state
    std::atomic<bool> stop;
    std::atomic<bool> paused;
    std::atomic<size_t> active_tasks;
    std::condition_variable tasks_done_condition;
};

// Template implementation
template<class F, class... Args>
auto ThreadPool::enqueue(F&& f, Args&&... args) 
    -> std::future<typename std::result_of<F(Args...)>::type> {
    
    using return_type = typename std::result_of<F(Args...)>::type;

    auto task = std::make_shared<std::packaged_task<return_type()>>(
        std::bind(std::forward<F>(f), std::forward<Args>(args)...)
    );
    
    std::future<return_type> res = task->get_future();
    {
        std::unique_lock<std::mutex> lock(queue_mutex);

        // Don't allow enqueueing after stopping the pool
        if (stop) {
            throw std::runtime_error("enqueue on stopped ThreadPool");
        }

        tasks.emplace([task, this]() {
            active_tasks++;
            (*task)();
            active_tasks--;
            if (active_tasks == 0 && tasks.empty()) {
                tasks_done_condition.notify_all();
            }
        });
    }
    condition.notify_one();
    return res;
}

} // namespace tp

#endif // THREAD_POOL_H 