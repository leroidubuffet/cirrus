#pragma once

#include "cirrus/core/Realtime.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace cirrus::core
{
/** Where a linear-phase engine designs its filters (issue #92).

    synchronous: on the thread that processes, at the block where the settings change. The
    output depends only on the input and the settings, so offline renders, tests and goldens
    use it. background: on the WorkerPool, so the audio callback never designs; a change
    takes effect at the first block after its design is ready, a few milliseconds later. */
enum class DesignMode
{
    synchronous,
    background
};

/** One job an object hands to the WorkerPool, again and again (ADR 0003, point 3).

    The audio thread writes the job's input, then post(); a worker runs run(); the audio
    thread sees done(), reads the result and calls collect(). One state word carries the
    hand-off, so the audio thread never locks or waits. Between post() and collect() only
    the worker touches the job's data.

    A derived class must call leavePool() in its own destructor, before its members go. */
class BackgroundTask
{
public:
    BackgroundTask() = default;
    BackgroundTask (const BackgroundTask&) = delete;
    BackgroundTask& operator= (const BackgroundTask&) = delete;
    virtual ~BackgroundTask() = default;

    /** Allocates and locks: off the audio thread. Idempotent. */
    void joinPool();
    /** Off the audio thread. Waits for a run under way; afterwards no worker touches the
        task. Idempotent. */
    void leavePool() noexcept;
    bool inPool() const noexcept { return inPool_; }

    /** Audio thread: hands the job over if the task is idle; returns whether it did. */
    bool post() noexcept CIRRUS_NONBLOCKING;
    /** Audio thread: the job is with a worker, or done but not yet collected. */
    bool busy() const noexcept CIRRUS_NONBLOCKING { return state_.load (std::memory_order_acquire) != idle; }
    /** Audio thread: the result is ready to read. */
    bool done() const noexcept CIRRUS_NONBLOCKING { return state_.load (std::memory_order_acquire) == finished; }
    /** Audio thread: after reading the result; the task is idle again. */
    void collect() noexcept CIRRUS_NONBLOCKING { state_.store (idle, std::memory_order_release); }

    /** For tests and tools: waits until no worker holds the job. Not on the audio thread. */
    void waitUntilDone() const noexcept;

protected:
    /** On a worker. */
    virtual void run() noexcept = 0;

private:
    friend class WorkerPool;
    enum State : int
    {
        idle,
        posted,
        running,
        finished
    };
    std::atomic<int> state_ { idle };
    bool inPool_ = false;
};

/** The process-wide pool of low-priority worker threads (ADR 0003, point 2), shared by
    every instance in the process.

    Up to two threads, started when the first task joins and stopped when the last leaves,
    so a plugin binary can unload cleanly. While tasks are in the pool, each worker looks
    for posted jobs every millisecond: the audio thread only writes an atomic, never wakes a
    thread, since waking one is a system call. */
class WorkerPool
{
public:
    static WorkerPool& instance();

    int threadCount() const noexcept { return (int) threads_.size(); }

private:
    friend class BackgroundTask;
    WorkerPool() = default;
    ~WorkerPool();

    void add (BackgroundTask& task);
    void remove (BackgroundTask& task) noexcept;
    void work() noexcept;

    std::mutex lifecycle_;  // add and remove, one at a time
    std::mutex mutex_;      // the list, and the workers' sleep
    std::condition_variable wake_;
    std::vector<BackgroundTask*> tasks_;
    std::vector<std::thread> threads_;
    std::size_t next_ = 0;  // where the next scan starts, so every task gets its turn
    bool stop_ = false;
};
} // namespace cirrus::core
