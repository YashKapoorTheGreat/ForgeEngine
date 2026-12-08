#include <catch2/catch_test_macros.hpp>

#include "forge/core/Allocator.hpp"

#include <cstdint>

TEST_CASE("LinearAllocator alignment, capacity, and reset", "[core][allocator]") {
    forge::core::LinearAllocator alloc(128);
    REQUIRE(alloc.CapacityBytes() == 128);
    REQUIRE(alloc.UsedBytes() == 0);

    void* p1 = alloc.Allocate(1, 1);
    REQUIRE(p1 != nullptr);

    void* p2 = alloc.Allocate(16, 16);
    REQUIRE(p2 != nullptr);
    REQUIRE((reinterpret_cast<std::uintptr_t>(p2) % 16) == 0);

    void* tooBig = alloc.Allocate(256, 8);
    REQUIRE(tooBig == nullptr);

    alloc.Reset();
    REQUIRE(alloc.UsedBytes() == 0);
}
