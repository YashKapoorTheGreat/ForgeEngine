#include <catch2/catch_test_macros.hpp>

#include "forge/core/JobSystem.hpp"

#include <numeric>
#include <vector>

TEST_CASE("JobSystem Submit and ParallelFor", "[core][jobs]") {
    forge::core::JobSystem jobs(4);
    REQUIRE(jobs.WorkerCount() == 4);

    auto fut = jobs.Submit([]() { return 42; });
    REQUIRE(fut.get() == 42);

    constexpr std::size_t kCount = 10000;
    std::vector<int> values(kCount, 0);
    jobs.ParallelFor(kCount, 256, [&values](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            values[i] = static_cast<int>(i + 1);
        }
    });

    const long long sum = std::accumulate(values.begin(), values.end(), 0LL);
    const long long expected = static_cast<long long>(kCount) * (kCount + 1) / 2;
    REQUIRE(sum == expected);
}
