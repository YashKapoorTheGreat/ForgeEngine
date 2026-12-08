#include "forge/rhi/RhiDevice.hpp"

#include "forge/core/Log.hpp"
#include "forge/platform/Window.hpp"

#define VOLK_IMPLEMENTATION
#include <volk.h>

#define VMA_IMPLEMENTATION
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#include <vk_mem_alloc.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace forge::rhi {

namespace {

VkFormat ToVkFormat(TextureFormat fmt) {
    switch (fmt) {
    case TextureFormat::RGBA8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
    case TextureFormat::RGBA8_SRGB: return VK_FORMAT_R8G8B8A8_SRGB;
    case TextureFormat::BGRA8_SRGB: return VK_FORMAT_B8G8R8A8_SRGB;
    case TextureFormat::RG16_FLOAT: return VK_FORMAT_R16G16_SFLOAT;
    case TextureFormat::RGBA16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case TextureFormat::RGBA32_FLOAT: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case TextureFormat::D32_FLOAT: return VK_FORMAT_D32_SFLOAT;
    case TextureFormat::R8_UNORM: return VK_FORMAT_R8_UNORM;
    default: return VK_FORMAT_UNDEFINED;
    }
}

TextureFormat FromVkFormat(VkFormat fmt) {
    switch (fmt) {
    case VK_FORMAT_R8G8B8A8_UNORM: return TextureFormat::RGBA8_UNORM;
    case VK_FORMAT_R8G8B8A8_SRGB: return TextureFormat::RGBA8_SRGB;
    case VK_FORMAT_B8G8R8A8_SRGB: return TextureFormat::BGRA8_SRGB;
    case VK_FORMAT_R16G16_SFLOAT: return TextureFormat::RG16_FLOAT;
    case VK_FORMAT_R16G16B16A16_SFLOAT: return TextureFormat::RGBA16_FLOAT;
    case VK_FORMAT_R32G32B32A32_SFLOAT: return TextureFormat::RGBA32_FLOAT;
    case VK_FORMAT_D32_SFLOAT: return TextureFormat::D32_FLOAT;
    case VK_FORMAT_R8_UNORM: return TextureFormat::R8_UNORM;
    default: return TextureFormat::Unknown;
    }
}

VkFormat ToVkVertexFormat(VertexFormat fmt) {
    switch (fmt) {
    case VertexFormat::Float2: return VK_FORMAT_R32G32_SFLOAT;
    case VertexFormat::Float3: return VK_FORMAT_R32G32B32_SFLOAT;
    case VertexFormat::Float4: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case VertexFormat::UByte4Norm: return VK_FORMAT_R8G8B8A8_UNORM;
    case VertexFormat::Int4: return VK_FORMAT_R32G32B32A32_SINT;
    default: return VK_FORMAT_R32G32B32_SFLOAT;
    }
}

VkCullModeFlags ToVkCullMode(CullMode mode) {
    switch (mode) {
    case CullMode::None: return VK_CULL_MODE_NONE;
    case CullMode::Back: return VK_CULL_MODE_BACK_BIT;
    case CullMode::Front: return VK_CULL_MODE_FRONT_BIT;
    default: return VK_CULL_MODE_BACK_BIT;
    }
}

VkCompareOp ToVkCompareOp(CompareOp op) {
    switch (op) {
    case CompareOp::Less: return VK_COMPARE_OP_LESS;
    case CompareOp::LessEqual: return VK_COMPARE_OP_LESS_OR_EQUAL;
    case CompareOp::Greater: return VK_COMPARE_OP_GREATER;
    case CompareOp::GreaterEqual: return VK_COMPARE_OP_GREATER_OR_EQUAL;
    case CompareOp::Always: return VK_COMPARE_OP_ALWAYS;
    default: return VK_COMPARE_OP_LESS;
    }
}

VkSampleCountFlagBits ToVkSampleCount(std::uint32_t samples) {
    if (samples >= 8U) {
        return VK_SAMPLE_COUNT_8_BIT;
    }
    if (samples >= 4U) {
        return VK_SAMPLE_COUNT_4_BIT;
    }
    if (samples >= 2U) {
        return VK_SAMPLE_COUNT_2_BIT;
    }
    return VK_SAMPLE_COUNT_1_BIT;
}

bool IsDepthFormat(TextureFormat fmt) {
    return fmt == TextureFormat::D32_FLOAT;
}

std::uint32_t BytesPerPixel(TextureFormat fmt) {
    switch (fmt) {
    case TextureFormat::R8_UNORM: return 1;
    case TextureFormat::RGBA8_UNORM:
    case TextureFormat::RGBA8_SRGB:
    case TextureFormat::BGRA8_SRGB:
    case TextureFormat::RG16_FLOAT:
    case TextureFormat::D32_FLOAT: return 4;
    case TextureFormat::RGBA16_FLOAT: return 8;
    case TextureFormat::RGBA32_FLOAT: return 16;
    default: return 4;
    }
}

std::uint32_t ComputeMipCount(std::uint32_t w, std::uint32_t h, std::uint32_t requested) {
    if (requested > 0) {
        return requested;
    }
    const std::uint32_t maxDim = std::max(w, h);
    return maxDim > 0 ? static_cast<std::uint32_t>(std::floor(std::log2(maxDim))) + 1U : 1U;
}

class VulkanBuffer final : public IBuffer {
public:
    VulkanBuffer(VmaAllocator allocator, const BufferDesc& desc)
        : m_allocator(allocator), m_size(desc.size), m_cpuVisible(desc.cpuVisible) {
        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size = std::max<std::uint64_t>(desc.size, 16ULL);

        VkBufferUsageFlags usage = 0;
        if (HasFlag(desc.usage, BufferUsage::Vertex)) {
            usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        }
        if (HasFlag(desc.usage, BufferUsage::Index)) {
            usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        }
        if (HasFlag(desc.usage, BufferUsage::Uniform)) {
            usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        }
        if (HasFlag(desc.usage, BufferUsage::Storage)) {
            usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        }
        if (HasFlag(desc.usage, BufferUsage::TransferSrc)) {
            usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        }
        if (HasFlag(desc.usage, BufferUsage::TransferDst)) {
            usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        }
        bufInfo.usage = usage;

        VmaAllocationCreateInfo allocInfo{};
        if (desc.cpuVisible) {
            allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
            allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                              VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT |
                              VMA_ALLOCATION_CREATE_MAPPED_BIT;
            if (HasFlag(desc.usage, BufferUsage::TransferDst)) {
                allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                  VMA_ALLOCATION_CREATE_MAPPED_BIT;
            }
        } else {
            allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        }

        VmaAllocationInfo outInfo{};
        vmaCreateBuffer(m_allocator, &bufInfo, &allocInfo, &m_buffer, &m_allocation, &outInfo);
        m_mappedData = outInfo.pMappedData;
    }

    ~VulkanBuffer() override {
        if (m_buffer != VK_NULL_HANDLE) {
            vmaDestroyBuffer(m_allocator, m_buffer, m_allocation);
        }
    }

    std::uint64_t GetSize() const override { return m_size; }

    bool Update(const void* data, std::uint64_t size, std::uint64_t offset) override {
        if (!m_cpuVisible || data == nullptr || offset + size > m_size) {
            return false;
        }
        if (m_mappedData != nullptr) {
            std::memcpy(static_cast<std::uint8_t*>(m_mappedData) + offset, data, size);
            vmaFlushAllocation(m_allocator, m_allocation, offset, size);
            return true;
        }
        void* ptr = Map();
        if (ptr == nullptr) {
            return false;
        }
        std::memcpy(static_cast<std::uint8_t*>(ptr) + offset, data, size);
        Unmap();
        return true;
    }

    void* Map() override {
        if (!m_cpuVisible) {
            return nullptr;
        }
        if (m_mappedData != nullptr) {
            vmaInvalidateAllocation(m_allocator, m_allocation, 0, m_size);
            return m_mappedData;
        }
        void* ptr = nullptr;
        vmaMapMemory(m_allocator, m_allocation, &ptr);
        return ptr;
    }

