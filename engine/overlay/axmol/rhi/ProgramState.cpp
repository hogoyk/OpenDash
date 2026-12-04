/****************************************************************************
 Copyright (c) 2018-2019 Xiamen Yaji Software Co., Ltd.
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

#include "axmol/rhi/ProgramState.h"
#include "axmol/rhi/Program.h"
#include "axmol/rhi/Texture.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/EventType.h"
#include "axmol/base/Director.h"
#include <algorithm>
#include "xxhash/xxhash.h"

namespace ax::rhi
{

// static field
std::vector<ProgramState::AutoBindingResolver*> ProgramState::_customAutoBindingResolvers;

TextureBindingSet::TextureBindingSet(const TextureBindingSet& other)
{
    this->assign(other);
}

TextureBindingSet::TextureBindingSet(TextureBindingSet&& other) noexcept
{
    this->swap(other);
}

TextureBindingSet& TextureBindingSet::operator=(const TextureBindingSet& other) noexcept
{
    this->assign(other);
    return *this;
}

TextureBindingSet& TextureBindingSet::operator=(TextureBindingSet&& other) noexcept
{
    this->swap(other);
    return *this;
}

TextureBindingSet::~TextureBindingSet()
{
    releaseTextures();
}

void TextureBindingSet::assign(const TextureBindingSet& other)
{
    if (this != &other)
    {
        setTextureArray(other.runtimeLocation, other.slots, other.texs);
    }
}

void TextureBindingSet::swap(TextureBindingSet& other)
{
    if (this != &other)
    {
        std::swap(this->slots, other.slots);
        std::swap(this->texs, other.texs);
        std::swap(this->runtimeLocation, other.runtimeLocation);
    }
}

void TextureBindingSet::setTexture(int location, int slot, rhi::Texture* tex)
{
    if (tex && slot >= 0)
    {
        tex->retain();
        releaseTextures();
        this->runtimeLocation = location;
        this->slots.push_back(slot);
        this->texs.push_back(tex);
    }
}

void TextureBindingSet::setTextureArray(int location, std::span<const TextureBinding> units)
{
    for (auto& unit : units)
        AX_SAFE_RETAIN(unit.tex);

    releaseTextures();

    if (!units.empty())
    {
        this->runtimeLocation = location;
        const auto count      = units.size();
        this->texs.resize(count);
        this->slots.resize(count);
        for (int i = 0; i < count; ++i)
        {
            this->texs[i]  = units[i].tex;
            this->slots[i] = units[i].slot;
        }
    }
}

void TextureBindingSet::setTextureArray(int location, std::span<const int> slots, std::span<rhi::Texture* const> texs)
{
    bool retain = !slots.empty() && (slots.size() == texs.size());

    if (retain)
    {
        for (auto tex : texs)
            AX_SAFE_RETAIN(tex);
    }

    releaseTextures();

    if (retain)
    {
        this->runtimeLocation = location;
        this->slots.resize(slots.size());
        this->texs.resize(slots.size());

        memcpy(this->slots.data(), slots.data(), slots.size_bytes());
        memcpy(this->texs.data(), texs.data(), texs.size_bytes());
    }
}

void TextureBindingSet::releaseTextures()
{
    for (auto& tex : this->texs)
        AX_SAFE_RELEASE(tex);
    this->texs.clear();
    this->slots.clear();
    this->runtimeLocation = -1;
}

/* CLASS ProgramState */
ProgramState::ProgramState(Program* program)
{
    init(program);
}

bool ProgramState::init(Program* program)
{
    AX_SAFE_RETAIN(program);
    _program = program;

    auto uniformBufferSize = _program->getUniformBufferSize();
    _uniformBuffer.resize((std::max)(uniformBufferSize, (size_t)1), 0);

    const auto programId = program->getProgramId();
    if (programId < ProgramType::BUILTIN_COUNT)
    {
        this->_batchId     = programId;
        this->_isBatchable = true;
    }

#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    _backToForegroundListener = CustomEventListener::create(
        EVENT_RENDERER_RECREATED, [this](CustomEvent*) { this->remapTextureRuntimeLocations(); });
    Director::getInstance()->getEventDispatcher()->addEventListenerWithFixedPriority(_backToForegroundListener, -1);
