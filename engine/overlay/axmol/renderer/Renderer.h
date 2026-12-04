/****************************************************************************
 Copyright (c) 2013-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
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

#include <vector>
#include <stack>
#include <array>
#include <deque>
#include <optional>

#include "axmol/platform/PlatformMacros.h"
#include "axmol/renderer/RenderCommand.h"
#include "axmol/renderer/ProgramManager.h"

/**
 * @addtogroup renderer
 * @{
 */

namespace ax
{

using CullMode      = rhi::CullMode;
using Winding       = rhi::Winding;
using SurfaceHandle = rhi::SurfaceHandle;

namespace rhi
{
class Buffer;
class RenderContext;
class RenderPipeline;
class RenderPass;
class Texture;
class RenderTarget;
struct PixelBufferDesc;
}  // namespace rhi

class CustomEventListener;
class TrianglesCommand;
class MeshCommand;
class GroupCommand;
class CallbackCommand;
struct PipelineDesc;
class Texture2D;
class RenderView;

/** Class that knows how to sort `RenderCommand` objects.
 Since the commands that have `z == 0` are "pushed back" in
 the correct order, the only `RenderCommand` objects that need to be sorted,
 are the ones that have `z < 0` and `z > 0`.
*/
class RenderQueue
{
public:
    /**
    RenderCommand will be divided into Queue Groups.
    */
    enum QUEUE_GROUP
    {
        /**Objects with globalZ smaller than 0.*/
        GLOBALZ_NEG = 0,
        /**Opaque 3D objects with 0 globalZ.*/
        OPAQUE_3D = 1,
        /**Transparent 3D objects with 0 globalZ.*/
        TRANSPARENT_3D = 2,
        /**2D objects with 0 globalZ.*/
        GLOBALZ_ZERO = 3,
        /**Objects with globalZ bigger than 0.*/
        GLOBALZ_POS = 4,
        QUEUE_COUNT = 5,
    };

public:
    /**Constructor.*/
    RenderQueue();
    /**Push a renderCommand into current renderqueue.*/
    void emplace_back(RenderCommand* command);
    /**Return the number of render commands.*/
    ssize_t size() const;
    /**Sort the render commands.*/
    void sort();
    /**Treat sorted commands as an array, access them one by one.*/
    RenderCommand* operator[](ssize_t index) const;
    /**Clear all rendered commands.*/
    void clear();
    /**Realloc command queues and reserve with given size. Note: this clears any existing commands.*/
    void realloc(size_t reserveSize);
    /**Get a sub group of the render queue.*/
    std::vector<RenderCommand*>& getSubQueue(QUEUE_GROUP group) { return _commands[group]; }
    /**Get the number of render commands contained in a subqueue.*/
    ssize_t getSubQueueSize(QUEUE_GROUP group) const { return _commands[group].size(); }

protected:
    /**The commands in the render queue.*/
    std::vector<RenderCommand*> _commands[QUEUE_COUNT];

    /**Cull state.*/
    bool _isCullEnabled;
    /**Depth test enable state.*/
    bool _isDepthEnabled;
    /**Depth buffer write state.*/
    bool _isDepthWrite;
};

class GroupCommandManager;

/* Class responsible for the rendering in.

Whenever possible prefer to use `TrianglesCommand` objects since the renderer will automatically batch them.
 */
class AX_DLL Renderer
{
    friend class RenderViewCore;

public:
    /**The max number of vertices in a vertex buffer object.*/
    static const int VBO_SIZE = 65536;
    /**The max number of indices in a index buffer.*/
    static const int INDEX_VBO_SIZE = VBO_SIZE * 6 / 4;
    /**The rendercommands which can be batched will be saved into a list, this is the reserved size of this list.*/
    static const int BATCH_TRIAGCOMMAND_RESERVED_SIZE = 64;
    /**Reserved for material id, which means that the command could not be batched.*/
    static const int MATERIAL_ID_DO_NOT_BATCH = 0;
    /**Constructor.*/
    Renderer();
    /**Destructor.*/
    ~Renderer();

    // TODO: manage RenderView inside Render itself
    void init();

    void addCallbackCommand(std::function<void()> func, float globalZOrder = 0.0f);

    /** Adds a `RenderComamnd` into the renderer */
    void addCommand(RenderCommand* command);

    /** Adds a `RenderComamnd` into the renderer specifying a particular render queue ID */
    void addCommand(RenderCommand* command, int renderQueueID);