    void Unmap() override {
        if (m_mappedData == nullptr) {
            vmaUnmapMemory(m_allocator, m_allocation);
        } else {
            vmaFlushAllocation(m_allocator, m_allocation, 0, m_size);
        }
    }

    VkBuffer Handle() const { return m_buffer; }

private:
    VmaAllocator m_allocator{VK_NULL_HANDLE};
    VkBuffer m_buffer{VK_NULL_HANDLE};
    VmaAllocation m_allocation{VK_NULL_HANDLE};
    std::uint64_t m_size{0};
    bool m_cpuVisible{false};
    void* m_mappedData{nullptr};
};

class VulkanTexture final : public ITexture {
public:
    VulkanTexture(VkDevice device,
                  VmaAllocator allocator,
                  const TextureDesc& desc,
                  bool anisotropySupported,
                  float maxDeviceAnisotropy)
        : m_device(device),
          m_allocator(allocator),
          m_width(desc.width),
          m_height(desc.height),
          m_mipLevels(desc.sampleCount > 1U ? 1U
                                            : ComputeMipCount(desc.width, desc.height, desc.mipLevels)),
          m_layerCount(desc.isCubemap ? 6U : (desc.isArray ? std::max(1U, desc.arrayLayers) : 1U)),
          m_sampleCount(std::clamp(desc.sampleCount, 1U, 64U)),
          m_format(desc.format),
          m_sampled(HasFlag(desc.usage, TextureUsage::Sampled)) {
        VkImageCreateInfo imgInfo{};
        imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imgInfo.imageType = VK_IMAGE_TYPE_2D;
        imgInfo.extent = {desc.width, desc.height, 1};
        imgInfo.mipLevels = m_mipLevels;
        imgInfo.arrayLayers = m_layerCount;
        imgInfo.format = ToVkFormat(desc.format);
        imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imgInfo.samples = ToVkSampleCount(m_sampleCount);
        if (desc.isCubemap) {
            imgInfo.flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
        }

        VkImageUsageFlags usage = 0;
        if (HasFlag(desc.usage, TextureUsage::Sampled)) {
            usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        }
        if (HasFlag(desc.usage, TextureUsage::ColorAttachment)) {
            usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        }
        if (HasFlag(desc.usage, TextureUsage::DepthStencilAttachment)) {
            usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        }
        if (HasFlag(desc.usage, TextureUsage::TransferSrc) || m_mipLevels > 1) {
            usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        }
        if (HasFlag(desc.usage, TextureUsage::TransferDst) || m_mipLevels > 1) {
            usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        }
        imgInfo.usage = usage;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vmaCreateImage(m_allocator, &imgInfo, &allocInfo, &m_image, &m_allocation, nullptr);

        VkImageViewCreateInfo ivInfo{};
        ivInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivInfo.image = m_image;
        ivInfo.viewType = desc.isCubemap
                              ? VK_IMAGE_VIEW_TYPE_CUBE
                              : (desc.isArray ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D);
        ivInfo.format = ToVkFormat(desc.format);
        ivInfo.subresourceRange.aspectMask =
            IsDepthFormat(desc.format) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        ivInfo.subresourceRange.levelCount = m_mipLevels;
        ivInfo.subresourceRange.layerCount = m_layerCount;
        vkCreateImageView(m_device, &ivInfo, nullptr, &m_view);

        VkSamplerCreateInfo sampInfo{};
        sampInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampInfo.magFilter =
            (desc.nearestFilter || desc.magNearest) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        sampInfo.minFilter = desc.nearestFilter ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        sampInfo.mipmapMode =
            desc.nearestFilter ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;

        if (IsDepthFormat(desc.format)) {
            sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            sampInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        } else if (desc.clampToEdge || desc.isCubemap) {
            sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        } else {
            sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        }

        sampInfo.maxLod = static_cast<float>(m_mipLevels);
        if (anisotropySupported && !desc.nearestFilter && !IsDepthFormat(desc.format) &&
            m_sampleCount <= 1U && desc.maxAnisotropy > 1.0f && maxDeviceAnisotropy > 1.0f) {
            sampInfo.anisotropyEnable = VK_TRUE;
            sampInfo.maxAnisotropy = std::min(desc.maxAnisotropy, maxDeviceAnisotropy);
        }
        vkCreateSampler(m_device, &sampInfo, nullptr, &m_sampler);
    }

    ~VulkanTexture() override {
        if (m_sampler != VK_NULL_HANDLE) {
            vkDestroySampler(m_device, m_sampler, nullptr);
        }
        if (m_view != VK_NULL_HANDLE) {
            vkDestroyImageView(m_device, m_view, nullptr);
        }
        if (m_image != VK_NULL_HANDLE) {
            vmaDestroyImage(m_allocator, m_image, m_allocation);
        }
    }

    std::uint32_t GetWidth() const override { return m_width; }
    std::uint32_t GetHeight() const override { return m_height; }
    std::uint32_t GetMipLevels() const override { return m_mipLevels; }
    TextureFormat GetFormat() const override { return m_format; }
    bool IsSampled() const override { return m_sampled; }

