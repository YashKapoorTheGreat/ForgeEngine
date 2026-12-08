#include "ImGuiRhiRenderer.hpp"

#include "../../engine/render/src/RenderShaders.hpp"
#include "forge/core/Math.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace forge::editor {

struct SpritePushConstants {
    forge::math::Mat4 ortho{1.0f};
    float srgbToLinear{0.0f};
};

bool ImGuiRhiRenderer::Init(forge::rhi::IGpuDevice* device, forge::rhi::TextureFormat colorFormat) {
    if (device == nullptr) {
        return false;
    }
    m_device = device;

    ImGuiIO& io = ImGui::GetIO();
    unsigned char* pixels = nullptr;
    int w = 0;
    int h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    if (pixels == nullptr || w <= 0 || h <= 0) {
        return false;
    }

    m_fontTexture = m_device->CreateTexture(
        {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 1,
         forge::rhi::TextureFormat::RGBA8_UNORM, forge::rhi::TextureUsage::Sampled},
        pixels);
    io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(m_fontTexture.get()));

    forge::rhi::VertexLayout layout;
    layout.stride = sizeof(ImDrawVert);
    layout.attributes = {
        {0, static_cast<std::uint32_t>(offsetof(ImDrawVert, pos)), forge::rhi::VertexFormat::Float2},
        {1, static_cast<std::uint32_t>(offsetof(ImDrawVert, uv)), forge::rhi::VertexFormat::Float2},
        {2, static_cast<std::uint32_t>(offsetof(ImDrawVert, col)),
         forge::rhi::VertexFormat::UByte4Norm},
    };

    forge::rhi::PipelineDesc desc;
    desc.vertexSpirv = forge::render::shaders::kSprite2DVertSpv;
    desc.fragmentSpirv = forge::render::shaders::kSprite2DFragSpv;
    desc.vertexLayout = layout;
    desc.colorFormat = colorFormat;
    desc.depthFormat = forge::rhi::TextureFormat::Unknown;
    desc.cullMode = forge::rhi::CullMode::None;
    desc.depthTest = false;
    desc.depthWrite = false;
    desc.blendMode = forge::rhi::BlendMode::AlphaBlend;
    desc.pushConstantSize = sizeof(SpritePushConstants);
    desc.textureBindings = 1;

    m_pipeline = m_device->CreateGraphicsPipeline(desc);
    return m_pipeline != nullptr;
}

void ImGuiRhiRenderer::Shutdown() {
    m_indexBuffer.reset();
    m_vertexBuffer.reset();
    m_pipeline.reset();
    m_fontTexture.reset();
    m_device = nullptr;
}

