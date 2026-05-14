#include <chrono>
#include <functional>
#include <list>
#include <mutex>
#include <thread>
#include <vector>
#include <unordered_map>
#include <atomic>
#include <condition_variable>
#include <queue>
#include <stdexcept>
#include <cassert>

// 前向声明
class TimerNode;
class ObjectPool;
class ThreadPool;
class HierarchicalTimeWheel;

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using Task = std::function<void()>;
using TimerId = uint64_t;

// ==================== 全局常量定义 ====================
// 时间轮层级配置：4层，每层槽位数均为2的幂，便于快速计算
constexpr int WHEEL_LEVELS = 4;
constexpr int SLOTS_PER_WHEEL = 512;  // 每层槽位数
constexpr std::chrono::milliseconds TICK_DURATION{1};  // 基础tick精度1ms

// 每层时间轮的时间跨度计算
// 第0层(毫秒轮): 512 * 1ms = 512ms
// 第1层(秒轮): 512 * 512ms = 262144ms ≈ 262秒
// 第2层(分钟轮): 512 * 262秒 ≈ 37小时
// 第3层(小时轮): 512 * 37小时 ≈ 7.8年
constexpr int64_t get_wheel_span_ms(int level) {
    int64_t span = SLOTS_PER_WHEEL;
    for (int i = 0; i < level; ++i) {
        span *= SLOTS_PER_WHEEL;
    }
    return span;
}

// ==================== TimerNode类 ====================
// 定时器节点，存储任务信息
class TimerNode {
public:
    TimerId id;
    Task task;
    int64_t expire_time_ms;  // 绝对到期时间(ms)
    int wheel_level;         // 当前所在时间轮层级
    int slot_index;          // 当前所在槽位索引
    bool is_canceled;        // 是否已取消

    TimerNode() 
        : id(0), expire_time_ms(0), wheel_level(0), slot_index(0), is_canceled(false) {}

    void reset() {
        id = 0;
        task = nullptr;
        expire_time_ms = 0;
        wheel_level = 0;
        slot_index = 0;
        is_canceled = false;
    }
};

// ==================== ObjectPool类 ====================
// 对象池，复用TimerNode对象，减少内存分配开销
class ObjectPool {
private:
    std::vector<TimerNode*> pool_;
    std::mutex mutex_;
    size_t max_size_;

public:
    explicit ObjectPool(size_t max_size = 10240) : max_size_(max_size) {}

    ~ObjectPool() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto node : pool_) {
            delete node;
        }
        pool_.clear();
    }

    TimerNode* acquire() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!pool_.empty()) {
            TimerNode* node = pool_.back();
            pool_.pop_back();
            node->reset();
            return node;
        }
        return new TimerNode();
    }

    void release(TimerNode* node) {
        if (!node) return;
        
        std::lock_guard<std::mutex> lock(mutex_);
        if (pool_.size() < max_size_) {
            node->reset();
            pool_.push_back(node);
        } else {
            delete node;
        }
    }

    // 禁止拷贝和移动
    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;
    ObjectPool(ObjectPool&&) = delete;
    ObjectPool& operator=(ObjectPool&&) = delete;
};

// ==================== ThreadPool类 ====================
// 简单高效的线程池，用于执行定时任务
class ThreadPool {
private:
    std::vector<std::thread> workers_;
    std::queue<Task> tasks_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;

public:
    explicit ThreadPool(size_t num_threads = std::thread::hardware_concurrency()) {
        for (size_t i = 0; i < num_threads; ++i) {
            workers_.emplace_back([this] {
                while (true) {
                    Task task;
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        cv_.wait(lock, [this] { return stop_ || !tasks_.empty(); });
                        if (stop_ && tasks_.empty()) {
                            return;
                        }
                        task = std::move(tasks_.front());
                        tasks_.pop();
                    }
                    
                    // 捕获任务执行时的异常，避免线程池崩溃
                    try {
                        task();
                    } catch (const std::exception& e) {
                        // 这里可以添加日志记录
                        (void)e;  // 忽略未使用警告
                    } catch (...) {
                        // 捕获所有其他异常
                    }
                }
            });
        }
    }

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& worker : workers_) {
            if (worker.joinable()) {
                worker.join();
            }
        }
    }

    void submit(Task task) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stop_) {
                throw std::runtime_error("ThreadPool is stopped");
            }
            tasks_.push(std::move(task));
        }
        cv_.notify_one();
    }

    // 禁止拷贝和移动
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;
};

