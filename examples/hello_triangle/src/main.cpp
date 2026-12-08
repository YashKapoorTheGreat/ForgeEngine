#include "TriangleShaders.hpp"

#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Log.hpp"
#include "forge/core/Math.hpp"
#include "forge/core/Profiler.hpp"
#include "forge/platform/DynamicLibrary.hpp"
#include "forge/platform/FileSystem.hpp"
#include "forge/platform/Input.hpp"
#include "forge/platform/Window.hpp"

#define VOLK_IMPLEMENTATION
#include <volk.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct TriangleComponent {
    float angle{0.0f};
    float angularSpeed{1.2f};
};

class VulkanTriangleApp {
public:
    bool Init(const forge::platform::Window& window) {
        if (volkInitialize() != VK_SUCCESS) {
            FORGE_LOG_ERROR("Failed to initialize volk (Vulkan loader)");
            return false;
        }

        if (!CreateInstance(window)) {
            return false;
        }
        volkLoadInstance(m_instance);

        if (!window.CreateVulkanSurface(m_instance, &m_surface)) {
            FORGE_LOG_ERROR("Failed to create Vulkan surface");
            return false;
        }

        if (!SelectPhysicalDevice() || !CreateDevice()) {
            return false;
        }
        volkLoadDevice(m_device);

        window.GetDrawableSize(m_width, m_height);
        if (!CreateSwapchain() || !CreateRenderPass() || !CreateFramebuffers() ||
            !CreatePipeline() || !CreateSyncObjects()) {
            return false;
        }

        return true;
    }

    ~VulkanTriangleApp() {
        if (m_device != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(m_device);
            for (auto fence : m_inFlightFences) {
                if (fence != VK_NULL_HANDLE) {
                    vkDestroyFence(m_device, fence, nullptr);
                }
            }
            for (auto sem : m_renderFinished) {
                if (sem != VK_NULL_HANDLE) {
                    vkDestroySemaphore(m_device, sem, nullptr);
                }
            }
            for (auto sem : m_imageAvailable) {
                if (sem != VK_NULL_HANDLE) {
                    vkDestroySemaphore(m_device, sem, nullptr);
                }
            }
            if (m_commandPool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(m_device, m_commandPool, nullptr);
            }
            if (m_pipeline != VK_NULL_HANDLE) {
                vkDestroyPipeline(m_device, m_pipeline, nullptr);
            }
            if (m_pipelineLayout != VK_NULL_HANDLE) {
                vkDestroyPipelineLayout(m_device, m_pipelineLayout, nullptr);
            }
            CleanupSwapchain();
            if (m_renderPass != VK_NULL_HANDLE) {
                vkDestroyRenderPass(m_device, m_renderPass, nullptr);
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

    VulkanTriangleApp() = default;
    VulkanTriangleApp(const VulkanTriangleApp&) = delete;
    VulkanTriangleApp& operator=(const VulkanTriangleApp&) = delete;

    void DrawFrame(const forge::platform::Window& window, float angle) {
        if (window.IsMinimized()) {
            return;
        }

        vkWaitForFences(m_device, 1, &m_inFlightFences[m_frameIndex], VK_TRUE, UINT64_MAX);

        std::uint32_t imageIndex = 0;
        VkResult res = vkAcquireNextImageKHR(m_device, m_swapchain, UINT64_MAX,
                                             m_imageAvailable[m_frameIndex], VK_NULL_HANDLE,
                                             &imageIndex);
        if (res == VK_ERROR_OUT_OF_DATE_KHR) {
            RecreateSwapchain(window);
            return;
        }

        vkResetFences(m_device, 1, &m_inFlightFences[m_frameIndex]);
        VkCommandBuffer cmd = m_commandBuffers[m_frameIndex];
        vkResetCommandBuffer(cmd, 0);

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        vkBeginCommandBuffer(cmd, &beginInfo);

        VkClearValue clearColor{{{0.08f, 0.09f, 0.12f, 1.0f}}};
        VkRenderPassBeginInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpInfo.renderPass = m_renderPass;
        rpInfo.framebuffer = m_framebuffers[imageIndex];
        rpInfo.renderArea.extent = m_extent;
        rpInfo.clearValueCount = 1;
        rpInfo.pClearValues = &clearColor;

        vkCmdBeginRenderPass(cmd, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);

        VkViewport viewport{0.0f,
                            0.0f,
                            static_cast<float>(m_extent.width),
                            static_cast<float>(m_extent.height),
                            0.0f,
                            1.0f};
        vkCmdSetViewport(cmd, 0, 1, &viewport);

        VkRect2D scissor{{0, 0}, m_extent};
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        vkCmdPushConstants(cmd, m_pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float),
                           &angle);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
        vkEndCommandBuffer(cmd);

        VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &m_imageAvailable[m_frameIndex];
        submitInfo.pWaitDstStageMask = waitStages;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &m_renderFinished[m_frameIndex];

        vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, m_inFlightFences[m_frameIndex]);

        VkPresentInfoKHR presentInfo{};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &m_renderFinished[m_frameIndex];
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &m_swapchain;
        presentInfo.pImageIndices = &imageIndex;

        res = vkQueuePresentKHR(m_graphicsQueue, &presentInfo);
        if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR) {
            RecreateSwapchain(window);
        }

        m_frameIndex = (m_frameIndex + 1) % kMaxFramesInFlight;
    }

private:
    static constexpr std::uint32_t kMaxFramesInFlight = 2;

