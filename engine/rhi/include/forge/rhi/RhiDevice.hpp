#pragma once

#include "forge/rhi/RhiTypes.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace forge::platform {
class Window;
}

namespace forge::rhi {

class IBuffer {
public:
    virtual ~IBuffer() = default;
    [[nodiscard]] virtual std::uint64_t GetSize() const = 0;
    virtual bool Update(const void* data, std::uint64_t size, std::uint64_t offset = 0) = 0;
    [[nodiscard]] virtual void* Map() = 0;
    virtual void Unmap() = 0;
};

class ITexture {
public:
    virtual ~ITexture() = default;
    [[nodiscard]] virtual std::uint32_t GetWidth() const = 0;
    [[nodiscard]] virtual std::uint32_t GetHeight() const = 0;
    [[nodiscard]] virtual std::uint32_t GetMipLevels() const = 0;
    [[nodiscard]] virtual TextureFormat GetFormat() const = 0;
    [[nodiscard]] virtual bool IsSampled() const = 0;
};

class IPipeline {
public:
    virtual ~IPipeline() = default;
};

class ISwapchain {
public:
    virtual ~ISwapchain() = default;
    [[nodiscard]] virtual std::uint32_t GetWidth() const = 0;
    [[nodiscard]] virtual std::uint32_t GetHeight() const = 0;
    [[nodiscard]] virtual TextureFormat GetFormat() const = 0;
    virtual void Resize(std::uint32_t width, std::uint32_t height) = 0;
};

class ICommandList {
public:
    virtual ~ICommandList() = default;

    virtual void Begin() = 0;
    virtual void End() = 0;

    /// @brief Begins a render pass targeting either a swapchain or explicit offscreen textures.
    virtual void BeginRenderPass(ISwapchain* swapchain,
                                 ITexture* colorTarget,
                                 ITexture* depthTarget,
                                 const ClearValue& clear,
                                 bool loadColor = false,
                                 ITexture* resolveColor = nullptr) = 0;
    virtual void EndRenderPass() = 0;

    virtual void SetViewport(float x, float y, float width, float height) = 0;
    virtual void SetScissor(std::int32_t x, std::int32_t y, std::uint32_t width, std::uint32_t height) = 0;

    virtual void BindPipeline(IPipeline* pipeline) = 0;
    virtual void BindVertexBuffer(IBuffer* buffer, std::uint32_t slot = 0, std::uint64_t offset = 0) = 0;
    virtual void BindIndexBuffer(IBuffer* buffer, std::uint64_t offset = 0, bool index16 = false) = 0;
    virtual void BindUniformBuffer(std::uint32_t binding, IBuffer* buffer, std::uint64_t offset = 0, std::uint64_t size = 0) = 0;
    virtual void BindStorageBuffer(std::uint32_t binding, IBuffer* buffer, std::uint64_t offset = 0, std::uint64_t size = 0) = 0;
    virtual void BindTexture(std::uint32_t binding, ITexture* texture) = 0;
    virtual void PushConstants(ShaderStage stage, std::uint32_t offset, std::uint32_t size, const void* data) = 0;

    virtual void Draw(std::uint32_t vertexCount,
                      std::uint32_t instanceCount = 1,
                      std::uint32_t firstVertex = 0,
                      std::uint32_t firstInstance = 0) = 0;
    virtual void DrawIndexed(std::uint32_t indexCount,
                             std::uint32_t instanceCount = 1,
                             std::uint32_t firstIndex = 0,
                             std::int32_t vertexOffset = 0,
                             std::uint32_t firstInstance = 0) = 0;

    /// @brief Copies a color texture into a CPU-visible staging buffer (for golden-image readback).
    virtual void CopyTextureToBuffer(ITexture* srcTexture, IBuffer* dstBuffer) = 0;
    /// @brief Copies a single pixel (x, y) from a color texture into a 4+ byte buffer (for ID picking).
    virtual void CopyTexturePixelToBuffer(ITexture* srcTexture,
                                          std::uint32_t x,
                                          std::uint32_t y,
                                          IBuffer* dstBuffer) = 0;

    [[nodiscard]] virtual std::uint32_t GetDrawCallCount() const = 0;
    [[nodiscard]] virtual std::uint32_t GetTriangleCount() const = 0;
};

class IGpuDevice {
public:
    virtual ~IGpuDevice() = default;

    [[nodiscard]] virtual BackendType GetBackendType() const = 0;
    [[nodiscard]] virtual const std::string& GetDeviceName() const = 0;
    [[nodiscard]] virtual bool SupportsWireframe() const { return false; }
    [[nodiscard]] virtual std::uint32_t MaxMsaaSamples() const { return 1; }
    [[nodiscard]] virtual float MaxAnisotropy() const { return 1.0f; }

    [[nodiscard]] virtual std::unique_ptr<ISwapchain> CreateSwapchain(
        forge::platform::Window* window) = 0;
    [[nodiscard]] virtual std::unique_ptr<IBuffer> CreateBuffer(
        const BufferDesc& desc, const void* initialData = nullptr) = 0;
    [[nodiscard]] virtual std::unique_ptr<ITexture> CreateTexture(
        const TextureDesc& desc, const void* initialData = nullptr) = 0;
    [[nodiscard]] virtual std::unique_ptr<ITexture> CreateTextureSubresources(
        const TextureDesc& desc, std::span<const TextureSubresourceData> subresources) = 0;
    [[nodiscard]] virtual std::unique_ptr<IPipeline> CreateGraphicsPipeline(
        const PipelineDesc& desc) = 0;
    [[nodiscard]] virtual std::unique_ptr<ICommandList> CreateCommandList() = 0;

    virtual void Submit(ICommandList* cmd, ISwapchain* presentSwapchain = nullptr) = 0;
    virtual void WaitIdle() = 0;
};

/// @brief Creates an RHI device. @p optionalWindow may be nullptr for headless rendering.
[[nodiscard]] std::unique_ptr<IGpuDevice> CreateGpuDevice(
    BackendType preferred, forge::platform::Window* optionalWindow = nullptr);

} // namespace forge::rhi