// ==================== HierarchicalTimeWheel类 ====================
// 高性能多层时间轮主类
class HierarchicalTimeWheel {
private:
    // 每层时间轮的槽位，每个槽位是一个TimerNode指针的链表
    std::vector<std::vector<std::list<TimerNode*>>> wheels_;
    
    // 任务ID到节点指针的映射，用于快速取消任务
    std::unordered_map<TimerId, TimerNode*> task_map_;
    
    // 每层时间轮的当前指针位置
    std::vector<int> current_slots_;
    
    // 下一个有任务的槽位时间(ms)，用于空槽跳过
    std::atomic<int64_t> next_expire_time_ms_{INT64_MAX};
    
    // 线程安全相关：添加mutable关键字，允许const成员函数加锁
    mutable std::mutex mutex_;
    std::thread timer_thread_;
    std::atomic<bool> running_{false};
    
    // 依赖组件
    ObjectPool node_pool_;
    std::unique_ptr<ThreadPool> thread_pool_;
    
    // 任务ID生成器
    std::atomic<TimerId> next_id_{1};
    
    // 时间轮启动时间(ms)
    int64_t start_time_ms_;

    // 获取当前时间(ms)
    static int64_t now_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now().time_since_epoch()).count();
    }

    // 计算任务应该放置的层级和槽位
    std::pair<int, int> calculate_slot(int64_t expire_time_ms) {
        int64_t current_time_ms = now_ms();
        int64_t delay_ms = expire_time_ms - current_time_ms;
        
        if (delay_ms <= 0) {
            // 任务已到期，放入第0层当前槽位
            return {0, current_slots_[0]};
        }
        
        int level = 0;
        int64_t wheel_span = get_wheel_span_ms(0);
        
        // 找到合适的层级
        while (delay_ms > wheel_span && level < WHEEL_LEVELS - 1) {
            delay_ms /= SLOTS_PER_WHEEL;
            wheel_span *= SLOTS_PER_WHEEL;
            level++;
        }
        
        // 计算槽位索引
        int slot = (current_slots_[level] + delay_ms) % SLOTS_PER_WHEEL;
        
        return {level, slot};
    }

    // 更新下一个到期时间
    void update_next_expire_time() {
        int64_t min_expire = INT64_MAX;
        
        for (int level = 0; level < WHEEL_LEVELS; ++level) {
            for (int slot = 0; slot < SLOTS_PER_WHEEL; ++slot) {
                if (!wheels_[level][slot].empty()) {
                    // 找到该槽位中最早到期的任务
                    for (const auto& node : wheels_[level][slot]) {
                        if (node->expire_time_ms < min_expire) {
                            min_expire = node->expire_time_ms;
                        }
                    }
                }
            }
        }
        
        next_expire_time_ms_.store(min_expire, std::memory_order_relaxed);
    }

    // 推进时间轮
    void tick() {
        std::lock_guard<std::mutex> lock(mutex_);
        
        // 推进第0层
        current_slots_[0] = (current_slots_[0] + 1) % SLOTS_PER_WHEEL;
        
        // 如果第0层转完一圈，推进上一层
        if (current_slots_[0] == 0) {
            cascade(1);
        }
        
        // 处理当前槽位的所有任务
        auto& slot = wheels_[0][current_slots_[0]];
        auto it = slot.begin();
        
        while (it != slot.end()) {
            TimerNode* node = *it;
            it = slot.erase(it);
            
            if (!node->is_canceled) {
                // 提交任务到线程池执行
                thread_pool_->submit(node->task);
            }
            
            // 从任务映射中移除并释放节点
            task_map_.erase(node->id);
            node_pool_.release(node);
        }
        
        // 更新下一个到期时间
        update_next_expire_time();
    }

    // 级联推进上层时间轮
    void cascade(int level) {
        if (level >= WHEEL_LEVELS) return;
        
        current_slots_[level] = (current_slots_[level] + 1) % SLOTS_PER_WHEEL;
        
        // 如果当前层也转完一圈，继续推进上一层
        if (current_slots_[level] == 0) {
            cascade(level + 1);
        }
        
        // 将当前槽位的任务重新分配到下层时间轮
        auto& slot = wheels_[level][current_slots_[level]];
        auto it = slot.begin();
        
        while (it != slot.end()) {
            TimerNode* node = *it;
            it = slot.erase(it);
            
            if (node->is_canceled) {
                task_map_.erase(node->id);
                node_pool_.release(node);
                continue;
            }
            
            // 重新计算任务应该放置的位置
            auto [new_level, new_slot] = calculate_slot(node->expire_time_ms);
            
            if (new_level < level) {
                // 任务应该放到更低层
                wheels_[new_level][new_slot].push_back(node);
                node->wheel_level = new_level;
                node->slot_index = new_slot;
            } else {
                // 任务仍然在当前层或更高层(理论上不应该发生)
                wheels_[level][current_slots_[level]].push_back(node);
            }
        }
    }

    // 时间轮主循环
    void run() {
        start_time_ms_ = now_ms();
        
        while (running_) {
            int64_t next_expire = next_expire_time_ms_.load(std::memory_order_acquire);
            int64_t current_time = now_ms();
            
            if (next_expire == INT64_MAX) {
                // 没有任务，睡眠100ms
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            
            if (next_expire <= current_time) {
                // 有任务到期，推进时间轮
                tick();
            } else {
                // 计算需要睡眠的时间
                int64_t sleep_ms = next_expire - current_time;
                if (sleep_ms > 0) {
                    // 空槽跳过：直接睡眠到下一个任务到期时间
                    std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
                }
            }
        }
    }

public:
    explicit HierarchicalTimeWheel(size_t thread_pool_size = std::thread::hardware_concurrency())
        : thread_pool_(std::make_unique<ThreadPool>(thread_pool_size)) {
        // 初始化时间轮
        wheels_.resize(WHEEL_LEVELS);
        current_slots_.resize(WHEEL_LEVELS, 0);
        
        for (int i = 0; i < WHEEL_LEVELS; ++i) {
            wheels_[i].resize(SLOTS_PER_WHEEL);
        }
    }

    ~HierarchicalTimeWheel() {
        stop();
    }

    // 启动时间轮
    void start() {
        bool expected = false;
        if (running_.compare_exchange_strong(expected, true)) {
            timer_thread_ = std::thread(&HierarchicalTimeWheel::run, this);
            
            // 设置线程亲和性和优先级(可选，Linux系统有效)
            // cpu_set_t cpuset;
            // CPU_ZERO(&cpuset);
            // CPU_SET(0, &cpuset);
            // pthread_setaffinity_np(timer_thread_.native_handle(), sizeof(cpu_set_t), &cpuset);
            // 
            // struct sched_param param;
            // param.sched_priority = sched_get_priority_max(SCHED_FIFO);
            // pthread_setschedparam(timer_thread_.native_handle(), SCHED_FIFO, &param);
        }
    }

    // 停止时间轮
    void stop() {
        bool expected = true;
        if (running_.compare_exchange_strong(expected, false)) {
            // 唤醒时间轮线程
            next_expire_time_ms_.store(0, std::memory_order_release);
            
            if (timer_thread_.joinable()) {
                timer_thread_.join();
            }
            
            // 清理所有剩余任务
            std::lock_guard<std::mutex> lock(mutex_);
            for (int level = 0; level < WHEEL_LEVELS; ++level) {
                for (int slot = 0; slot < SLOTS_PER_WHEEL; ++slot) {
                    for (auto node : wheels_[level][slot]) {
                        task_map_.erase(node->id);
                        node_pool_.release(node);
                    }
                    wheels_[level][slot].clear();
                }
            }
            task_map_.clear();
        }
    }

    // 添加定时任务
    // delay: 延迟执行时间
    // task: 要执行的任务
    // 返回: 任务ID，可用于取消任务
    TimerId add_task(std::chrono::milliseconds delay, Task task) {
        if (!task) {
            throw std::invalid_argument("Task cannot be null");
        }
        
        if (!running_) {
            throw std::runtime_error("TimeWheel is not running");
        }
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        TimerId id = next_id_++;
        int64_t expire_time_ms = now_ms() + delay.count();
        
        // 从对象池获取节点
        TimerNode* node = node_pool_.acquire();
        node->id = id;
        node->task = std::move(task);
        node->expire_time_ms = expire_time_ms;
        
        // 计算任务应该放置的位置
        auto [level, slot] = calculate_slot(expire_time_ms);
        node->wheel_level = level;
        node->slot_index = slot;
        
        // 将节点添加到对应槽位
        wheels_[level][slot].push_back(node);
        
        // 添加到任务映射
        task_map_[id] = node;
        
        // 更新下一个到期时间
        if (expire_time_ms < next_expire_time_ms_.load(std::memory_order_relaxed)) {
            next_expire_time_ms_.store(expire_time_ms, std::memory_order_release);
        }
        
        return id;
    }

    // 取消定时任务
    // id: 要取消的任务ID
    // 返回: 成功取消返回true，任务不存在或已执行返回false
    bool cancel_task(TimerId id) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = task_map_.find(id);
        if (it == task_map_.end()) {
            return false;
        }
        
        TimerNode* node = it->second;
        if (node->is_canceled) {
            return false;
        }
        
        // 标记为已取消，实际删除会在任务到期时进行
        node->is_canceled = true;
        
        // 从任务映射中移除
        task_map_.erase(it);
        
        return true;
    }

    // 获取当前待执行任务数量
    size_t task_count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return task_map_.size();
    }

    // 禁止拷贝和移动
    HierarchicalTimeWheel(const HierarchicalTimeWheel&) = delete;
    HierarchicalTimeWheel& operator=(const HierarchicalTimeWheel&) = delete;
    HierarchicalTimeWheel(HierarchicalTimeWheel&&) = delete;
    HierarchicalTimeWheel& operator=(HierarchicalTimeWheel&&) = delete;
};

