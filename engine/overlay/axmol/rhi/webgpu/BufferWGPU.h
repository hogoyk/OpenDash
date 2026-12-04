#pragma once

#include "axmol/rhi/Buffer.h"
#include "axmol/rhi/webgpu/UtilsWGPU.h"
#include <vector>

namespace ax::rhi::wgpu
{
class DriverImpl;

// A GPU buffer written with queue.writeBuffer: every draw of a frame sees the data last written in that frame. Writes go
// to the CPU shadow copy and are uploaded once, in coalesced ranges, right before the submit (flushPending).
class BufferImpl final : public Buffer
{
public:
    BufferImpl(DriverImpl* driver, std::size_t size, BufferType type, BufferUsage usage, const void* initial);
    ~BufferImpl() override;

    void updateData(const void* data, std::size_t size) override;
    void updateSubData(const void* data, std::size_t offset, std::size_t size) override;
    void usingDefaultStoredData(bool needDefaultStoredData) override { _keepData = needDefaultStoredData; }

    WGPUBuffer internalHandle() const { return _buffer; }

    // every buffer with pending writes -> GPU (RenderContextImpl::endFrame, before the submit)
    static void flushPending(WGPUQueue queue);
    // OpenDash: the same writes as ranges for a mapped staging buffer (RenderContextImpl::uploadStaged) - the source bytes
    // are the shadow's, valid until the buffer is written or destroyed (after the frame's submit)
    struct PendingRange
    {
        WGPUBuffer dst;
        std::size_t offset;
        const uint8_t* src;
        std::size_t size;
    };
    static void takePending(std::vector<PendingRange>& out);
    BufferType getType() const { return _type; }

private:
    void write(std::size_t offset, const void* data, std::size_t size);
    void markDirty(std::size_t offset, std::size_t size);

    DriverImpl* _driver{nullptr};
    WGPUBuffer _buffer{nullptr};
    std::size_t _gpuSize{0};
    bool _keepData{false};
    // (OpenDash: no direct-write mode - GDRangeNode writes vertex data from OdPool workers, and WebGPU may only be
    // called on the main thread; the shadow + main-thread flushPending is what makes those writes legal)
    int64_t _odBytes{0};
    void upload(WGPUQueue queue, std::vector<PendingRange>* out = nullptr);

    std::vector<uint8_t> _shadow;
    struct Range
    {
        std::size_t lo, hi;   // 4-byte aligned
    };
    std::vector<Range> _dirty;
    int _pendingIndex{-1};   // in s_pending   // (a CPU copy: an unaligned write uploads its whole 4-byte words from it)
};
}  // namespace ax::rhi::wgpu