    /** Get a `GroupCommand` from a GroupCommand pool or creates a new command if the pool is empty */
    GroupCommand* getNextGroupCommand();

    /** Pushes a group into the render queue */
    void pushGroup(int renderQueueID);

    /** Pops a group from the render queue */
    void popGroup();

    /** Creates a render queue and returns its Id */
    int createRenderQueue();

    /** Renders into the RenderView all the queued `RenderCommand` objects */
    void render();

    /** Cleans all `RenderCommand`s in the queue */
    void clean();

    /* returns the number of drawn batches in the last frame */
    ssize_t getDrawnBatches() const { return _drawnBatches; }
    /* RenderCommands (except) TrianglesCommand should update this value */
    void addDrawnBatches(ssize_t number) { _drawnBatches += number; };
    /* returns the number of drawn triangles in the last frame */
    ssize_t getDrawnVertices() const { return _drawnVertices; }
    /* RenderCommands (except) TrianglesCommand should update this value */
    void addDrawnVertices(ssize_t number) { _drawnVertices += number; };
    /* clear draw stats */
    void clearDrawStats() { _drawnBatches = _drawnVertices = 0; }

    /**
     Set render targets. If not set, will use default render targets. It will effect all commands.
     @flags Flags to indicate which attachment to be replaced.
     @colorAttachment The value to replace color attachment, only one color attachment supported now.
     @depthAttachment The value to repalce depth attachment.
     @stencilAttachment The value to replace stencil attachment. Depth attachment and stencil attachment
                        can be the same value.
     */
    rhi::RenderTarget* getRenderTarget() const { return _currentRT; }
    void setRenderTarget(rhi::RenderTarget* rt) { _currentRT = rt; };

    rhi::RenderTarget* getDefaultRenderTarget() const { return _defaultRT; }

    /* The offscreen render target for RenderTexture to share it */
    rhi::RenderTarget* getOffscreenRenderTarget();

    /**
    Set clear values for each attachment.
    @flags Flags to indicate which attachment clear value to be modified.
    @color The clear color value.
    @depth The clear depth value.
    @stencil The clear stencil value.
    */
    void clear(ClearFlag flags, const Color& color, float depth, unsigned int stencil, float globalOrder);

    /**
     * Get color clear value.
     * @return Color clear value.
     */
    const Color& getClearColor() const;

    /**
     * Get depth clear value.
     * @return Depth clear value.
     */
    float getClearDepth() const;

    /**
     * Get the index when the stencil buffer is cleared.
     * @return The index used when the stencil buffer is cleared.
     */
    unsigned int getClearStencil() const;

    /**
     * Get the clear flag.
     * @return The clear flag.
     */
    ClearFlag getClearFlag() const;

    // depth/stencil state.

    /**
     * Enable/disable depth test.
     * @param value true means enable depth test, otherwise false.
     */
    void setDepthTest(bool value);

    /**
     *  Enable/disable to update depth buffer.
     * @param value true means enable writing into the depth buffer, otherwise false.
     */
    void setDepthWrite(bool value);

    /**
     * Set depth compare function.
     * @param func Specifies the value used for depth buffer comparisons.
     */
    void setDepthCompareFunc(rhi::CompareFunc func);

    /**
     * Get whether depth test state is enabled or disabled.
     * @return true if depth test is enabled, otherwise false.
     */
    bool getDepthTest() const;

    /**
     * Get whether writing to depth buffer is enabled or not.
     * @return true if enable writing into the depth buffer, false otherwise.
     */
    bool getDepthWrite() const;

    /**
     * Get depth compare function.
     * @return Depth compare function.
     */
    rhi::CompareFunc getDepthCompareFunc() const;

    /**
     * Enable/disable stencil test.
     * @param value true means enable stencil test, otherwise false.
     */
    void setStencilTest(bool value);

    /**
     * Set front and back function and reference value for stencil testing.
     * @param func Specifies the stencil test function.
     * @param ref Specifies the reference value for the stencil test.
     * @readMask Specifies a mask that is ANDed with both the reference value and the stored stencil value when the test
     * is done.
     */
    void setStencilCompareFunc(rhi::CompareFunc func, unsigned int ref, unsigned int readMask);