    std::uint32_t LayerCount() const { return m_layerCount; }
    std::uint32_t SampleCount() const { return m_sampleCount; }
    VkImage Image() const { return m_image; }
    VkImageView View() const { return m_view; }
    VkSampler Sampler() const { return m_sampler; }

private:
    VkDevice m_device{VK_NULL_HANDLE};
    VmaAllocator m_allocator{VK_NULL_HANDLE};
    VkImage m_image{VK_NULL_HANDLE};
    VmaAllocation m_allocation{VK_NULL_HANDLE};
    VkImageView m_view{VK_NULL_HANDLE};
    VkSampler m_sampler{VK_NULL_HANDLE};
    std::uint32_t m_width{1};
    std::uint32_t m_height{1};
    std::uint32_t m_mipLevels{1};
    std::uint32_t m_layerCount{1};
    std::uint32_t m_sampleCount{1};
    TextureFormat m_format{TextureFormat::RGBA8_UNORM};
    bool m_sampled{true};
};

class VulkanPipeline final : public IPipeline {
public:
    VulkanPipeline(VkDevice device, const PipelineDesc& desc, bool wireframeSupported) : m_device(device) {
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        for (std::uint32_t i = 0; i < desc.uniformBufferBindings; ++i) {
            VkDescriptorSetLayoutBinding b{};
            b.binding = i;
            b.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            b.descriptorCount = 1;
            b.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            bindings.push_back(b);
        }
        for (std::uint32_t i = 0; i < desc.textureBindings; ++i) {
            VkDescriptorSetLayoutBinding b{};
            b.binding = 4 + i;
            b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b.descriptorCount = 1;
            b.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            bindings.push_back(b);
        }
        for (std::uint32_t i = 0; i < desc.storageBufferBindings; ++i) {
            VkDescriptorSetLayoutBinding b{};
            b.binding = 16 + i;
            b.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            b.descriptorCount = 1;
            b.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            bindings.push_back(b);
        }

        VkDescriptorSetLayoutCreateInfo dslInfo{};
        dslInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        dslInfo.bindingCount = static_cast<std::uint32_t>(bindings.size());
        dslInfo.pBindings = bindings.data();
        vkCreateDescriptorSetLayout(m_device, &dslInfo, nullptr, &m_descriptorSetLayout);

        VkPushConstantRange pcRange{};
        pcRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        pcRange.size = desc.pushConstantSize;

        VkPipelineLayoutCreateInfo plInfo{};
        plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plInfo.setLayoutCount = 1;
        plInfo.pSetLayouts = &m_descriptorSetLayout;
        if (desc.pushConstantSize > 0) {
            plInfo.pushConstantRangeCount = 1;
            plInfo.pPushConstantRanges = &pcRange;
        }
        vkCreatePipelineLayout(m_device, &plInfo, nullptr, &m_layout);

        CreateCompatibleRenderPass(desc.colorFormat, desc.depthFormat, desc.sampleCount,
                                   desc.hasResolve);

        VkShaderModule vert = CreateShaderModule(desc.vertexSpirv);
        VkShaderModule frag = CreateShaderModule(desc.fragmentSpirv);

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vert;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = frag;
        stages[1].pName = "main";

        VkVertexInputBindingDescription bindingDesc{};
        bindingDesc.binding = 0;
        bindingDesc.stride = desc.vertexLayout.stride;
        bindingDesc.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        std::vector<VkVertexInputAttributeDescription> attrDescs;
        for (const auto& a : desc.vertexLayout.attributes) {
            VkVertexInputAttributeDescription ad{};
            ad.location = a.location;
            ad.binding = 0;
            ad.format = ToVkVertexFormat(a.format);
            ad.offset = a.offset;
            attrDescs.push_back(ad);
        }

        VkPipelineVertexInputStateCreateInfo vertexInput{};
        vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        if (desc.vertexLayout.stride > 0) {
            vertexInput.vertexBindingDescriptionCount = 1;
            vertexInput.pVertexBindingDescriptions = &bindingDesc;
            vertexInput.vertexAttributeDescriptionCount =
                static_cast<std::uint32_t>(attrDescs.size());
            vertexInput.pVertexAttributeDescriptions = attrDescs.data();
        }

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = desc.topology == PrimitiveTopology::LineList
                                     ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST
                                     : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.polygonMode =
            (desc.wireframe && wireframeSupported) ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
        rasterizer.lineWidth = 1.0f;
        rasterizer.cullMode = ToVkCullMode(desc.cullMode);
        rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        if (desc.depthBiasConstant != 0.0f || desc.depthBiasSlope != 0.0f) {
            rasterizer.depthBiasEnable = VK_TRUE;
            rasterizer.depthBiasConstantFactor = desc.depthBiasConstant;
            rasterizer.depthBiasSlopeFactor = desc.depthBiasSlope;
        }

        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.rasterizationSamples = ToVkSampleCount(desc.sampleCount);
        if (desc.alphaToCoverage && desc.sampleCount > 1U) {
            multisampling.alphaToCoverageEnable = VK_TRUE;
        }

        VkPipelineDepthStencilStateCreateInfo depthStencil{};
        depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthTestEnable = desc.depthTest ? VK_TRUE : VK_FALSE;
        depthStencil.depthWriteEnable = desc.depthWrite ? VK_TRUE : VK_FALSE;
        depthStencil.depthCompareOp = ToVkCompareOp(desc.depthCompare);

        VkPipelineColorBlendAttachmentState blendAttach{};
        blendAttach.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        if (desc.blendMode == BlendMode::AlphaBlend) {
            blendAttach.blendEnable = VK_TRUE;
            blendAttach.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            blendAttach.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blendAttach.colorBlendOp = VK_BLEND_OP_ADD;
            blendAttach.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAttach.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blendAttach.alphaBlendOp = VK_BLEND_OP_ADD;
        } else if (desc.blendMode == BlendMode::Additive) {
            blendAttach.blendEnable = VK_TRUE;
            blendAttach.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            blendAttach.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAttach.colorBlendOp = VK_BLEND_OP_ADD;
            blendAttach.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAttach.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAttach.alphaBlendOp = VK_BLEND_OP_ADD;
        }

        VkPipelineColorBlendStateCreateInfo colorBlend{};
        colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        if (desc.colorFormat != TextureFormat::Unknown) {
            colorBlend.attachmentCount = 1;
            colorBlend.pAttachments = &blendAttach;
        }

        VkDynamicState dynStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynState{};
        dynState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynState.dynamicStateCount = 2;
        dynState.pDynamicStates = dynStates;

        VkGraphicsPipelineCreateInfo pipeInfo{};
        pipeInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipeInfo.stageCount = 2;
        pipeInfo.pStages = stages;
        pipeInfo.pVertexInputState = &vertexInput;
        pipeInfo.pInputAssemblyState = &inputAssembly;
        pipeInfo.pViewportState = &viewportState;
        pipeInfo.pRasterizationState = &rasterizer;
        pipeInfo.pMultisampleState = &multisampling;
        pipeInfo.pDepthStencilState = &depthStencil;
        pipeInfo.pColorBlendState = &colorBlend;
        pipeInfo.pDynamicState = &dynState;
        pipeInfo.layout = m_layout;
        pipeInfo.renderPass = m_compatibleRenderPass;

        vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipeInfo, nullptr, &m_pipeline);

        vkDestroyShaderModule(m_device, vert, nullptr);
        vkDestroyShaderModule(m_device, frag, nullptr);
    }

    ~VulkanPipeline() override {
        if (m_pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(m_device, m_pipeline, nullptr);
        }
        if (m_compatibleRenderPass != VK_NULL_HANDLE) {
            vkDestroyRenderPass(m_device, m_compatibleRenderPass, nullptr);
        }
        if (m_layout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(m_device, m_layout, nullptr);
        }
        if (m_descriptorSetLayout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(m_device, m_descriptorSetLayout, nullptr);
        }
    }

    VkPipeline Handle() const { return m_pipeline; }
    VkPipelineLayout Layout() const { return m_layout; }
    VkDescriptorSetLayout DescriptorSetLayout() const { return m_descriptorSetLayout; }

private:
    VkShaderModule CreateShaderModule(std::span<const std::uint32_t> code) {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = code.size() * sizeof(std::uint32_t);
        info.pCode = code.data();
        VkShaderModule mod = VK_NULL_HANDLE;
        vkCreateShaderModule(m_device, &info, nullptr, &mod);
        return mod;
    }