#endif

    return true;
}

// ---- OpenDash render thread copy-on-write (see ProgramState.h)
static std::vector<ProgramState*> s_odSplits;   // (main thread: the states split during the job)
bool ProgramState::odCowNeeded() const
{
    return odrt::g_deep.load(std::memory_order_acquire) && odrt::g_running.load(std::memory_order_acquire) &&
           odJobGen == odrt::g_jobGen.load(std::memory_order_relaxed) && !odrt::isRenderThread();
}
void ProgramState::odCowUniforms()
{
    if (_odSplit || !odCowNeeded())
        return;
    _odMainBuf  = _uniformBuffer;
    _odMainVer  = odCacheVer;
    _odMainUsed = odUsedUniformBytes;
    _odSplit    = true;
    if (!_odTexSplit)
        s_odSplits.push_back(this);
}
void ProgramState::odCowTextures()
{
    if (_odTexSplit || !odCowNeeded())
        return;
    _odMainTex   = _textureBindingSets;
    _odTexSplit  = true;
    if (!_odSplit)
        s_odSplits.push_back(this);
}
void ProgramState::odSetUsed(uint32_t n)
{
    if ((_odSplit ? _odMainUsed : odUsedUniformBytes) == n)
        return;
    odCowUniforms();
    (odSplitView() ? _odMainUsed : odUsedUniformBytes) = n;
}
void ProgramState::odJoinSplits()
{
    for (ProgramState* ps : s_odSplits)
    {
        if (ps->_odSplit)
        {
            ps->_uniformBuffer.swap(ps->_odMainBuf);
            ps->odCacheVer         = ps->_odMainVer;
            ps->odUsedUniformBytes = ps->_odMainUsed;
            ps->_odSplit           = false;
        }
        if (ps->_odTexSplit)
        {
            ps->_textureBindingSets.swap(ps->_odMainTex);
            ps->_odMainTex.clear();
            ps->_odTexSplit = false;
        }
    }
    s_odSplits.clear();
}

void ProgramState::updateBatchId()
{
    const auto& ub = getUniformBuffer();
    _batchId     = XXH64(ub.data(), ub.size(), _program->getProgramId());
    _isBatchable = true;
}

void ProgramState::remapTextureRuntimeLocations()
{
    if (_program == nullptr)
        return;

    const auto& textureInfos = _program->getActiveTextureInfos();
    for (auto& entry : textureInfos)
    {
        // check if current location had been set before
        auto& textureInfo = entry.second;
        auto bindingIt    = _textureBindingSets.find(textureInfo->location);
        if (bindingIt != _textureBindingSets.end())
            bindingIt->second.runtimeLocation = textureInfo->runtimeLocation;
    }
}

ProgramState::~ProgramState()
{
    AX_SAFE_RELEASE(_program);

#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    Director::getInstance()->getEventDispatcher()->removeEventListener(_backToForegroundListener);
#endif
}

ProgramState* ProgramState::clone() const
{
    ProgramState* cp        = new ProgramState(_program);
    cp->_textureBindingSets = getTextureBindingSets();

    cp->_uniformBuffer = getUniformBuffer();
    cp->_batchId       = this->_batchId;
    cp->_isBatchable   = this->_isBatchable;
    return cp;
}

rhi::UniformLocation ProgramState::getUniformLocation(rhi::Uniform kind) const
{
    return _program->getUniformLocation(kind);
}

rhi::UniformLocation ProgramState::getUniformLocation(std::string_view name) const
{
    return _program->getUniformLocation(name);
}