void ImGuiRhiRenderer::RenderDrawData(ImDrawData* drawData,
                                      forge::rhi::ICommandList* cmd,
                                      forge::rhi::ISwapchain* swapchain,
                                      forge::rhi::ITexture* offscreenTarget) {
    if (drawData == nullptr || drawData->DisplaySize.x <= 0.0f || drawData->DisplaySize.y <= 0.0f) {
        return;
    }

    const std::uint64_t vbNeeded =
        static_cast<std::uint64_t>(drawData->TotalVtxCount) * sizeof(ImDrawVert);
    const std::uint64_t ibNeeded =
        static_cast<std::uint64_t>(drawData->TotalIdxCount) * sizeof(ImDrawIdx);

    if (vbNeeded > 0 && (m_vertexBuffer == nullptr || m_vbSize < vbNeeded)) {
        m_vbSize = std::max<std::uint64_t>(vbNeeded, 65536ULL);
        m_vertexBuffer = m_device->CreateBuffer(
            {m_vbSize, forge::rhi::BufferUsage::Vertex, true});
    }
    if (ibNeeded > 0 && (m_indexBuffer == nullptr || m_ibSize < ibNeeded)) {
        m_ibSize = std::max<std::uint64_t>(ibNeeded, 65536ULL);
        m_indexBuffer = m_device->CreateBuffer(
            {m_ibSize, forge::rhi::BufferUsage::Index, true});
    }

    if (vbNeeded > 0 && ibNeeded > 0) {
        auto* vtxDst = static_cast<ImDrawVert*>(m_vertexBuffer->Map());
        auto* idxDst = static_cast<ImDrawIdx*>(m_indexBuffer->Map());
        for (int n = 0; n < drawData->CmdListsCount; ++n) {
            const ImDrawList* list = drawData->CmdLists[n];
            std::memcpy(vtxDst, list->VtxBuffer.Data,
                        static_cast<std::size_t>(list->VtxBuffer.Size) * sizeof(ImDrawVert));
            std::memcpy(idxDst, list->IdxBuffer.Data,
                        static_cast<std::size_t>(list->IdxBuffer.Size) * sizeof(ImDrawIdx));
            vtxDst += list->VtxBuffer.Size;
            idxDst += list->IdxBuffer.Size;
        }
        m_vertexBuffer->Unmap();
        m_indexBuffer->Unmap();
    }

    const float fbWidth = drawData->DisplaySize.x * drawData->FramebufferScale.x;
    const float fbHeight = drawData->DisplaySize.y * drawData->FramebufferScale.y;

    cmd->BeginRenderPass(swapchain, offscreenTarget, nullptr, {0.10f, 0.11f, 0.14f, 1.0f, 1.0f});
    cmd->SetViewport(0.0f, 0.0f, fbWidth, fbHeight);

    if (vbNeeded > 0 && ibNeeded > 0) {
        const float L = drawData->DisplayPos.x;
        const float R = drawData->DisplayPos.x + drawData->DisplaySize.x;
        const float T = drawData->DisplayPos.y;
        const float B = drawData->DisplayPos.y + drawData->DisplaySize.y;
        const forge::math::Mat4 ortho = glm::ortho(L, R, T, B, -1.0f, 1.0f);
        const bool isSrgb =
            offscreenTarget == nullptr
                ? (swapchain != nullptr &&
                   (swapchain->GetFormat() == forge::rhi::TextureFormat::BGRA8_SRGB ||
                    swapchain->GetFormat() == forge::rhi::TextureFormat::RGBA8_SRGB))
                : (offscreenTarget->GetFormat() == forge::rhi::TextureFormat::BGRA8_SRGB ||
                   offscreenTarget->GetFormat() == forge::rhi::TextureFormat::RGBA8_SRGB);
        const SpritePushConstants spc{ortho, isSrgb ? 1.0f : 0.0f};

        cmd->BindPipeline(m_pipeline.get());
        cmd->PushConstants(forge::rhi::ShaderStage::Vertex, 0, sizeof(spc), &spc);
        cmd->BindVertexBuffer(m_vertexBuffer.get());
        cmd->BindIndexBuffer(m_indexBuffer.get(), 0, sizeof(ImDrawIdx) == 2);

        std::uint32_t vtxOffset = 0;
        std::uint32_t idxOffset = 0;
        for (int n = 0; n < drawData->CmdListsCount; ++n) {
            const ImDrawList* list = drawData->CmdLists[n];
            for (int cmdIdx = 0; cmdIdx < list->CmdBuffer.Size; ++cmdIdx) {
                const ImDrawCmd& pcmd = list->CmdBuffer[cmdIdx];
                if (pcmd.UserCallback != nullptr) {
                    pcmd.UserCallback(list, &pcmd);
                } else {
                    const std::int32_t sx = std::max(0, static_cast<std::int32_t>(pcmd.ClipRect.x));
                    const std::int32_t sy = std::max(0, static_cast<std::int32_t>(pcmd.ClipRect.y));
                    const std::uint32_t sw = static_cast<std::uint32_t>(
                        std::max(0.0f, pcmd.ClipRect.z - static_cast<float>(sx)));
                    const std::uint32_t sh = static_cast<std::uint32_t>(
                        std::max(0.0f, pcmd.ClipRect.w - static_cast<float>(sy)));
                    cmd->SetScissor(sx, sy, sw, sh);

                    auto* tex = pcmd.TexRef.GetTexID() != 0
                                    ? reinterpret_cast<forge::rhi::ITexture*>(pcmd.TexRef.GetTexID())
                                    : m_fontTexture.get();
                    cmd->BindTexture(0, tex);
                    cmd->DrawIndexed(pcmd.ElemCount, 1, idxOffset + pcmd.IdxOffset,
                                     static_cast<std::int32_t>(vtxOffset + pcmd.VtxOffset), 0);
                }
            }
            vtxOffset += static_cast<std::uint32_t>(list->VtxBuffer.Size);
            idxOffset += static_cast<std::uint32_t>(list->IdxBuffer.Size);
        }
    }

    cmd->EndRenderPass();
}

} // namespace forge::editor