    void CreateCompatibleRenderPass(TextureFormat colorFmt,
                                    TextureFormat depthFmt,
                                    std::uint32_t sampleCount,
                                    bool hasResolve) {
        std::vector<VkAttachmentDescription> attachments;
        VkAttachmentReference colorRef{};
        VkAttachmentReference depthRef{};
        VkAttachmentReference resolveRef{};
        const bool hasColor = colorFmt != TextureFormat::Unknown;
        const bool hasDepth = depthFmt != TextureFormat::Unknown;
        const VkSampleCountFlagBits vkSamples = ToVkSampleCount(sampleCount);

        if (hasColor) {
            VkAttachmentDescription c{};
            c.format = ToVkFormat(colorFmt);
            c.samples = vkSamples;
            c.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            c.storeOp =
                hasResolve ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
            c.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            c.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colorRef = {static_cast<std::uint32_t>(attachments.size()),
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            attachments.push_back(c);
        }
        if (hasDepth) {
            VkAttachmentDescription d{};
            d.format = ToVkFormat(depthFmt);
            d.samples = vkSamples;
            d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            d.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            d.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depthRef = {static_cast<std::uint32_t>(attachments.size()),
                        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
            attachments.push_back(d);
        }
        const bool useResolve = hasColor && hasResolve && sampleCount > 1U;
        if (useResolve) {
            VkAttachmentDescription r{};
            r.format = ToVkFormat(colorFmt);
            r.samples = VK_SAMPLE_COUNT_1_BIT;
            r.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            r.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            r.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            r.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            resolveRef = {static_cast<std::uint32_t>(attachments.size()),
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            attachments.push_back(r);
        }

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        if (hasColor) {
            subpass.colorAttachmentCount = 1;
            subpass.pColorAttachments = &colorRef;
        }
        if (hasDepth) {
            subpass.pDepthStencilAttachment = &depthRef;
        }
        if (useResolve) {
            subpass.pResolveAttachments = &resolveRef;
        }

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = static_cast<std::uint32_t>(attachments.size());
        rpInfo.pAttachments = attachments.data();
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &subpass;

        vkCreateRenderPass(m_device, &rpInfo, nullptr, &m_compatibleRenderPass);
    }

    VkDevice m_device{VK_NULL_HANDLE};
    VkDescriptorSetLayout m_descriptorSetLayout{VK_NULL_HANDLE};
    VkPipelineLayout m_layout{VK_NULL_HANDLE};
    VkRenderPass m_compatibleRenderPass{VK_NULL_HANDLE};
    VkPipeline m_pipeline{VK_NULL_HANDLE};
};

class VulkanSwapchain final : public ISwapchain {
public:
    VulkanSwapchain(VkPhysicalDevice physDevice,
                    VkDevice device,
                    VkSurfaceKHR surface,
                    std::uint32_t width,
                    std::uint32_t height)
        : m_physicalDevice(physDevice),
          m_device(device),
          m_surface(surface),
          m_width(width),
          m_height(height) {
        Create();
    }

    ~VulkanSwapchain() override { Cleanup(); }

    std::uint32_t GetWidth() const override { return m_extent.width; }
    std::uint32_t GetHeight() const override { return m_extent.height; }
    TextureFormat GetFormat() const override { return FromVkFormat(m_vkFormat); }

    void Resize(std::uint32_t width, std::uint32_t height) override {
        if (width == 0 || height == 0) {
            return;
        }
        m_width = width;
        m_height = height;
        vkDeviceWaitIdle(m_device);
        Cleanup();
        Create();
    }

    bool Acquire(VkSemaphore signalSem) {
        const VkResult res = vkAcquireNextImageKHR(m_device, m_swapchain, UINT64_MAX, signalSem,
                                                   VK_NULL_HANDLE, &m_currentImage);
        if (res == VK_ERROR_OUT_OF_DATE_KHR) {
            Resize(m_width, m_height);
            return false;
        }
        return res == VK_SUCCESS || res == VK_SUBOPTIMAL_KHR;
    }

    VkSwapchainKHR Handle() const { return m_swapchain; }
    std::uint32_t CurrentImageIndex() const { return m_currentImage; }
    VkImageView CurrentImageView() const { return m_imageViews[m_currentImage]; }
    VkFormat VkFmt() const { return m_vkFormat; }

private:
    void Create() {
        VkSurfaceCapabilitiesKHR caps{};
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_physicalDevice, m_surface, &caps);

        std::uint32_t fmtCount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(fmtCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, formats.data());

        VkSurfaceFormatKHR chosen = formats[0];
        for (const auto& f : formats) {
            if ((f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                chosen = f;
                break;
            }
        }
        m_vkFormat = chosen.format;
        m_extent = caps.currentExtent;
        if (m_extent.width == UINT32_MAX) {
            m_extent.width = std::clamp(m_width, caps.minImageExtent.width, caps.maxImageExtent.width);
            m_extent.height =
                std::clamp(m_height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        m_extent.width = std::max(1U, m_extent.width);
        m_extent.height = std::max(1U, m_extent.height);

        std::uint32_t imgCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount) {
            imgCount = caps.maxImageCount;
        }

        VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        const VkCompositeAlphaFlagBitsKHR preferredAlphas[] = {
            VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
            VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
            VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
        };
        for (const auto candidate : preferredAlphas) {
            if ((caps.supportedCompositeAlpha & candidate) != 0) {
                compositeAlpha = candidate;
                break;
            }
        }

        VkSwapchainCreateInfoKHR scInfo{};
        scInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        scInfo.surface = m_surface;
        scInfo.minImageCount = imgCount;
        scInfo.imageFormat = chosen.format;
        scInfo.imageColorSpace = chosen.colorSpace;
        scInfo.imageExtent = m_extent;
        scInfo.imageArrayLayers = 1;
        scInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        scInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        scInfo.preTransform = caps.currentTransform;
        scInfo.compositeAlpha = compositeAlpha;
        scInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        scInfo.clipped = VK_TRUE;

        vkCreateSwapchainKHR(m_device, &scInfo, nullptr, &m_swapchain);

        std::uint32_t count = 0;
        vkGetSwapchainImagesKHR(m_device, m_swapchain, &count, nullptr);
        std::vector<VkImage> images(count);
        vkGetSwapchainImagesKHR(m_device, m_swapchain, &count, images.data());

        m_imageViews.resize(count);
        for (std::size_t i = 0; i < count; ++i) {
            VkImageViewCreateInfo ivInfo{};
            ivInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            ivInfo.image = images[i];
            ivInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            ivInfo.format = m_vkFormat;
            ivInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            ivInfo.subresourceRange.levelCount = 1;
            ivInfo.subresourceRange.layerCount = 1;
            vkCreateImageView(m_device, &ivInfo, nullptr, &m_imageViews[i]);
        }
    }

    void Cleanup() {
        for (auto iv : m_imageViews) {
            vkDestroyImageView(m_device, iv, nullptr);
        }
        m_imageViews.clear();
        if (m_swapchain != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
            m_swapchain = VK_NULL_HANDLE;
        }
    }

    VkPhysicalDevice m_physicalDevice{VK_NULL_HANDLE};
    VkDevice m_device{VK_NULL_HANDLE};
    VkSurfaceKHR m_surface{VK_NULL_HANDLE};
    VkSwapchainKHR m_swapchain{VK_NULL_HANDLE};
    VkFormat m_vkFormat{VK_FORMAT_B8G8R8A8_SRGB};
    VkExtent2D m_extent{};
    std::vector<VkImageView> m_imageViews;
    std::uint32_t m_width{1280};
    std::uint32_t m_height{720};
    std::uint32_t m_currentImage{0};
};

class VulkanCommandList final : public ICommandList {
public:
    VulkanCommandList(VkDevice device, VkCommandPool pool, VkDescriptorPool descPool)
        : m_device(device), m_pool(pool), m_descriptorPool(descPool) {
        VkCommandBufferAllocateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        info.commandPool = m_pool;
        info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        info.commandBufferCount = 1;
        vkAllocateCommandBuffers(m_device, &info, &m_cmd);
    }

    ~VulkanCommandList() override {
        CleanupPassObjects();
        if (m_cmd != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(m_device, m_pool, 1, &m_cmd);
        }
    }

    void Begin() override {
        CleanupPassObjects();
        m_drawCalls = 0;
        m_triangles = 0;
        vkResetCommandBuffer(m_cmd, 0);
        VkCommandBufferBeginInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(m_cmd, &info);
    }

    void End() override { vkEndCommandBuffer(m_cmd); }

    void BeginRenderPass(ISwapchain* swapchain,
                         ITexture* colorTarget,
                         ITexture* depthTarget,
                         const ClearValue& clear,
                         bool loadColor,
                         ITexture* resolveColor) override {
        std::vector<VkAttachmentDescription> attachments;
        std::vector<VkImageView> views;
        std::vector<VkClearValue> clears;
        VkAttachmentReference colorRef{};
        VkAttachmentReference depthRef{};
        VkAttachmentReference resolveRef{};
        std::uint32_t width = 0;
        std::uint32_t height = 0;

        const bool hasSwapchain = swapchain != nullptr;
        const bool hasColor = hasSwapchain || colorTarget != nullptr;
        const bool hasDepth = depthTarget != nullptr;
        bool useResolve = false;
        TextureFormat resolveFmt = TextureFormat::Unknown;

        if (hasColor) {
            VkAttachmentDescription c{};
            if (hasSwapchain) {
                auto* sc = static_cast<VulkanSwapchain*>(swapchain);
                c.format = sc->VkFmt();
                c.samples = VK_SAMPLE_COUNT_1_BIT;
                c.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
                views.push_back(sc->CurrentImageView());
                width = sc->GetWidth();
                height = sc->GetHeight();
            } else {
                auto* ct = static_cast<VulkanTexture*>(colorTarget);
                c.format = ToVkFormat(ct->GetFormat());
                c.samples = ToVkSampleCount(ct->SampleCount());
                useResolve = (resolveColor != nullptr && ct->SampleCount() > 1U);
                resolveFmt = ct->GetFormat();
                c.finalLayout = useResolve ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                           : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                views.push_back(ct->View());
                width = ct->GetWidth();
                height = ct->GetHeight();
            }
            c.loadOp = loadColor ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
            c.storeOp =
                useResolve ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
            if (loadColor) {
                c.initialLayout = hasSwapchain ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
                                               : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            } else {
                c.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            }
            colorRef = {static_cast<std::uint32_t>(attachments.size()),
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            attachments.push_back(c);

            VkClearValue cv{};
            cv.color = {{clear.r, clear.g, clear.b, clear.a}};
            clears.push_back(cv);
        }

        if (hasDepth) {
            auto* dt = static_cast<VulkanTexture*>(depthTarget);
            VkAttachmentDescription d{};
            d.format = ToVkFormat(dt->GetFormat());
            d.samples = ToVkSampleCount(dt->SampleCount());
            d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            d.storeOp = (useResolve && !dt->IsSampled()) ? VK_ATTACHMENT_STORE_OP_DONT_CARE
                                                         : VK_ATTACHMENT_STORE_OP_STORE;
            d.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            d.finalLayout = dt->IsSampled() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                            : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depthRef = {static_cast<std::uint32_t>(attachments.size()),
                        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
            attachments.push_back(d);
            views.push_back(dt->View());
            if (width == 0) {
                width = dt->GetWidth();
                height = dt->GetHeight();
            }
            VkClearValue dv{};
            dv.depthStencil = {clear.depth, 0};
            clears.push_back(dv);
        }

        if (useResolve) {
            auto* rt = static_cast<VulkanTexture*>(resolveColor);
            VkAttachmentDescription r{};
            r.format = ToVkFormat(resolveFmt);
            r.samples = VK_SAMPLE_COUNT_1_BIT;
            r.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            r.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            r.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            r.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            resolveRef = {static_cast<std::uint32_t>(attachments.size()),
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            attachments.push_back(r);
            views.push_back(rt->View());
            clears.push_back({});
        }

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        if (hasColor) {
            subpass.colorAttachmentCount = 1;
            subpass.pColorAttachments = &colorRef;
        }
        if (hasDepth) {
            subpass.pDepthStencilAttachment = &depthRef;
        }
        if (useResolve) {
            subpass.pResolveAttachments = &resolveRef;
        }

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                               VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                               VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                               VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                               VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = static_cast<std::uint32_t>(attachments.size());
        rpInfo.pAttachments = attachments.data();
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &subpass;
        rpInfo.dependencyCount = static_cast<std::uint32_t>(deps.size());
        rpInfo.pDependencies = deps.data();

        VkRenderPass rp = VK_NULL_HANDLE;
        vkCreateRenderPass(m_device, &rpInfo, nullptr, &rp);
        m_tempRenderPasses.push_back(rp);

        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = rp;
        fbInfo.attachmentCount = static_cast<std::uint32_t>(views.size());
        fbInfo.pAttachments = views.data();
        fbInfo.width = width;
        fbInfo.height = height;
        fbInfo.layers = 1;

        VkFramebuffer fb = VK_NULL_HANDLE;
        vkCreateFramebuffer(m_device, &fbInfo, nullptr, &fb);
        m_tempFramebuffers.push_back(fb);

        VkRenderPassBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        beginInfo.renderPass = rp;
        beginInfo.framebuffer = fb;
        beginInfo.renderArea.extent = {width, height};
        beginInfo.clearValueCount = static_cast<std::uint32_t>(clears.size());
        beginInfo.pClearValues = clears.data();

        vkCmdBeginRenderPass(m_cmd, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
    }

    void EndRenderPass() override { vkCmdEndRenderPass(m_cmd); }

    void SetViewport(float x, float y, float width, float height) override {
        VkViewport vp{x, y, width, height, 0.0f, 1.0f};
        vkCmdSetViewport(m_cmd, 0, 1, &vp);
    }

    void SetScissor(std::int32_t x,
                    std::int32_t y,
                    std::uint32_t width,
                    std::uint32_t height) override {
        VkRect2D sc{{x, y}, {width, height}};
        vkCmdSetScissor(m_cmd, 0, 1, &sc);
    }

    void BindPipeline(IPipeline* pipeline) override {
        m_boundPipeline = static_cast<VulkanPipeline*>(pipeline);
        vkCmdBindPipeline(m_cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_boundPipeline->Handle());
        m_boundUniforms.clear();
        m_boundTextures.clear();
        m_boundStorage.clear();
    }

    void BindVertexBuffer(IBuffer* buffer, std::uint32_t slot, std::uint64_t offset) override {
        auto* buf = static_cast<VulkanBuffer*>(buffer);
        VkBuffer handle = buf->Handle();
        vkCmdBindVertexBuffers(m_cmd, slot, 1, &handle, &offset);
    }

    void BindIndexBuffer(IBuffer* buffer, std::uint64_t offset, bool index16) override {
        auto* buf = static_cast<VulkanBuffer*>(buffer);
        vkCmdBindIndexBuffer(m_cmd, buf->Handle(), offset,
                             index16 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
    }

    void BindUniformBuffer(std::uint32_t binding,
                           IBuffer* buffer,
                           std::uint64_t offset,
                           std::uint64_t size) override {
        auto* buf = static_cast<VulkanBuffer*>(buffer);
        const std::uint64_t range = size == 0 ? buf->GetSize() - offset : size;
        for (auto& existing : m_boundUniforms) {
            if (existing.binding == binding) {
                existing = {binding, buf->Handle(), offset, range};
                return;
            }
        }
        m_boundUniforms.push_back({binding, buf->Handle(), offset, range});
    }

    void BindStorageBuffer(std::uint32_t binding,
                           IBuffer* buffer,
                           std::uint64_t offset,
                           std::uint64_t size) override {
        auto* buf = static_cast<VulkanBuffer*>(buffer);
        const std::uint64_t range = size == 0 ? buf->GetSize() - offset : size;
        const std::uint32_t actualBinding = 16U + binding;
        for (auto& existing : m_boundStorage) {
            if (existing.binding == actualBinding) {
                existing = {actualBinding, buf->Handle(), offset, range};
                return;
            }
        }
        m_boundStorage.push_back({actualBinding, buf->Handle(), offset, range});
    }

    void BindTexture(std::uint32_t binding, ITexture* texture) override {
        auto* tex = static_cast<VulkanTexture*>(texture);
        const std::uint32_t actualBinding = 4U + binding;
        for (auto& existing : m_boundTextures) {
            if (existing.binding == actualBinding) {
                existing = {actualBinding, tex->View(), tex->Sampler()};
                return;
            }
        }
        m_boundTextures.push_back({actualBinding, tex->View(), tex->Sampler()});
    }

    void PushConstants(ShaderStage /*stage*/,
                       std::uint32_t offset,
                       std::uint32_t size,
                       const void* data) override {
        if (m_boundPipeline != nullptr) {
            vkCmdPushConstants(m_cmd, m_boundPipeline->Layout(),
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, offset,
                               size, data);
        }
    }

    void Draw(std::uint32_t vertexCount,
              std::uint32_t instanceCount,
              std::uint32_t firstVertex,
              std::uint32_t firstInstance) override {
        FlushDescriptors();
        vkCmdDraw(m_cmd, vertexCount, instanceCount, firstVertex, firstInstance);
        ++m_drawCalls;
        m_triangles += (vertexCount / 3U) * instanceCount;
    }

    void DrawIndexed(std::uint32_t indexCount,
                     std::uint32_t instanceCount,
                     std::uint32_t firstIndex,
                     std::int32_t vertexOffset,
                     std::uint32_t firstInstance) override {
        FlushDescriptors();
        vkCmdDrawIndexed(m_cmd, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
        ++m_drawCalls;
        m_triangles += (indexCount / 3U) * instanceCount;
    }

    void CopyTextureToBuffer(ITexture* srcTexture, IBuffer* dstBuffer) override {
        CopySubregion(srcTexture, 0, 0, srcTexture->GetWidth(), srcTexture->GetHeight(), dstBuffer);
    }

    void CopyTexturePixelToBuffer(ITexture* srcTexture,
                                  std::uint32_t x,
                                  std::uint32_t y,
                                  IBuffer* dstBuffer) override {
        if (x < srcTexture->GetWidth() && y < srcTexture->GetHeight()) {
            CopySubregion(srcTexture, x, y, 1, 1, dstBuffer);
        }
    }

    std::uint32_t GetDrawCallCount() const override { return m_drawCalls; }
    std::uint32_t GetTriangleCount() const override { return m_triangles; }

    VkCommandBuffer Handle() const { return m_cmd; }

private:
    struct BoundBuffer {
        std::uint32_t binding;
        VkBuffer buffer;
        std::uint64_t offset;
        std::uint64_t range;
    };
    struct BoundTexture {
        std::uint32_t binding;
        VkImageView view;
        VkSampler sampler;
    };

    void CopySubregion(ITexture* srcTexture,
                       std::uint32_t x,
                       std::uint32_t y,
                       std::uint32_t w,
                       std::uint32_t h,
                       IBuffer* dstBuffer) {
        auto* tex = static_cast<VulkanTexture*>(srcTexture);
        auto* buf = static_cast<VulkanBuffer*>(dstBuffer);

        VkImageMemoryBarrier toSrc{};
        toSrc.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toSrc.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toSrc.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        toSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        toSrc.image = tex->Image();
        toSrc.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(m_cmd,
                             VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toSrc);

        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), 0};
        region.imageExtent = {w, h, 1};
        vkCmdCopyImageToBuffer(m_cmd, tex->Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               buf->Handle(), 1, &region);

        VkImageMemoryBarrier toRead{};
        toRead.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toRead.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        toRead.image = tex->Image();
        toRead.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(m_cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                             &toRead);
    }

    void FlushDescriptors() {
        if (m_boundPipeline == nullptr ||
            (m_boundUniforms.empty() && m_boundTextures.empty() && m_boundStorage.empty())) {
            return;
        }
        VkDescriptorSetLayout dsl = m_boundPipeline->DescriptorSetLayout();
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = m_descriptorPool;
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = &dsl;

        VkDescriptorSet set = VK_NULL_HANDLE;
        if (vkAllocateDescriptorSets(m_device, &allocInfo, &set) != VK_SUCCESS) {
            return;
        }
        m_tempDescriptorSets.push_back(set);

        std::vector<VkDescriptorBufferInfo> bufInfos(m_boundUniforms.size() + m_boundStorage.size());
        std::vector<VkDescriptorImageInfo> imgInfos(m_boundTextures.size());
        std::vector<VkWriteDescriptorSet> writes;

        std::size_t bufIdx = 0;
        for (const auto& u : m_boundUniforms) {
            bufInfos[bufIdx] = {u.buffer, u.offset, u.range};
            VkWriteDescriptorSet w{};
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = set;
            w.dstBinding = u.binding;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            w.pBufferInfo = &bufInfos[bufIdx];
            writes.push_back(w);
            ++bufIdx;
        }
        for (const auto& s : m_boundStorage) {
            bufInfos[bufIdx] = {s.buffer, s.offset, s.range};
            VkWriteDescriptorSet w{};
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = set;
            w.dstBinding = s.binding;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w.pBufferInfo = &bufInfos[bufIdx];
            writes.push_back(w);
            ++bufIdx;
        }
        for (std::size_t i = 0; i < m_boundTextures.size(); ++i) {
            imgInfos[i] = {m_boundTextures[i].sampler, m_boundTextures[i].view,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w{};
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = set;
            w.dstBinding = m_boundTextures[i].binding;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &imgInfos[i];
            writes.push_back(w);
        }

        vkUpdateDescriptorSets(m_device, static_cast<std::uint32_t>(writes.size()), writes.data(),
                               0, nullptr);
        vkCmdBindDescriptorSets(m_cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_boundPipeline->Layout(),
                                0, 1, &set, 0, nullptr);
    }

    void CleanupPassObjects() {
        for (auto fb : m_tempFramebuffers) {
            vkDestroyFramebuffer(m_device, fb, nullptr);
        }
        m_tempFramebuffers.clear();
        for (auto rp : m_tempRenderPasses) {
            vkDestroyRenderPass(m_device, rp, nullptr);
        }
        m_tempRenderPasses.clear();
        if (!m_tempDescriptorSets.empty()) {
            vkFreeDescriptorSets(m_device, m_descriptorPool,
                                 static_cast<std::uint32_t>(m_tempDescriptorSets.size()),
                                 m_tempDescriptorSets.data());
            m_tempDescriptorSets.clear();
        }
    }

    VkDevice m_device{VK_NULL_HANDLE};
    VkCommandPool m_pool{VK_NULL_HANDLE};
    VkDescriptorPool m_descriptorPool{VK_NULL_HANDLE};
    VkCommandBuffer m_cmd{VK_NULL_HANDLE};
    VulkanPipeline* m_boundPipeline{nullptr};
    std::vector<BoundBuffer> m_boundUniforms;
    std::vector<BoundBuffer> m_boundStorage;
    std::vector<BoundTexture> m_boundTextures;
    std::vector<VkRenderPass> m_tempRenderPasses;
    std::vector<VkFramebuffer> m_tempFramebuffers;
    std::vector<VkDescriptorSet> m_tempDescriptorSets;
    std::uint32_t m_drawCalls{0};
    std::uint32_t m_triangles{0};
};

class VulkanDevice final : public IGpuDevice {
public:
    bool Init(forge::platform::Window* optionalWindow) {
        if (volkInitialize() != VK_SUCCESS) {
            FORGE_LOG_ERROR("RHI: volkInitialize failed");
            return false;
        }

        std::uint32_t supportedApi = VK_API_VERSION_1_0;
        if (vkEnumerateInstanceVersion != nullptr) {
            std::uint32_t loaderVer = VK_API_VERSION_1_0;
            if (vkEnumerateInstanceVersion(&loaderVer) == VK_SUCCESS) {
                supportedApi = loaderVer;
            }
        }
        const std::uint32_t chosenApi = std::min<std::uint32_t>(supportedApi, VK_API_VERSION_1_2);

        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "Forge Engine";
        appInfo.apiVersion = chosenApi;

        std::vector<const char*> extensions;
        if (optionalWindow != nullptr) {
            extensions = optionalWindow->GetRequiredVulkanExtensions();
        }
#ifdef __APPLE__
        extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
#endif

        VkInstanceCreateInfo instInfo{};
        instInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        instInfo.pApplicationInfo = &appInfo;
        instInfo.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
        instInfo.ppEnabledExtensionNames = extensions.data();
#ifdef __APPLE__
        instInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif

        if (vkCreateInstance(&instInfo, nullptr, &m_instance) != VK_SUCCESS) {
            return false;
        }
        volkLoadInstance(m_instance);

        if (optionalWindow != nullptr) {
            if (!optionalWindow->CreateVulkanSurface(m_instance, &m_surface)) {
                return false;
            }
        }

        if (!SelectPhysicalDevice() || !CreateLogicalDevice()) {
            return false;
        }
        volkLoadDevice(m_device);

        VmaVulkanFunctions vmaFuncs{};
        vmaFuncs.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
        vmaFuncs.vkGetDeviceProcAddr = vkGetDeviceProcAddr;

        VmaAllocatorCreateInfo allocInfo{};
        allocInfo.instance = m_instance;
        allocInfo.physicalDevice = m_physicalDevice;
        allocInfo.device = m_device;
        allocInfo.vulkanApiVersion = chosenApi;
        allocInfo.pVulkanFunctions = &vmaFuncs;
        vmaCreateAllocator(&allocInfo, &m_allocator);

        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = m_queueFamily;
        vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_commandPool);

        std::array<VkDescriptorPoolSize, 3> poolSizes{};
        poolSizes[0] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4096};
        poolSizes[1] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8192};
        poolSizes[2] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1024};
        VkDescriptorPoolCreateInfo dpInfo{};
        dpInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        dpInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        dpInfo.maxSets = 4096;
        dpInfo.poolSizeCount = static_cast<std::uint32_t>(poolSizes.size());
        dpInfo.pPoolSizes = poolSizes.data();
        vkCreateDescriptorPool(m_device, &dpInfo, nullptr, &m_descriptorPool);

        VkSemaphoreCreateInfo semInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
        vkCreateSemaphore(m_device, &semInfo, nullptr, &m_imageAvailable);
        vkCreateSemaphore(m_device, &semInfo, nullptr, &m_renderFinished);

        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
        vkCreateFence(m_device, &fenceInfo, nullptr, &m_submitFence);

        return true;
    }

    ~VulkanDevice() override {
        if (m_device != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(m_device);
            if (m_submitFence != VK_NULL_HANDLE) {
                vkDestroyFence(m_device, m_submitFence, nullptr);
            }
            if (m_renderFinished != VK_NULL_HANDLE) {
                vkDestroySemaphore(m_device, m_renderFinished, nullptr);
            }
            if (m_imageAvailable != VK_NULL_HANDLE) {
                vkDestroySemaphore(m_device, m_imageAvailable, nullptr);
            }
            if (m_descriptorPool != VK_NULL_HANDLE) {
                vkDestroyDescriptorPool(m_device, m_descriptorPool, nullptr);
            }
            if (m_commandPool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(m_device, m_commandPool, nullptr);
            }
            if (m_allocator != VK_NULL_HANDLE) {
                vmaDestroyAllocator(m_allocator);
            }
            vkDestroyDevice(m_device, nullptr);
        }
        if (m_surface != VK_NULL_HANDLE && m_instance != VK_NULL_HANDLE) {
            vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
        }
        if (m_instance != VK_NULL_HANDLE) {
            vkDestroyInstance(m_instance, nullptr);
        }
    }

    BackendType GetBackendType() const override { return BackendType::Vulkan; }
    const std::string& GetDeviceName() const override { return m_deviceName; }
    bool SupportsWireframe() const override { return m_wireframeSupported; }
    std::uint32_t MaxMsaaSamples() const override { return m_maxMsaaSamples; }
    float MaxAnisotropy() const override { return m_maxAnisotropy; }

    std::unique_ptr<ISwapchain> CreateSwapchain(forge::platform::Window* window) override {
        if (window == nullptr || m_surface == VK_NULL_HANDLE) {
            return nullptr;
        }
        std::uint32_t w = 1280;
        std::uint32_t h = 720;
        window->GetDrawableSize(w, h);
        return std::make_unique<VulkanSwapchain>(m_physicalDevice, m_device, m_surface, w, h);
    }

    std::unique_ptr<IBuffer> CreateBuffer(const BufferDesc& desc,
                                          const void* initialData) override {
        if (initialData == nullptr || desc.cpuVisible) {
            auto buf = std::make_unique<VulkanBuffer>(m_allocator, desc);
            if (initialData != nullptr) {
                buf->Update(initialData, desc.size, 0);
            }
            return buf;
        }

        BufferDesc gpuDesc = desc;
        gpuDesc.usage = gpuDesc.usage | BufferUsage::TransferDst;
        auto dstBuf = std::make_unique<VulkanBuffer>(m_allocator, gpuDesc);

        BufferDesc stageDesc{desc.size, BufferUsage::TransferSrc, true};
        VulkanBuffer staging(m_allocator, stageDesc);
        staging.Update(initialData, desc.size, 0);

        ExecuteImmediate([&](VkCommandBuffer cmd) {
            VkBufferCopy copy{0, 0, desc.size};
            vkCmdCopyBuffer(cmd, staging.Handle(), dstBuf->Handle(), 1, &copy);
        });
        return dstBuf;
    }

    std::unique_ptr<ITexture> CreateTexture(const TextureDesc& desc,
                                            const void* initialData) override {
        if (initialData == nullptr) {
            return CreateTextureSubresources(desc, {});
        }
        const std::uint64_t byteSize =
            static_cast<std::uint64_t>(desc.width) * desc.height * BytesPerPixel(desc.format);
        TextureSubresourceData sub{initialData, 0, 0, byteSize};
        return CreateTextureSubresources(desc, std::span<const TextureSubresourceData>(&sub, 1));
    }

    std::unique_ptr<ITexture> CreateTextureSubresources(
        const TextureDesc& desc,
        std::span<const TextureSubresourceData> subresources) override {
        TextureDesc actualDesc = desc;
        if (!subresources.empty()) {
            actualDesc.usage = actualDesc.usage | TextureUsage::TransferDst;
        }
        auto tex = std::make_unique<VulkanTexture>(m_device, m_allocator, actualDesc,
                                                   m_anisotropySupported, m_maxAnisotropy);

        if (subresources.empty()) {
            return tex;
        }

        std::uint64_t totalBytes = 0;
        for (const auto& s : subresources) {
            totalBytes += s.byteSize;
        }
        VulkanBuffer staging(m_allocator, {totalBytes, BufferUsage::TransferSrc, true});
        std::uint8_t* mapped = static_cast<std::uint8_t*>(staging.Map());
        std::uint64_t cursor = 0;
        std::vector<VkBufferImageCopy> copies;
        copies.reserve(subresources.size());

        bool uploadedAllMips = false;
        for (const auto& s : subresources) {
            std::memcpy(mapped + cursor, s.data, s.byteSize);
            const std::uint32_t mipW = std::max(1U, tex->GetWidth() >> s.mipLevel);
            const std::uint32_t mipH = std::max(1U, tex->GetHeight() >> s.mipLevel);
            VkBufferImageCopy region{};
            region.bufferOffset = cursor;
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, s.mipLevel, s.arrayLayer, 1};
            region.imageExtent = {mipW, mipH, 1};
            copies.push_back(region);
            cursor += s.byteSize;
            if (s.mipLevel > 0) {
                uploadedAllMips = true;
            }
        }
        staging.Unmap();

        ExecuteImmediate([&](VkCommandBuffer cmd) {
            VkImageMemoryBarrier toTransfer{};
            toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            toTransfer.image = tex->Image();
            toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tex->GetMipLevels(), 0,
                                           tex->LayerCount()};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                                 &toTransfer);

            vkCmdCopyBufferToImage(cmd, staging.Handle(), tex->Image(),
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   static_cast<std::uint32_t>(copies.size()), copies.data());

            if (!uploadedAllMips && tex->GetMipLevels() > 1) {
                GenerateMipmaps(cmd, tex->Image(), tex->GetWidth(), tex->GetHeight(),
                                tex->GetMipLevels(), tex->LayerCount());
            } else {
                VkImageMemoryBarrier toRead{};
                toRead.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                toRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                toRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                toRead.image = tex->Image();
                toRead.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tex->GetMipLevels(), 0,
                                           tex->LayerCount()};
                vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                                     nullptr, 1, &toRead);
            }
        });

        return tex;
    }

