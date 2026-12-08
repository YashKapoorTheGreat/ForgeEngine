#pragma once

#include "forge/rhi/RhiDevice.hpp"

#include <imgui.h>
#include <memory>

namespace forge::editor {

/// @brief Renders Dear ImGui draw data through forge_rhi without leaking backend APIs.
class ImGuiRhiRenderer {
public:
    bool Init(forge::rhi::IGpuDevice* device, forge::rhi::TextureFormat colorFormat);
    void Shutdown();

    void RenderDrawData(ImDrawData* drawData,
                        forge::rhi::ICommandList* cmd,
                        forge::rhi::ISwapchain* swapchain,
                        forge::rhi::ITexture* offscreenTarget = nullptr);

private:
    forge::rhi::IGpuDevice* m_device{nullptr};
    std::unique_ptr<forge::rhi::ITexture> m_fontTexture;
    std::unique_ptr<forge::rhi::IPipeline> m_pipeline;
    std::unique_ptr<forge::rhi::IBuffer> m_vertexBuffer;
    std::unique_ptr<forge::rhi::IBuffer> m_indexBuffer;
    std::uint64_t m_vbSize{0};
    std::uint64_t m_ibSize{0};
};

} // namespace forge::editor