    bool CreateInstance(const forge::platform::Window& window) {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "Forge Hello Triangle";
        appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
        appInfo.pEngineName = "Forge";
        appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
        appInfo.apiVersion = VK_API_VERSION_1_1;

        auto extensions = window.GetRequiredVulkanExtensions();
#ifdef __APPLE__
        extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
#endif

        VkInstanceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();
#ifdef __APPLE__
        createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif

        return vkCreateInstance(&createInfo, nullptr, &m_instance) == VK_SUCCESS;
    }

    bool SelectPhysicalDevice() {
        std::uint32_t count = 0;
        vkEnumeratePhysicalDevices(m_instance, &count, nullptr);
        if (count == 0) {
            FORGE_LOG_ERROR("No Vulkan physical devices found");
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
                VkBool32 presentSupport = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, m_surface, &presentSupport);
                if ((queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0 &&
                    presentSupport == VK_TRUE) {
                    m_physicalDevice = dev;
                    m_queueFamily = i;
                    VkPhysicalDeviceProperties props{};
                    vkGetPhysicalDeviceProperties(dev, &props);
                    FORGE_LOG_INFO("Selected GPU: {}", props.deviceName);
                    return true;
                }
            }
        }
        return false;
    }

    bool CreateDevice() {
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo{};
        queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueInfo.queueFamilyIndex = m_queueFamily;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;

        const char* swapchainExt = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        VkDeviceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        createInfo.queueCreateInfoCount = 1;
        createInfo.pQueueCreateInfos = &queueInfo;
        createInfo.enabledExtensionCount = 1;
        createInfo.ppEnabledExtensionNames = &swapchainExt;

        if (vkCreateDevice(m_physicalDevice, &createInfo, nullptr, &m_device) != VK_SUCCESS) {
            return false;
        }
        vkGetDeviceQueue(m_device, m_queueFamily, 0, &m_graphicsQueue);
        return true;
    }

    bool CreateSwapchain() {
        VkSurfaceCapabilitiesKHR caps{};
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_physicalDevice, m_surface, &caps);

        std::uint32_t fmtCount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(fmtCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, formats.data());

        VkSurfaceFormatKHR chosen = formats[0];
        for (const auto& f : formats) {
            if (f.format == VK_FORMAT_B8G8R8A8_SRGB &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                chosen = f;
                break;
            }
        }
        m_swapchainFormat = chosen.format;

        m_extent = caps.currentExtent;
        if (m_extent.width == UINT32_MAX) {
            m_extent.width = std::clamp(m_width, caps.minImageExtent.width, caps.maxImageExtent.width);
            m_extent.height =
                std::clamp(m_height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }

        std::uint32_t imageCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) {
            imageCount = caps.maxImageCount;
        }

        VkSwapchainCreateInfoKHR scInfo{};
        scInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        scInfo.surface = m_surface;
        scInfo.minImageCount = imageCount;
        scInfo.imageFormat = chosen.format;
        scInfo.imageColorSpace = chosen.colorSpace;
        scInfo.imageExtent = m_extent;
        scInfo.imageArrayLayers = 1;
        scInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        scInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        scInfo.preTransform = caps.currentTransform;
        scInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        scInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        scInfo.clipped = VK_TRUE;

        if (vkCreateSwapchainKHR(m_device, &scInfo, nullptr, &m_swapchain) != VK_SUCCESS) {
            return false;
        }

        std::uint32_t scCount = 0;
        vkGetSwapchainImagesKHR(m_device, m_swapchain, &scCount, nullptr);
        std::vector<VkImage> images(scCount);
        vkGetSwapchainImagesKHR(m_device, m_swapchain, &scCount, images.data());

        m_imageViews.resize(scCount);
        for (std::size_t i = 0; i < scCount; ++i) {
            VkImageViewCreateInfo ivInfo{};
            ivInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            ivInfo.image = images[i];
            ivInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            ivInfo.format = m_swapchainFormat;
            ivInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            ivInfo.subresourceRange.levelCount = 1;
            ivInfo.subresourceRange.layerCount = 1;
            if (vkCreateImageView(m_device, &ivInfo, nullptr, &m_imageViews[i]) != VK_SUCCESS) {
                return false;
            }
        }
        return true;
    }

    bool CreateRenderPass() {
        VkAttachmentDescription color{};
        color.format = m_swapchainFormat;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &ref;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = 1;
        rpInfo.pAttachments = &color;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &subpass;
        rpInfo.dependencyCount = 1;
        rpInfo.pDependencies = &dep;

        return vkCreateRenderPass(m_device, &rpInfo, nullptr, &m_renderPass) == VK_SUCCESS;
    }

    bool CreateFramebuffers() {
        m_framebuffers.resize(m_imageViews.size());
        for (std::size_t i = 0; i < m_imageViews.size(); ++i) {
            VkFramebufferCreateInfo fbInfo{};
            fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            fbInfo.renderPass = m_renderPass;
            fbInfo.attachmentCount = 1;
            fbInfo.pAttachments = &m_imageViews[i];
            fbInfo.width = m_extent.width;
            fbInfo.height = m_extent.height;
            fbInfo.layers = 1;
            if (vkCreateFramebuffer(m_device, &fbInfo, nullptr, &m_framebuffers[i]) != VK_SUCCESS) {
                return false;
            }
        }
        return true;
    }

    VkShaderModule CreateShaderModule(const std::uint32_t* code, std::size_t wordCount) {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = wordCount * sizeof(std::uint32_t);
        info.pCode = code;
        VkShaderModule mod = VK_NULL_HANDLE;
        vkCreateShaderModule(m_device, &info, nullptr, &mod);
        return mod;
    }

    bool CreatePipeline() {
        VkShaderModule vert = CreateShaderModule(forge::demo::kTriangleVertSpv.data(),
                                                 forge::demo::kTriangleVertSpv.size());
        VkShaderModule frag = CreateShaderModule(forge::demo::kTriangleFragSpv.data(),
                                                 forge::demo::kTriangleFragSpv.size());

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vert;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = frag;
        stages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo vertexInput{};
        vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.lineWidth = 1.0f;
        rasterizer.cullMode = VK_CULL_MODE_NONE;

        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineColorBlendAttachmentState blendAttach{};
        blendAttach.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

        VkPipelineColorBlendStateCreateInfo colorBlend{};
        colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlend.attachmentCount = 1;
        colorBlend.pAttachments = &blendAttach;

        VkDynamicState dynStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynState{};
        dynState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynState.dynamicStateCount = 2;
        dynState.pDynamicStates = dynStates;

        VkPushConstantRange pcRange{};
        pcRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pcRange.size = sizeof(float);

        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pcRange;
        if (vkCreatePipelineLayout(m_device, &layoutInfo, nullptr, &m_pipelineLayout) != VK_SUCCESS) {
            vkDestroyShaderModule(m_device, vert, nullptr);
            vkDestroyShaderModule(m_device, frag, nullptr);
            return false;
        }

        VkGraphicsPipelineCreateInfo pipeInfo{};
        pipeInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipeInfo.stageCount = 2;
        pipeInfo.pStages = stages;
        pipeInfo.pVertexInputState = &vertexInput;
        pipeInfo.pInputAssemblyState = &inputAssembly;
        pipeInfo.pViewportState = &viewportState;
        pipeInfo.pRasterizationState = &rasterizer;
        pipeInfo.pMultisampleState = &multisampling;
        pipeInfo.pColorBlendState = &colorBlend;
        pipeInfo.pDynamicState = &dynState;
        pipeInfo.layout = m_pipelineLayout;
        pipeInfo.renderPass = m_renderPass;

        const bool ok =
            vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipeInfo, nullptr, &m_pipeline) ==
            VK_SUCCESS;

        vkDestroyShaderModule(m_device, vert, nullptr);
        vkDestroyShaderModule(m_device, frag, nullptr);
        return ok;
    }

    bool CreateSyncObjects() {
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = m_queueFamily;
        if (vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_commandPool) != VK_SUCCESS) {
            return false;
        }

        m_commandBuffers.resize(kMaxFramesInFlight);
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = m_commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = kMaxFramesInFlight;
        if (vkAllocateCommandBuffers(m_device, &allocInfo, m_commandBuffers.data()) != VK_SUCCESS) {
            return false;
        }

        m_imageAvailable.resize(kMaxFramesInFlight);
        m_renderFinished.resize(kMaxFramesInFlight);
        m_inFlightFences.resize(kMaxFramesInFlight);

        VkSemaphoreCreateInfo semInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr,
                                    VK_FENCE_CREATE_SIGNALED_BIT};
        for (std::uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
            if (vkCreateSemaphore(m_device, &semInfo, nullptr, &m_imageAvailable[i]) != VK_SUCCESS ||
                vkCreateSemaphore(m_device, &semInfo, nullptr, &m_renderFinished[i]) != VK_SUCCESS ||
                vkCreateFence(m_device, &fenceInfo, nullptr, &m_inFlightFences[i]) != VK_SUCCESS) {
                return false;
            }
        }
        return true;
    }

    void CleanupSwapchain() {
        for (auto fb : m_framebuffers) {
            vkDestroyFramebuffer(m_device, fb, nullptr);
        }
        m_framebuffers.clear();
        for (auto iv : m_imageViews) {
            vkDestroyImageView(m_device, iv, nullptr);
        }
        m_imageViews.clear();
        if (m_swapchain != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
            m_swapchain = VK_NULL_HANDLE;
        }
    }

    void RecreateSwapchain(const forge::platform::Window& window) {
        window.GetDrawableSize(m_width, m_height);
        if (m_width == 0 || m_height == 0) {
            return;
        }
        vkDeviceWaitIdle(m_device);
        CleanupSwapchain();
        CreateSwapchain();
        CreateFramebuffers();
    }

    VkInstance m_instance{VK_NULL_HANDLE};
    VkSurfaceKHR m_surface{VK_NULL_HANDLE};
    VkPhysicalDevice m_physicalDevice{VK_NULL_HANDLE};
    VkDevice m_device{VK_NULL_HANDLE};
    VkQueue m_graphicsQueue{VK_NULL_HANDLE};
    std::uint32_t m_queueFamily{0};
    VkSwapchainKHR m_swapchain{VK_NULL_HANDLE};
    VkFormat m_swapchainFormat{VK_FORMAT_B8G8R8A8_SRGB};
    VkExtent2D m_extent{};
    std::vector<VkImageView> m_imageViews;
    std::vector<VkFramebuffer> m_framebuffers;
    VkRenderPass m_renderPass{VK_NULL_HANDLE};
    VkPipelineLayout m_pipelineLayout{VK_NULL_HANDLE};
    VkPipeline m_pipeline{VK_NULL_HANDLE};
    VkCommandPool m_commandPool{VK_NULL_HANDLE};
    std::vector<VkCommandBuffer> m_commandBuffers;
    std::vector<VkSemaphore> m_imageAvailable;
    std::vector<VkSemaphore> m_renderFinished;
    std::vector<VkFence> m_inFlightFences;
    std::uint32_t m_frameIndex{0};
    std::uint32_t m_width{1280};
    std::uint32_t m_height{720};
};

} // namespace