    std::unique_ptr<IPipeline> CreateGraphicsPipeline(const PipelineDesc& desc) override {
        return std::make_unique<VulkanPipeline>(m_device, desc, m_wireframeSupported);
    }

    std::unique_ptr<ICommandList> CreateCommandList() override {
        return std::make_unique<VulkanCommandList>(m_device, m_commandPool, m_descriptorPool);
    }

    void Submit(ICommandList* cmd, ISwapchain* presentSwapchain) override {
        auto* vkCmd = static_cast<VulkanCommandList*>(cmd);
        VkCommandBuffer rawCmd = vkCmd->Handle();

        if (presentSwapchain != nullptr) {
            auto* sc = static_cast<VulkanSwapchain*>(presentSwapchain);
            if (!sc->Acquire(m_imageAvailable)) {
                return;
            }
            VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            VkSubmitInfo submitInfo{};
            submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submitInfo.waitSemaphoreCount = 1;
            submitInfo.pWaitSemaphores = &m_imageAvailable;
            submitInfo.pWaitDstStageMask = &waitStage;
            submitInfo.commandBufferCount = 1;
            submitInfo.pCommandBuffers = &rawCmd;
            submitInfo.signalSemaphoreCount = 1;
            submitInfo.pSignalSemaphores = &m_renderFinished;

            vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, m_submitFence);

            VkSwapchainKHR swapchainHandle = sc->Handle();
            std::uint32_t idx = sc->CurrentImageIndex();
            VkPresentInfoKHR presentInfo{};
            presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
            presentInfo.waitSemaphoreCount = 1;
            presentInfo.pWaitSemaphores = &m_renderFinished;
            presentInfo.swapchainCount = 1;
            presentInfo.pSwapchains = &swapchainHandle;
            presentInfo.pImageIndices = &idx;
            vkQueuePresentKHR(m_graphicsQueue, &presentInfo);
        } else {
            VkSubmitInfo submitInfo{};
            submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submitInfo.commandBufferCount = 1;
            submitInfo.pCommandBuffers = &rawCmd;
            vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, m_submitFence);
        }

        vkWaitForFences(m_device, 1, &m_submitFence, VK_TRUE, UINT64_MAX);
        vkResetFences(m_device, 1, &m_submitFence);
    }

    void WaitIdle() override { vkDeviceWaitIdle(m_device); }

