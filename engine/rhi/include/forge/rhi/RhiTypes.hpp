#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace forge::rhi {

enum class BackendType : std::uint8_t {
    Vulkan = 0,
    OpenGLES3
};

enum class TextureFormat : std::uint8_t {
    Unknown = 0,
    RGBA8_UNORM,
    RGBA8_SRGB,
    BGRA8_SRGB,
    RG16_FLOAT,
    RGBA16_FLOAT,
    RGBA32_FLOAT,
    D32_FLOAT,
    R8_UNORM
};

enum class BufferUsage : std::uint32_t {
    None = 0,
    Vertex = 1u << 0,
    Index = 1u << 1,
    Uniform = 1u << 2,
    Storage = 1u << 3,
    TransferSrc = 1u << 4,
    TransferDst = 1u << 5
};

inline BufferUsage operator|(BufferUsage a, BufferUsage b) {
    return static_cast<BufferUsage>(static_cast<std::uint32_t>(a) |
                                    static_cast<std::uint32_t>(b));
}
inline bool HasFlag(BufferUsage mask, BufferUsage flag) {
    return (static_cast<std::uint32_t>(mask) & static_cast<std::uint32_t>(flag)) != 0;
}

enum class TextureUsage : std::uint32_t {
    None = 0,
    Sampled = 1u << 0,
    ColorAttachment = 1u << 1,
    DepthStencilAttachment = 1u << 2,
    TransferSrc = 1u << 3,
    TransferDst = 1u << 4
};

inline TextureUsage operator|(TextureUsage a, TextureUsage b) {
    return static_cast<TextureUsage>(static_cast<std::uint32_t>(a) |
                                     static_cast<std::uint32_t>(b));
}
inline bool HasFlag(TextureUsage mask, TextureUsage flag) {
    return (static_cast<std::uint32_t>(mask) & static_cast<std::uint32_t>(flag)) != 0;
}

enum class ShaderStage : std::uint8_t {
    Vertex = 0,
    Fragment,
    Compute
};

enum class CullMode : std::uint8_t {
    None = 0,
    Back,
    Front
};

enum class CompareOp : std::uint8_t {
    Less = 0,
    LessEqual,
    Greater,
    GreaterEqual,
    Always
};

enum class BlendMode : std::uint8_t {
    Opaque = 0,
    AlphaBlend,
    Additive
};

enum class PrimitiveTopology : std::uint8_t {
    TriangleList = 0,
    LineList
};

enum class VertexFormat : std::uint8_t {
    Float2 = 0,
    Float3,
    Float4,
    UByte4Norm,
    Int4
};

struct VertexAttribute {
    std::uint32_t location{0};
    std::uint32_t offset{0};
    VertexFormat format{VertexFormat::Float3};
};

struct VertexLayout {
    std::uint32_t stride{0};
    std::vector<VertexAttribute> attributes;
};

struct BufferDesc {
    std::uint64_t size{0};
    BufferUsage usage{BufferUsage::Vertex};
    bool cpuVisible{false};
};

struct TextureDesc {
    std::uint32_t width{1};
    std::uint32_t height{1};
    std::uint32_t mipLevels{1}; // 0 = auto-generate full mip chain
    TextureFormat format{TextureFormat::RGBA8_UNORM};
    TextureUsage usage{TextureUsage::Sampled};
    bool isCubemap{false};
    bool clampToEdge{false};
    bool nearestFilter{false};
    float maxAnisotropy{16.0f};
    bool magNearest{false};      ///< Nearest magnification + mipmapped minification (for crisp pixel art)
    bool isArray{false};         ///< Creates a Texture2DArray (VK_IMAGE_VIEW_TYPE_2D_ARRAY)
    std::uint32_t arrayLayers{1};
    std::uint32_t sampleCount{1};
};

struct TextureSubresourceData {
    const void* data{nullptr};
    std::uint32_t mipLevel{0};
    std::uint32_t arrayLayer{0};
    std::uint64_t byteSize{0};
};

struct PipelineDesc {
    std::span<const std::uint32_t> vertexSpirv;
    std::span<const std::uint32_t> fragmentSpirv;
    VertexLayout vertexLayout;
    TextureFormat colorFormat{TextureFormat::RGBA8_UNORM};
    TextureFormat depthFormat{TextureFormat::Unknown};
    CullMode cullMode{CullMode::Back};
    bool depthTest{true};
    bool depthWrite{true};
    CompareOp depthCompare{CompareOp::Less};
    BlendMode blendMode{BlendMode::Opaque};
    PrimitiveTopology topology{PrimitiveTopology::TriangleList};
    bool wireframe{false};
    std::uint32_t pushConstantSize{0};
    std::uint32_t uniformBufferBindings{0};
    std::uint32_t textureBindings{0};
    std::uint32_t storageBufferBindings{0};
    std::uint32_t sampleCount{1};
    bool hasResolve{false};
    bool alphaToCoverage{false};
    float depthBiasConstant{0.0f};
    float depthBiasSlope{0.0f};
};

struct ClearValue {
    float r{0.08f};
    float g{0.09f};
    float b{0.12f};
    float a{1.0f};
    float depth{1.0f};
};

} // namespace forge::rhi
