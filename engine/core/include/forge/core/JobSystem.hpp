#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <vector>

namespace forge::core {

/// @brief Thread-pool job system supporting async tasks and ParallelFor.
class JobSystem {
public:
    explicit JobSystem(std::size_t workerCount = 0);
    ~JobSystem();

    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    [[nodiscard]] std::size_t WorkerCount() const { return m_workers.size(); }

    template <typename Fn>
    auto Submit(Fn&& fn) -> std::future<std::invoke_result_t<Fn>> {
        using Result = std::invoke_result_t<Fn>;
        auto task = std::make_shared<std::packaged_task<Result()>>(std::forward<Fn>(fn));
        std::future<Result> fut = task->get_future();
        Enqueue([task = std::move(task)]() { (*task)(); });
        return fut;
    }

    /// @brief Executes @p fn(begin, end) across worker threads for [0, count).
    void ParallelFor(std::size_t count,
                     std::size_t batchSize,
                     const std::function<void(std::size_t, std::size_t)>& fn);

private:
    void Enqueue(std::function<void()> task);
    void WorkerLoop();

    std::vector<std::thread> m_workers;
    std::queue<std::function<void()>> m_queue;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_stopping{false};
};

} // namespace forge::core