private:
    void GenerateMipmaps(VkCommandBuffer cmd,
                         VkImage image,
                         std::uint32_t width,
                         std::uint32_t height,
                         std::uint32_t mipLevels,
                         std::uint32_t layers) {
        std::int32_t mipW = static_cast<std::int32_t>(width);
        std::int32_t mipH = static_cast<std::int32_t>(height);

        for (std::uint32_t i = 1; i < mipLevels; ++i) {
            VkImageMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.image = image;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 1, 0, layers};
            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                                 &barrier);

            VkImageBlit blit{};
            blit.srcOffsets[0] = {0, 0, 0};
            blit.srcOffsets[1] = {mipW, mipH, 1};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, layers};
            blit.dstOffsets[0] = {0, 0, 0};
            blit.dstOffsets[1] = {mipW > 1 ? mipW / 2 : 1, mipH > 1 ? mipH / 2 : 1, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, layers};

            vkCmdBlitImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                                 1, &barrier);

            if (mipW > 1) {
                mipW /= 2;
            }
            if (mipH > 1) {
                mipH /= 2;
            }
        }

        VkImageMemoryBarrier lastBarrier{};
        lastBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        lastBarrier.image = image;
        lastBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mipLevels - 1, 1, 0, layers};
        lastBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        lastBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        lastBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        lastBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                             &lastBarrier);
    }

    template <typename Fn>
    void ExecuteImmediate(Fn&& fn) {
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = m_commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        VkCommandBuffer cmd = VK_NULL_HANDLE;
        vkAllocateCommandBuffers(m_device, &allocInfo, &cmd);

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &beginInfo);

        fn(cmd);

        vkEndCommandBuffer(cmd);
        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, m_submitFence);
        vkWaitForFences(m_device, 1, &m_submitFence, VK_TRUE, UINT64_MAX);
        vkResetFences(m_device, 1, &m_submitFence);
        vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmd);
    }

    bool SelectPhysicalDevice() {
        std::uint32_t count = 0;
        vkEnumeratePhysicalDevices(m_instance, &count, nullptr);
        if (count == 0) {
            return false;
        }
        std::vector<VkPhysicalDevice> devices(count);
        vkEnumeratePhysicalDevices(m_instance, &count, devices.data());

        for (auto dev : devices) {
            std::uint32_t qCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, nullptr);
            std::vector<VkQueueFamilyProperties> queues(qCount);
            vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, queues.data());

            for (std::uint32_t i = 0; i < qCount; ++i) {
                if ((queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) {
                    continue;
                }
                if (m_surface != VK_NULL_HANDLE) {
                    VkBool32 present = VK_FALSE;
                    vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, m_surface, &present);
                    if (present != VK_TRUE) {
                        continue;
                    }
                }
                m_physicalDevice = dev;
                m_queueFamily = i;
                VkPhysicalDeviceProperties props{};
                vkGetPhysicalDeviceProperties(dev, &props);
                m_deviceName = props.deviceName;
                VkPhysicalDeviceFeatures feats{};
                vkGetPhysicalDeviceFeatures(dev, &feats);
                m_anisotropySupported = feats.samplerAnisotropy == VK_TRUE;
                m_maxAnisotropy =
                    m_anisotropySupported ? std::min(16.0f, props.limits.maxSamplerAnisotropy) : 1.0f;
                const VkSampleCountFlags sampleCounts =
                    props.limits.framebufferColorSampleCounts &
                    props.limits.framebufferDepthSampleCounts;
                if ((sampleCounts & VK_SAMPLE_COUNT_4_BIT) != 0U) {
                    m_maxMsaaSamples = 4U;
                } else if ((sampleCounts & VK_SAMPLE_COUNT_2_BIT) != 0U) {
                    m_maxMsaaSamples = 2U;
                } else {
                    m_maxMsaaSamples = 1U;
                }
                m_wireframeSupported = feats.fillModeNonSolid == VK_TRUE;
                return true;
            }
        }
        return false;
    }

    bool CreateLogicalDevice() {
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo qInfo{};
        qInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qInfo.queueFamilyIndex = m_queueFamily;
        qInfo.queueCount = 1;
        qInfo.pQueuePriorities = &priority;

        std::vector<const char*> exts;
        if (m_surface != VK_NULL_HANDLE) {
            exts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        }

        VkPhysicalDeviceFeatures enabledFeatures{};
        if (m_anisotropySupported) {
            enabledFeatures.samplerAnisotropy = VK_TRUE;
        }
        if (m_wireframeSupported) {
            enabledFeatures.fillModeNonSolid = VK_TRUE;
        }

        VkDeviceCreateInfo dInfo{};
        dInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dInfo.queueCreateInfoCount = 1;
        dInfo.pQueueCreateInfos = &qInfo;
        dInfo.enabledExtensionCount = static_cast<std::uint32_t>(exts.size());
        dInfo.ppEnabledExtensionNames = exts.data();
        dInfo.pEnabledFeatures = &enabledFeatures;

        if (vkCreateDevice(m_physicalDevice, &dInfo, nullptr, &m_device) != VK_SUCCESS) {
            return false;
        }
        vkGetDeviceQueue(m_device, m_queueFamily, 0, &m_graphicsQueue);
        return true;
    }

    VkInstance m_instance{VK_NULL_HANDLE};
    VkSurfaceKHR m_surface{VK_NULL_HANDLE};
    VkPhysicalDevice m_physicalDevice{VK_NULL_HANDLE};
    VkDevice m_device{VK_NULL_HANDLE};
    VkQueue m_graphicsQueue{VK_NULL_HANDLE};
    std::uint32_t m_queueFamily{0};
    bool m_anisotropySupported{false};
    float m_maxAnisotropy{1.0f};
    std::uint32_t m_maxMsaaSamples{1};
    bool m_wireframeSupported{false};
    VmaAllocator m_allocator{VK_NULL_HANDLE};
    VkCommandPool m_commandPool{VK_NULL_HANDLE};
    VkDescriptorPool m_descriptorPool{VK_NULL_HANDLE};
    VkSemaphore m_imageAvailable{VK_NULL_HANDLE};
    VkSemaphore m_renderFinished{VK_NULL_HANDLE};
    VkFence m_submitFence{VK_NULL_HANDLE};
    std::string m_deviceName{"Unknown Vulkan Device"};
};

} // namespace

std::unique_ptr<IGpuDevice> CreateGpuDevice(BackendType /*preferred*/,
                                            forge::platform::Window* optionalWindow) {
    auto dev = std::make_unique<VulkanDevice>();
    if (!dev->Init(optionalWindow)) {
        return nullptr;
    }
    return dev;
}

} // namespace forge::rhi