    /**
     * Set front and back stencil test actions.
     * @param stencilFailureOp Specifies the action to take when the stencil test fails.
     * @param depthFailureOp Specifies the stencil action when the stencil test passes, but the depth test fails.
     * @param stencilDepthPassOp Specifies the stencil action when both the stencil test and the depth test pass, or
     * when the stencil test passes and either there is no depth buffer or depth testing is not enabled.
     */
    void setStencilOp(rhi::StencilOp stencilFailureOp,
                      rhi::StencilOp depthFailureOp,
                      rhi::StencilOp stencilDepthPassOp);

    /**
     * Control the front and back writing of individual bits in the stencil planes.
     * @param mask Specifies a bit mask to enable and disable writing of individual bits in the stencil planes.
     */
    void setStencilWriteMask(unsigned int mask);

    /**
     * Get whether stencil test is enabled or not.
     * @return true if stencil test is enabled, false otherwise.
     */
    bool getStencilTest() const;

    /// Get the action to take when the stencil test fails.
    rhi::StencilOp getStencilFailureOp() const;

    /// Get the stencil action when the stencil test passes, but the depth test fails.
    rhi::StencilOp getStencilPassDepthFailureOp() const;

    /// Get the stencil action when both the stencil test and the depth test pass, or when the stencil test passes and
    /// either there is no depth buffer or depth testing is not enabled.
    rhi::StencilOp getStencilDepthPassOp() const;

    /// Get the stencil test function.
    rhi::CompareFunc getStencilCompareFunc() const;

    /**
     * Get the stencil readMask.
     * @return Stencil read mask.
     * @see `setStencilCompareFunc(rhi::CompareFunc func, unsigned int ref, unsigned int readMask)`
     */
    unsigned int getStencilReadMask() const;

    /**
     * Get the stencil write mask.
     * @return Stencil write mask.
     * @see `setStencilWriteMask(unsigned int mask)`
     */
    unsigned int getStencilWriteMask() const;

    /**
     * Get stencil reference value set by `setStencilCompareFunc`.
     * @return Stencil reference value.
     * @see `setStencilCompareFunc(rhi::CompareFunc func, unsigned int ref, unsigned int readMask)`
     */
    unsigned int getStencilReferenceValue() const;

    /**
     * Sets depth stencil descriptor
     */
    void setDepthStencilDesc(const rhi::DepthStencilDesc& dsDesc);

    /**
     * Gets depth stencil descriptor
     */
    const rhi::DepthStencilDesc& getDepthStencilDesc() const;

    /**
     * Fixed-function state
     * @param mode Controls if primitives are culled when front facing, back facing, or not culled at all.
     */
    void setCullMode(CullMode mode) { _cullMode = mode; }

    /**
     * Get cull mode.
     * @return The cull mode.
     */
    CullMode getCullMode() const { return _cullMode; }

    /**
     * Fixed-function state
     * @param winding The winding order of front-facing primitives.
     */
    void setWinding(Winding winding) { _winding = winding; }

    /**
     * Get winding mode.
     * @return The winding mode.
     */
    Winding getWinding() const { return _winding; }

    /**
     * Fixed-function state
     * @param x The x coordinate of the upper-left corner of the viewport.
     * @param y The y coordinate of the upper-left corner of the viewport.
     * @param w The width of the viewport, in pixels.
     * @param h The height of the viewport, in pixels.
     */
    void setViewport(int x, int y, unsigned int w, unsigned int h);

    /// Get viewport.
    const Viewport& getViewport() const { return (_odVpSet && !odrt::isRenderThread()) ? _odVp : _viewport; }

    /**
     * Enable/disable scissor test.
     * @param enabled true if enable scissor test, false otherwise.
     */
    void setScissorTest(bool enabled);

    /**
     * Fixed-function state
     * @param x, y Specifies the lower left corner of the scissor box
     * @param wdith Specifies the width of the scissor box
     * @param height Specifies the height of the scissor box
     */
    void setScissorRect(float x, float y, float width, float height);
    bool getScissorTest() const;                ///< Get whether scissor test is enabled or not.
    const ScissorRect& getScissorRect() const;  ///< Get scissor rectangle.
    bool isRendering() const { return _isRendering; }   ///< OpenDash: inside render() (the commands are executing)

    rhi::RenderContext* getContext() const { return _context; }

    /** returns whether or not a rectangle is visible or not */
    bool checkVisibility(const Mat4& transform, const Vec2& size);

    /** read pixels from RenderTarget or screen framebuffer */
    void readPixels(rhi::RenderTarget* rt, std::function<void(const rhi::PixelBufferDesc&)> callback)
    {
        readPixels(rt, false, std::move(callback));
    }
    void readPixels(rhi::RenderTarget* rt,
                    bool preserveAxisHint,
                    std::function<void(const rhi::PixelBufferDesc&)> callback);