void ProgramState::getUniformLocations(std::string_view name, UniformLocationVector& outLocations) const
{
    _program->getUniformLocations(name, outLocations);
}

void ProgramState::setCallbackUniform(const rhi::UniformLocation& uniformLocation, const UniformCallback& callback)
{
    odrt::joinIfMain();   // (OpenDash render thread: a job reads the uniform buffer / texture bindings)
    _callbackUniforms[uniformLocation] = callback;
}

void ProgramState::setUniform(const rhi::UniformLocation& uniformLocation, const void* data, std::size_t size)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job reads them - deep mode: copy-on-write below)
    if (uniformLocation)
    {
        auto offset    = uniformLocation.offset;
        auto cpuOffset = uniformLocation.cpuOffset;
        assert(offset >= 0);
        assert(cpuOffset >= 0);
        assert(cpuOffset + offset + size <= _uniformBuffer.size());
        odCowUniforms();
        memcpy(odBuf().data() + cpuOffset + offset, data, size);
        if (cpuOffset == odCachedBlock)
            ++(odSplitView() ? _odMainVer : odCacheVer);
    }
}

void ProgramState::setTexture(rhi::Texture* texture)
{
    auto location = getUniformLocation(rhi::Uniform::TEXTURE);
    setTexture(location, 0, texture);
}

void ProgramState::setTexture(const rhi::UniformLocation& uniformLocation, int slot, rhi::Texture* texture)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job reads them - deep mode: copy-on-write below)
    if (uniformLocation)
    {
        // (OpenDash: the texture already bound there alone - nothing to change: no release / retain, no copy-on-write)
        {
            const auto& sets = getTextureBindingSets();
            auto it          = sets.find(uniformLocation.location);
            if (it != sets.end() && it->second.texs.size() == 1 && it->second.texs[0] == texture &&
                it->second.slots.size() == 1 && it->second.slots[0] == slot &&
                it->second.runtimeLocation == uniformLocation.runtimeLocation)
                return;
        }
        odCowTextures();
        auto& bindingSet = odTex()[uniformLocation.location];
        bindingSet.setTexture(uniformLocation.runtimeLocation, slot, texture);
    }
}

void ProgramState::setTextureArray(const rhi::UniformLocation& uniformLocation, std::span<TextureBinding> units)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job reads them - deep mode: copy-on-write below)
    if (uniformLocation)
    {
        odCowTextures();
        auto& bindingSet = odTex()[uniformLocation.location];
        bindingSet.setTextureArray(uniformLocation.runtimeLocation, units);
    }
}

void ProgramState::setTextureArray(const rhi::UniformLocation& uniformLocation,
                                   std::span<int> slots,
                                   std::span<rhi::Texture*> textures)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job reads them - deep mode: copy-on-write below)
    if (uniformLocation)
    {
        odCowTextures();
        auto& bindingSet = odTex()[uniformLocation.location];
        bindingSet.setTextureArray(uniformLocation.runtimeLocation, slots, textures);
    }
}

void ProgramState::setParameterAutoBinding(std::string_view uniform, std::string_view autoBinding)
{
    odrt::joinIfMain();   // (OpenDash render thread: a job reads the uniform buffer / texture bindings)
    _autoBindings.emplace(uniform, autoBinding);
    applyAutoBinding(uniform, autoBinding);
}

void ProgramState::applyAutoBinding(std::string_view uniformName, std::string_view autoBinding)
{
    for (const auto resolver : _customAutoBindingResolvers)
    {
        if (resolver->resolveAutoBinding(this, uniformName, autoBinding))
            break;
    }
}

ProgramState::AutoBindingResolver::AutoBindingResolver()
{
    _customAutoBindingResolvers.emplace_back(this);
}

ProgramState::AutoBindingResolver::~AutoBindingResolver()
{
    auto& list = _customAutoBindingResolvers;
    list.erase(std::remove(list.begin(), list.end(), this), list.end());
}

}  // namespace ax::rhi
