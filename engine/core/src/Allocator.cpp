#include "forge/core/Allocator.hpp"

namespace forge::core {

LinearAllocator::LinearAllocator(std::size_t capacityBytes) : m_buffer(capacityBytes) {}

void* LinearAllocator::Allocate(std::size_t size, std::size_t alignment) {
    if (size == 0) {
        return nullptr;
    }
    const std::size_t mask = alignment - 1;
    const std::size_t alignedOffset = (m_offset + mask) & ~mask;
    if (alignedOffset + size > m_buffer.size()) {
        return nullptr;
    }
    void* ptr = m_buffer.data() + alignedOffset;
    m_offset = alignedOffset + size;
    return ptr;
}

} // namespace forge::core