    uint64_t getCompletedFenceValue() const;

    void beginRenderPass();  /// Begin a render pass.
    void endRenderPass();

    CallbackCommand* nextCallbackCommand();

    void setFrameBufferOnly(bool);

    // ---- OpenDash render thread (Director::drawScene, AX_RENDER_THREAD): frame N's commands are detached as batches and
    // run by the render thread (odRenderBatches) while frame N+1 queues afresh; odFinishJob (after the join) restores them.
    bool odDeferRender = false;   ///< (Scene::render: detach instead of render - set by the Director for one frame)
    void odDetachBatch();         ///< main thread: the queued commands become a batch of the next job
    bool odHasBatches() const { return !_odBatches.empty(); }
    void odSnapshotTriangles();   ///< main thread, before the job: TrianglesCommand vertex / index data copied aside
    /// main thread, before a DEEP job (overlapped by the next visit): commands replaced by copies, their program states
    /// marked copy-on-write. False (nothing changed) when a command cannot be copied: the job is a shallow one.
    bool odPrepareDeep(uint32_t gen);
    void odLaunch();              ///< main thread, at the hand-off: the pending batches / pre-tasks become the job's
    void odRunPreTasks();         ///< render thread: the job's pre-tasks (before its batches)
    void odRenderBatches();       ///< render thread: render() over every batch of the job, in order
    void odFinishJob();           ///< main thread, after the join
    /// main thread, while visiting a deferred frame: work the job runs before it executes the batches (data the next
    /// update cannot change - GDRangeNode's stream uploads / owner-table copies)
    void odAddPreTask(std::function<void()> f) { _odPreTasks.emplace_back(std::move(f)); }

protected:
    friend class Director;
    friend class GroupCommand;

    /**
     * Create and reuse vertex and index buffer for triangleCommand.
     * When queued vertex or index count exceed the limited value, a new vertex or index buffer will be created.
     */
    class TriangleCommandBufferManager
    {
    public:
        ~TriangleCommandBufferManager();

        /**
         * Create a new vertex buffer and a index buffer and push it to cache.
         * @note Should invoke firstly.
         */
        void init();

        /**
         * Reset avalable buffer index to zero.
         * That means when get vertex buffer or index buffer, the earliest created buffer object in the cache will be
         * returned.
         */
        void putbackAllBuffers();

        /**
         * Buffer will be created If next buffer unavailable in the cache, otherwise set the buffer index in order to
         * get the next available buffer.
         */
        void prepareNextBuffer();

        rhi::Buffer* getVertexBuffer() const;  ///< Get the vertex buffer.
        rhi::Buffer* getIndexBuffer() const;   ///< Get the index buffer.

    private:
        void createBuffer();

        int _currentBufferIndex = 0;
        std::vector<rhi::Buffer*> _vertexBufferPool;
        std::vector<rhi::Buffer*> _indexBufferPool;
    };

    inline GroupCommandManager* getGroupCommandManager() const { return _groupCommandManager; }
    void drawBatchedTriangles();
    void drawCustomCommand(RenderCommand* command);
    void drawMeshCommand(RenderCommand* command);

    bool beginFrame();  /// Indicate the begining of a frame
    void waitFrameLatency();   /// OpenDash: RenderContext::waitFrameLatency (before the frame's input is polled)
    bool pollFrameLatency();   /// OpenDash: RenderContext::pollFrameLatency (Draw Divide: may a frame be drawn now)
    /// OpenDash (Draw Divide): commands are queued for this frame's render already - work done during the update (a
    /// RenderTexture drawn into) that must run in this same loop, before its objects are released
    bool hasQueuedCommands() const;
    void endFrame();    /// Finish a frame.

    /// Draw the previews queued triangles and flush previous context
    void flush();

    void flush2D();

    void flush3D();

    void flushTriangles();

    void processRenderCommand(RenderCommand* command);
    void processGroupCommand(GroupCommand*);
    void visitRenderQueue(RenderQueue& queue);
    void doVisitRenderQueue(const std::vector<RenderCommand*>&);

    void fillVerticesAndIndices(const TrianglesCommand* cmd, unsigned int vertexBufferOffset);

    void pushStateBlock();

    void popStateBlock();

    void updateSurface(SurfaceHandle surface, uint32_t width, uint32_t height);

    rhi::RenderPipeline* _renderPipeline = nullptr;

