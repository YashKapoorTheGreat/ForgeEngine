#include "forge/core/JobSystem.hpp"

#include <algorithm>

namespace forge::core {

JobSystem::JobSystem(std::size_t workerCount) {
    if (workerCount == 0) {
        const unsigned hw = std::thread::hardware_concurrency();
        workerCount = hw > 1 ? static_cast<std::size_t>(hw - 1) : 1U;
    }
    m_workers.reserve(workerCount);
    for (std::size_t i = 0; i < workerCount; ++i) {
        m_workers.emplace_back([this]() { WorkerLoop(); });
    }
}

JobSystem::~JobSystem() {
    {
        std::scoped_lock lock(m_mutex);
        m_stopping = true;
    }
    m_cv.notify_all();
    for (auto& worker : m_workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    m_workers.clear();
}

void JobSystem::Enqueue(std::function<void()> task) {
    {
        std::scoped_lock lock(m_mutex);
        m_queue.push(std::move(task));
    }
    m_cv.notify_one();
}

void JobSystem::WorkerLoop() {
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock lock(m_mutex);
            m_cv.wait(lock, [this]() { return m_stopping || !m_queue.empty(); });
            if (m_stopping && m_queue.empty()) {
                return;
            }
            task = std::move(m_queue.front());
            m_queue.pop();
        }
        task();
    }
}

void JobSystem::ParallelFor(std::size_t count,
                            std::size_t batchSize,
                            const std::function<void(std::size_t, std::size_t)>& fn) {
    if (count == 0) {
        return;
    }
    const std::size_t step = std::max<std::size_t>(1, batchSize);
    if (count <= step) {
        fn(0, count);
        return;
    }

    std::vector<std::future<void>> futures;
    for (std::size_t start = 0; start < count; start += step) {
        const std::size_t end = std::min(start + step, count);
        futures.push_back(Submit([&fn, start, end]() { fn(start, end); }));
    }
    for (auto& f : futures) {
        f.get();
    }
}

} // namespace forge::core
