#include "axmol/rhi/webgpu/BufferWGPU.h"
#include "axmol/rhi/webgpu/DriverWGPU.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

namespace ax::rhi::wgpu
{

static std::vector<BufferImpl*> s_pending;   // (buffers with writes not yet uploaded)
// (OpenDash: writes may come from OdPool workers - GDRangeNode's uploadCopy, each segment its own buffers; only this list is
// shared. Taken once per buffer per frame. The upload itself stays on the main thread: takePending, after the workers joined.)
static std::atomic_flag s_pendingLock = ATOMIC_FLAG_INIT;

static std::size_t align4(std::size_t v)
{
    return (v + 3) & ~std::size_t(3);
}

BufferImpl::BufferImpl(DriverImpl* driver, std::size_t size, BufferType type, BufferUsage usage, const void* initial)
    : Buffer(size, type, usage), _driver(driver)
{
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.usage                = WGPUBufferUsage_CopyDst;
    switch (type)
    {
    case BufferType::VERTEX:
        bd.usage |= WGPUBufferUsage_Vertex;
        break;
    case BufferType::INDEX:
        bd.usage |= WGPUBufferUsage_Index;
        break;
    case BufferType::UNIFORM:
        bd.usage |= WGPUBufferUsage_Uniform;
        break;
    default:
        bd.usage |= WGPUBufferUsage_CopySrc;
        break;
    }
    _gpuSize = align4(std::max<std::size_t>(size, 4));
    bd.size  = _gpuSize;
    _buffer  = wgpuDeviceCreateBuffer(driver->getDevice(), &bd);
    _shadow.assign(_gpuSize, 0);
    _odBytes = static_cast<int64_t>(_gpuSize);
    g_odBufBytes += _odBytes;
    g_odBufShadowBytes += static_cast<int64_t>(_shadow.size());
    ++g_odBufCount;
    if (initial && size)
        write(0, initial, size);
}

BufferImpl::~BufferImpl()
{
    g_odBufBytes -= _odBytes;
    g_odBufShadowBytes -= static_cast<int64_t>(_shadow.size());
    --g_odBufCount;
    if (_pendingIndex >= 0)
        s_pending[_pendingIndex] = nullptr;
    if (_buffer)
    {
        wgpuBufferDestroy(_buffer);
        wgpuBufferRelease(_buffer);
    }
}

void BufferImpl::write(std::size_t offset, const void* data, std::size_t size)
{
    if (!_buffer || !data || !size || offset >= _gpuSize)
        return;
    size = std::min(size, _gpuSize - offset);
    // OpenDash: the shadow is what the GPU buffer holds (or will), so a block of a big write equal to it need not go up;
    // upload bytes dominate a frame's cost. OPENDASH_WGPU_NODIFF = every byte written.
    static const bool noDiff = std::getenv("OPENDASH_WGPU_NODIFF") != nullptr;
    constexpr std::size_t kDiffMin = 4096, kBlock = 1024;   // (256: 1131 vs 1155 KB / frame on Ultra Violence, more ranges)
    if (!noDiff && size >= kDiffMin)
    {
        uint8_t* to         = _shadow.data() + offset;
        const auto* from    = static_cast<const uint8_t*>(data);
        for (std::size_t at = 0; at < size; at += kBlock)
        {
            const std::size_t n = std::min(kBlock, size - at);
            if (std::memcmp(to + at, from + at, n) != 0)
            {
                std::memcpy(to + at, from + at, n);
                markDirty(offset + at, n);
            }
        }
        return;
    }
    std::memcpy(_shadow.data() + offset, data, size);
    markDirty(offset, size);
}

void BufferImpl::markDirty(std::size_t offset, std::size_t size)
{
    // writeBuffer: offset and size multiples of 4 (the words around an unaligned edge come from the shadow)
    const std::size_t lo = offset & ~std::size_t(3);
    const std::size_t hi = std::min(_gpuSize, align4(offset + size));
    constexpr std::size_t kMergeGap = 512;   // (a gap this small is cheaper to re-upload than another call)
    if (!_dirty.empty() && lo <= _dirty.back().hi + kMergeGap && hi + kMergeGap >= _dirty.back().lo)
    {
        _dirty.back().lo = std::min(_dirty.back().lo, lo);
        _dirty.back().hi = std::max(_dirty.back().hi, hi);
    }
    else
        _dirty.push_back({lo, hi});
    if (_pendingIndex < 0)
    {
        while (s_pendingLock.test_and_set(std::memory_order_acquire))
            ;
        _pendingIndex = static_cast<int>(s_pending.size());
        s_pending.push_back(this);
        s_pendingLock.clear(std::memory_order_release);
    }
}

void BufferImpl::upload(WGPUQueue queue, std::vector<PendingRange>* out)
{
    if (_dirty.size() > 1)
    {
        // (out-of-order writes: sort + merge so each byte goes up once)
        std::sort(_dirty.begin(), _dirty.end(), [](const Range& x, const Range& y) { return x.lo < y.lo; });
        std::size_t k = 0;
        for (std::size_t i = 1; i < _dirty.size(); i++)
        {
            if (_dirty[i].lo <= _dirty[k].hi + 512)
                _dirty[k].hi = std::max(_dirty[k].hi, _dirty[i].hi);
            else
                _dirty[++k] = _dirty[i];
        }
        _dirty.resize(k + 1);
    }
    for (auto& r : _dirty)
    {
        if (out)
            out->push_back({_buffer, r.lo, _shadow.data() + r.lo, r.hi - r.lo});
        else
            wgpuQueueWriteBuffer(queue, _buffer, r.lo, _shadow.data() + r.lo, r.hi - r.lo);
        g_odUpCalls.fetch_add(1, std::memory_order_relaxed);
        g_odUpBytes.fetch_add(static_cast<int64_t>(r.hi - r.lo), std::memory_order_relaxed);
    }
    _dirty.clear();
    _pendingIndex = -1;
}

void BufferImpl::flushPending(WGPUQueue queue)
{
    for (auto* b : s_pending)
        if (b)
            b->upload(queue);
    s_pending.clear();
}

void BufferImpl::takePending(std::vector<PendingRange>& out)
{
    for (auto* b : s_pending)
        if (b)
            b->upload(nullptr, &out);
    s_pending.clear();
}

void BufferImpl::updateData(const void* data, std::size_t size)
{
    write(0, data, std::min(size, _gpuSize));
}

void BufferImpl::updateSubData(const void* data, std::size_t offset, std::size_t size)
{
    if (offset >= _gpuSize)
        return;
    write(offset, data, std::min(size, _gpuSize - offset));
}

}  // namespace ax::rhi::wgpu