    Viewport _viewport;
    CullMode _cullMode = CullMode::NONE;
    Winding _winding   = Winding::COUNTER_CLOCK_WISE;  // default front face is CCW in GL

    std::stack<int> _commandGroupStack;

    std::vector<RenderQueue> _renderGroups;
    // (OpenDash render thread) the set the commands execute from (render(): _renderGroups; a job: its batch), the detached
    // batches, spare sets, pooled commands the job processed, the snapshot's replaced triangles and their copies
    std::vector<RenderQueue>* _execGroups = &_renderGroups;
    std::vector<std::vector<RenderQueue>> _odBatches;
    std::vector<std::vector<RenderQueue>> _odSpareSets;
    bool _odJob = false;
    std::vector<GroupCommand*> _odGroupReturns;
    std::vector<CallbackCommand*> _odCallbackReturns;
    std::vector<std::pair<TrianglesCommand*, std::pair<void*, void*>>> _odRebased;
    std::vector<unsigned char> _odVertArena, _odIndexArena;
    std::vector<std::function<void()>> _odPreTasks;
    // (deep jobs) the commands' copies of the job being prepared / in flight; the viewport the main thread set while a job ran
    // (a batch carries the viewport it is drawn with)
    struct OdCopies;   // (Renderer.cpp: the copied Custom / Triangles commands)
    OdCopies* _odCopies = nullptr;
    std::vector<Viewport> _odBatchVp;
    // (the job in flight's own batches / viewports / pre-tasks - the main thread fills the pending ones meanwhile)
    std::vector<std::vector<RenderQueue>> _odJobBatches;
    std::vector<Viewport> _odJobVp;
    std::vector<std::function<void()>> _odJobPreTasks;
    Viewport _odVp;
    bool _odVpSet = false;
    void odExecute(std::vector<RenderQueue>& groups);

    std::vector<TrianglesCommand*> _queuedTriangleCommands;

    // the pool for callback commands
    std::vector<CallbackCommand*> _callbackCommandsPool;

    std::vector<GroupCommand*> _groupCommandPool;

    // for TrianglesCommand
    V3F_T2F_C4B _verts[VBO_SIZE];
    unsigned short _indices[INDEX_VBO_SIZE];
    rhi::Buffer* _vertexBuffer = nullptr;
    rhi::Buffer* _indexBuffer  = nullptr;
    TriangleCommandBufferManager _triangleCommandBufferManager;

    rhi::RenderContext* _context = nullptr;
    rhi::RenderPassDesc _renderPassDesc;

    rhi::DepthStencilState* _depthStencilState = nullptr;
    rhi::DepthStencilDesc _dsDesc;

    // Internal structure that has the information for the batches
    struct TriBatchToDraw
    {
        TrianglesCommand* cmd      = nullptr;  // needed for the Material
        unsigned int indicesToDraw = 0;
        unsigned int offset        = 0;
    };
    // capacity of the array of TriBatches
    int _triBatchesToDrawCapacity = 500;
    // the TriBatches
    TriBatchToDraw* _triBatchesToDraw = nullptr;

    unsigned int _queuedTotalVertexCount = 0;
    unsigned int _queuedTotalIndexCount  = 0;
    unsigned int _queuedVertexCount      = 0;
    unsigned int _queuedIndexCount       = 0;
    unsigned int _filledIndex            = 0;
    unsigned int _filledVertex           = 0;

    // stats
    size_t _drawnBatches  = 0;
    size_t _drawnVertices = 0;
    // the flag for checking whether renderer is rendering
    bool _isRendering      = false;
    bool _isDepthTestFor2D = false;

    bool _isModernRHI = false;

    GroupCommandManager* _groupCommandManager = nullptr;

    unsigned int _stencilRef = 0;

    rhi::RenderTarget* _defaultRT = nullptr;
    rhi::RenderTarget* _currentRT = nullptr;  // weak ref

    rhi::RenderTarget* _offscreenRT = nullptr;

    Color _clearColor = Color::black;
    ClearFlag _clearFlag;

    struct ScissorState
    {
        ScissorRect rect;
        bool enabled{false};
    };
    ScissorState _scissorState;

    struct StateBlock
    {
        bool depthTest         = false;
        bool depthWrite        = false;
        rhi::CullMode cullMode = rhi::CullMode::NONE;
    };

    std::deque<StateBlock> _stateBlockStack;
};

}  // namespace ax

/**
 end of support group
 @}
 */
