/****************************************************************************
 Copyright (c) 2019-present Axmol Engine contributors (see AUTHORS.md).

 https://axmol.dev/

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/
#pragma once

#include "axmol/rhi/DriverContext.h"
#include <glad/vulkan.h>
#include <vk_mem_alloc.h>
#include <optional>
#include <string>
#include <mutex>
#include <deque>
#include "axmol/tlx/flat_set.hpp"

namespace ax::rhi::vk
{
// OpenDash: VkQueue / swapchain external synchronisation - vkQueuePresentKHR runs on a worker thread
// (RenderContextImpl), every other queue access (isolate submissions, waitIdle) takes this lock too.
std::mutex& queueMutex();


class RenderContextImpl;
class DriverImpl;
class TextureImpl;

struct DisposableResource
{
    enum class Type
    {
        Sampler,
        Image,
        ImageView,
        Buffer,
        VmaMemory,
    };
    Type type;
    union
    {
        VkSampler sampler;
        VkImage image;
        VkImageView view;
        VkBuffer buffer;
        VmaAllocation vmaMemory;
    };

    uint64_t fenceValue;
};

struct IsolateSubmission
{
    VkCommandBuffer cmd{VK_NULL_HANDLE};
    VkFence fence{VK_NULL_HANDLE};

    operator VkCommandBuffer() { return cmd; }
};

using CreateSurfaceFunc = std::function<VkResult(VkInstance, void* window, VkSurfaceKHR* surface)>;
struct SurfaceCreateInfo
{
    void* window{};
    int width{0};
    int height{0};
    CreateSurfaceFunc createFunc{};
};

struct VulkanCaps
{
    bool extendedDynamicStateSupported{false};
    bool dynamicPrimitiveTopologyUnrestricted{false};
    bool samplerAnisotropySupported{false};
    bool memoryPrioritySupported{false};
    int presentWait{0};   // OpenDash: 1 = VK_KHR_present_id + present_wait, 2 = the *2 pair (needs a surface check), 0 = none
    bool surfaceCaps2{false};   // VK_KHR_get_surface_capabilities2 enabled on the instance
    bool dxgiInterop{false};    // OpenDash: VK_KHR_external_memory_win32 + VK_KHR_win32_keyed_mutex enabled (DXGI present)
    bool dxgiDirect{false};     // OpenDash: DXGI present renders straight into the shared texture (AMD)
};

class DriverImpl : public DriverBase
{
    friend class RenderContextImpl;

public:
    static constexpr uint32_t MAX_VERTEX_ATTRIBS            = 16;
    static constexpr uint32_t VBO_BINDING_INDEX_START       = 0;
    static constexpr uint32_t VBO_INSTANCING_BINDING_INDEX  = VBO_BINDING_INDEX_START + 1;
    static constexpr uint32_t DEFAULT_ATTRIBS_BINDING_INDEX = VBO_BINDING_INDEX_START + MAX_VERTEX_ATTRIBS;

    DriverImpl();
    ~DriverImpl();

    bool init() override;

    DriverType type() override { return DriverType::Vulkan; }

    bool recreateSurface(const SurfaceCreateInfo& info);
    VkSurfaceKHR getSurface() const { return _surface; }
    // Surfaces replaced by recreateSurface. A swapchain must be destroyed before its surface, so the render context
    // calls this once the old swapchain is gone.
    void destroyRetiredSurfaces();

    const VkExtent2D& getSurfaceInitialExtent() const { return _surfaceInitalExtent; }

    RenderContext* createRenderContext(SurfaceHandle surface) override;
    Buffer* createBuffer(std::size_t size, BufferType type, BufferUsage usage, const void* initial) override;
    Texture* createTexture(const TextureDesc& descriptor, std::optional<Color> clearColorHint = std::nullopt) override;
    RenderTarget* createRenderTarget(Texture* colorAttachment, Texture* depthStencilAttachment) override;
    DepthStencilState* createDepthStencilState() override;
    RenderPipeline* createRenderPipeline() override;
    Program* createProgram(Data vsData, Data fsData) override;
    VertexLayout* createVertexLayout(VertexLayoutDesc&& desc) override;

    std::string getVendor() const override;
    std::string getRenderer() const override;
    std::string getVersion() const override;
    std::string getShaderVersion() const override;

    bool checkForFeatureSupported(FeatureType feature) override;

    void destroyStaleResources() override;

    VkPhysicalDevice getPhysical() const { return _physical; }
    VkDevice getDevice() const { return _device; }

    VkQueue getGraphicsQueue() const { return _graphicsQueue; }
    uint32_t getGraphicsQueueFamily() const { return _graphicsQueueFamily; }

    VkQueue getPresentQueue() const { return _presentQueue; }
    uint32_t getPresentQueueFamily() const { return _presentQueueFamily; }

    // Find suitable memory type index
    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const;

    VkResult allocateCommandBuffers(VkCommandBuffer* cmds, uint32_t count);
    void freeCommandBuffers(VkCommandBuffer* cmds, uint32_t count);

    IsolateSubmission startIsolateSubmission()
    {
        auto submission = allocateIsolateSubmission();
        beginRecordingIsolateSubmission(submission);
        return submission;
    }

    void finishIsolateSubmission(IsolateSubmission& submission)
    {
        commitIsolateSubmission(submission);
        freeIsolateSubmission(submission);
    }

    IsolateSubmission allocateIsolateSubmission();
    void freeIsolateSubmission(IsolateSubmission& submission);

    void beginRecordingIsolateSubmission(const IsolateSubmission& submission);
    void commitIsolateSubmission(const IsolateSubmission& submission);

    void destroyFramebuffer(VkFramebuffer);
    void destroyRenderPass(VkRenderPass);
    void removeCachedPipelineObjects(Program* key);

    void disposeImage(VkImage image, uint64_t fenceValue);
    void disposeImageView(VkImageView view, uint64_t fenceValue);
    void disposeSampler(VkSampler sampler, uint64_t fenceValue);
    void disposeBuffer(VkBuffer buffer, uint64_t fenceValue);
    void disposeVmaMemory(VmaAllocation memory, uint64_t fenceValue);

    void processDisposalQueue(uint64_t completedFenceValue);

    void waitForGPU() override
    {
        std::lock_guard<std::mutex> lk(queueMutex());
        vkDeviceWaitIdle(_device);
    }

    bool hasExtension(std::string_view extName) const override;

    bool isExtendedDynamicStateSupported() const { return _vkCaps.extendedDynamicStateSupported; }
    bool isDynamicPrimitiveTopologyUnrestricted() const { return _vkCaps.dynamicPrimitiveTopologyUnrestricted; }
    bool isSamplerAnisotropySupported() const { return _vkCaps.samplerAnisotropySupported; }
    bool isMemoryPrioritySupported() const { return _vkCaps.memoryPrioritySupported; }
    int presentWaitVersion() const { return _vkCaps.presentWait; }
    bool hasSurfaceCaps2() const { return _vkCaps.surfaceCaps2; }
    // OpenDash: frames presented through a DXGI flip-model swapchain (RenderContextImpl, Windows): the device has the
    // interop extensions, and the window they present into (HWND, set by the platform view)
    bool hasDxgiInterop() const { return _vkCaps.dxgiInterop; }
    bool hasDxgiDirect() const { return _vkCaps.dxgiDirect; }
    void setNativeWindow(void* hwnd) { _nativeWindow = hwnd; }
    void* getNativeWindow() const { return _nativeWindow; }

    void setFrameIndex(int index) { _frameIndex = index; }
    int getFrameIndex() const { return _frameIndex; }

    VmaAllocator& getVmaAllocator() { return _vmaAllocator; }


protected:
    void queueDisposalInternal(DisposableResource&& res);
    ShaderModule* createShaderModule(ShaderStage stage, Data& chunk) override;
    SamplerHandle createSampler(const SamplerDesc& desc) override;
    void destroySampler(SamplerHandle& h) override;

private:
    bool initializeFactory();
    bool initializeDevice();

    tlx::flat_set<uint32_t> _supportedExtensions;

    VulkanCaps _vkCaps;
    void* _nativeWindow{nullptr};   // (OpenDash) the HWND on Windows

    RenderContextImpl* _currentRenderContext{nullptr};

    VkDebugUtilsMessengerCreateInfoEXT _debugCreateInfo{};
    VkDebugUtilsMessengerEXT _debugMessenger{VK_NULL_HANDLE};

    uint32_t _apiVersion{0};
    VkInstance _factory{VK_NULL_HANDLE};
    VkPhysicalDevice _physical{VK_NULL_HANDLE};
    VkDevice _device{VK_NULL_HANDLE};
    VkSurfaceKHR _surface{VK_NULL_HANDLE};
    std::vector<VkSurfaceKHR> _retiredSurfaces;
    VkExtent2D _surfaceInitalExtent{};

    VkQueue _graphicsQueue{VK_NULL_HANDLE};
    VkQueue _presentQueue{VK_NULL_HANDLE};

    // command pool
    VkCommandPool _commandPool{VK_NULL_HANDLE};
    std::mutex _commandPoolMutex;

    VmaAllocator _vmaAllocator{VK_NULL_HANDLE};

    tlx::pod_vector<DisposableResource> _disposalQueue;

    uint32_t _graphicsQueueFamily{0};
    uint32_t _presentQueueFamily{0};

    int _frameIndex{0};

    std::string _vendor;
    std::string _renderer;
    std::string _version;
    std::string _shaderVersion;
};

}  // namespace ax::rhi::vk
