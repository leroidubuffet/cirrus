#include "cirrus/core/WorkerPool.h"

#include <algorithm>
#include <chrono>

#if defined(__APPLE__)
    #include <pthread.h>
    #include <pthread/qos.h>
#elif defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#endif

namespace cirrus::core
{
namespace
{
    void lowerPriority() noexcept
    {
#if defined(__APPLE__)
        pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);
#elif defined(_WIN32)
        SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
    }

    constexpr auto pollInterval = std::chrono::milliseconds (1);
} // namespace

void BackgroundTask::joinPool()
{
    if (! inPool_)
    {
        WorkerPool::instance().add (*this);
        inPool_ = true;
    }
}

void BackgroundTask::leavePool() noexcept
{
    if (inPool_)
    {
        WorkerPool::instance().remove (*this);
        inPool_ = false;
    }
    // A job posted but never run is dropped.
    state_.store (idle, std::memory_order_release);
}

bool BackgroundTask::post() noexcept
{
    int expected = idle;
    return state_.compare_exchange_strong (expected, posted, std::memory_order_acq_rel);
}

void BackgroundTask::waitUntilDone() const noexcept
{
    for (;;)
    {
        const int s = state_.load (std::memory_order_acquire);
        if (s == idle || s == finished || ! inPool_)
            return;
        std::this_thread::sleep_for (std::chrono::microseconds (100));
    }
}

WorkerPool& WorkerPool::instance()
{
    static WorkerPool pool;
    return pool;
}

WorkerPool::~WorkerPool()
{
    // Every task should have left; stop the threads anyway rather than leave them running.
    {
        std::lock_guard lock (mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    for (auto& t : threads_)
        if (t.joinable())
            t.join();
}

void WorkerPool::add (BackgroundTask& task)
{
    std::lock_guard life (lifecycle_);
    {
        std::lock_guard lock (mutex_);
        tasks_.push_back (&task);
    }
    if (threads_.empty())
    {
        stop_ = false;
        const unsigned cores = std::thread::hardware_concurrency();
        const int count = std::clamp ((int) cores / 2, 1, 2);
        for (int i = 0; i < count; ++i)
            threads_.emplace_back ([this] { work(); });
    }
}

void WorkerPool::remove (BackgroundTask& task) noexcept
{
    std::lock_guard life (lifecycle_);
    bool empty = false;
    {
        std::lock_guard lock (mutex_);
        tasks_.erase (std::remove (tasks_.begin(), tasks_.end(), &task), tasks_.end());
        empty = tasks_.empty();
    }
    // Out of the list, so no worker claims it again; wait for a run under way.
    while (task.state_.load (std::memory_order_acquire) == BackgroundTask::running)
        std::this_thread::sleep_for (std::chrono::microseconds (100));
    if (empty)
    {
        {
            std::lock_guard lock (mutex_);
            stop_ = true;
        }
        wake_.notify_all();
        for (auto& t : threads_)
            t.join();
        threads_.clear();
    }
}

void WorkerPool::work() noexcept
{
    lowerPriority();
    std::unique_lock lock (mutex_);
    while (! stop_)
    {
        BackgroundTask* claimed = nullptr;
        const std::size_t n = tasks_.size();
        for (std::size_t i = 0; i < n && claimed == nullptr; ++i)
        {
            BackgroundTask* t = tasks_[(next_ + i) % n];
            int expected = BackgroundTask::posted;
            if (t->state_.compare_exchange_strong (expected, BackgroundTask::running, std::memory_order_acq_rel))
            {
                claimed = t;
                next_ = (next_ + i + 1) % n;
            }
        }
        if (claimed != nullptr)
        {
            lock.unlock();
            claimed->run();
            claimed->state_.store (BackgroundTask::finished, std::memory_order_release);
            lock.lock();
            continue;
        }
        wake_.wait_for (lock, pollInterval, [this] { return stop_; });
    }
}
} // namespace cirrus::core