// ==================== 使用示例 ====================
int main() {
    // 创建时间轮，使用4个线程的线程池
    HierarchicalTimeWheel timer(4);
    
    // 启动时间轮
    timer.start();
    
    // 添加10个定时任务
    for (int i = 0; i < 10; ++i) {
        auto delay = std::chrono::milliseconds(i * 100);
        timer.add_task(delay, [i] {
            // 修复格式化符：%lld -> %ld，匹配long int类型
            printf("Task %d executed at %ld ms\n", i, 
                   std::chrono::duration_cast<std::chrono::milliseconds>(
                       Clock::now().time_since_epoch()).count());
        });
    }
    
    // 添加一个重复执行的任务
    TimerId repeat_id = timer.add_task(std::chrono::milliseconds(500), [&timer] {
        static int count = 0;
        printf("Repeat task executed %d times\n", ++count);
        
        // 重复添加自己
        if (count < 5) {
            timer.add_task(std::chrono::milliseconds(500), [] {
                static int inner_count = 0;
                printf("Inner repeat task executed %d times\n", ++inner_count);
            });
        }
    });
    
    // 3秒后取消重复任务
    timer.add_task(std::chrono::seconds(3), [&timer, repeat_id] {
        bool canceled = timer.cancel_task(repeat_id);
        printf("Repeat task canceled: %s\n", canceled ? "success" : "failed");
    });
    
    // 等待所有任务执行完成
    std::this_thread::sleep_for(std::chrono::seconds(10));
    
    // 停止时间轮
    timer.stop();
    
    printf("TimeWheel stopped, remaining tasks: %zu\n", timer.task_count());
    
    return 0;
}