int main(int argc, char* argv[]) {
    int maxFrames = -1;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--frames" && i + 1 < argc) {
            maxFrames = std::atoi(argv[++i]);
        }
    }

    const auto userDir = forge::platform::FileSystem::GetUserDataDir("ForgeEngine", "HelloTriangle");
    forge::platform::InstallCrashHandler(userDir / "crashes");
    forge::core::Log::Init(userDir / "logs" / "forge.log");

    FORGE_LOG_INFO("Forge Engine Phase 1 — Hello Triangle starting");

    forge::platform::PlatformContext platform;
    if (!platform.IsValid()) {
        FORGE_LOG_CRITICAL("Platform initialization failed");
        return 1;
    }

    forge::platform::Window window(
        {"Forge Engine — Phase 1 Hello Triangle", 1280, 720, true, true, true});
    if (!window.IsValid()) {
        FORGE_LOG_CRITICAL("Window creation failed");
        return 1;
    }

    VulkanTriangleApp app;
    if (!app.Init(window)) {
        FORGE_LOG_CRITICAL("VulkanTriangleApp initialization failed");
        return 1;
    }

    forge::core::JobSystem jobs;
    FORGE_LOG_INFO("JobSystem initialized with {} workers", jobs.WorkerCount());

    forge::ecs::Registry registry;
    const auto triEntity = registry.Create();
    registry.Emplace<TriangleComponent>(triEntity);

    forge::platform::InputState input;
    forge::core::FrameTimer timer;
    int frameCount = 0;

    while (window.PollEvents(input)) {
        if (input.IsKeyPressed(forge::platform::KeyCode::Escape)) {
            break;
        }

        const float dt = timer.Tick();
        float currentAngle = 0.0f;
        for (auto [entity, tri] : registry.View<TriangleComponent>().each()) {
            tri.angle += tri.angularSpeed * dt;
            currentAngle = tri.angle;
        }

        app.DrawFrame(window, currentAngle);
        ++frameCount;
        if (maxFrames > 0 && frameCount >= maxFrames) {
            break;
        }
    }

    FORGE_LOG_INFO("Shutting down cleanly after {} frames", frameCount);
    forge::core::Log::Shutdown();
    return 0;
}
