#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace forge::core {

/// @brief Fast bump/arena allocator for per-frame or temporary scratch allocations.
class LinearAllocator {
public:
    explicit LinearAllocator(std::size_t capacityBytes);

    LinearAllocator(const LinearAllocator&) = delete;
    LinearAllocator& operator=(const LinearAllocator&) = delete;
    LinearAllocator(LinearAllocator&&) noexcept = default;
    LinearAllocator& operator=(LinearAllocator&&) noexcept = default;

    /// @brief Allocates @p size bytes aligned to @p alignment. Returns nullptr if out of capacity.
    [[nodiscard]] void* Allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t));

    template <typename T, typename... Args>
    [[nodiscard]] T* Emplace(Args&&... args) {
        void* mem = Allocate(sizeof(T), alignof(T));
        if (mem == nullptr) {
            return nullptr;
        }
        return new (mem) T(std::forward<Args>(args)...);
    }

    void Reset() { m_offset = 0; }

    [[nodiscard]] std::size_t UsedBytes() const { return m_offset; }
    [[nodiscard]] std::size_t CapacityBytes() const { return m_buffer.size(); }

private:
    std::vector<std::byte> m_buffer;
    std::size_t m_offset{0};
};

} // namespace forge::core
