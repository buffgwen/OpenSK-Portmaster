/* Minimal SceGxm API for the PortMaster (Linux, OpenGL ES 3) renderer.
 * Only the surface the engine/gfx sources use is declared here. The implementation lives in
 * engine/gfx/portmaster/gles_gxm.c and gles_programs.c. */
#ifndef OSK_PM_PSP2_GXM_H
#define OSK_PM_PSP2_GXM_H

#include "psp2/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum SceGxmErrorCode {
    SCE_GXM_ERROR_UNINITIALIZED = 0x805B0001u,
    SCE_GXM_ERROR_ALREADY_INITIALIZED = 0x805B0002u,
    SCE_GXM_ERROR_INVALID_POINTER = 0x805B0003u,
    SCE_GXM_ERROR_INVALID_VALUE = 0x805B0004u,
    SCE_GXM_ERROR_INVALID_ALIGNMENT = 0x805B0005u,
    SCE_GXM_ERROR_OUT_OF_MEMORY = 0x805B0006u
} SceGxmErrorCode;

typedef void SceGxmDisplayQueueCallback(const void *callbackData);

typedef struct SceGxmInitializeParams {
    unsigned int flags;
    unsigned int displayQueueMaxPendingCount;
    SceGxmDisplayQueueCallback *displayQueueCallback;
    unsigned int displayQueueCallbackDataSize;
    SceSize parameterBufferSize;
} SceGxmInitializeParams;

typedef enum SceGxmMemoryAttribFlags {
    SCE_GXM_MEMORY_ATTRIB_READ = 1,
    SCE_GXM_MEMORY_ATTRIB_WRITE = 2,
    SCE_GXM_MEMORY_ATTRIB_RW = 3
} SceGxmMemoryAttribFlags;

typedef enum SceGxmAttributeFormat {
    SCE_GXM_ATTRIBUTE_FORMAT_U8 = 0,
    SCE_GXM_ATTRIBUTE_FORMAT_S8,
    SCE_GXM_ATTRIBUTE_FORMAT_U16,
    SCE_GXM_ATTRIBUTE_FORMAT_S16,
    SCE_GXM_ATTRIBUTE_FORMAT_U8N,
    SCE_GXM_ATTRIBUTE_FORMAT_S8N,
    SCE_GXM_ATTRIBUTE_FORMAT_U16N,
    SCE_GXM_ATTRIBUTE_FORMAT_S16N,
    SCE_GXM_ATTRIBUTE_FORMAT_F16,
    SCE_GXM_ATTRIBUTE_FORMAT_F32,
    SCE_GXM_ATTRIBUTE_FORMAT_UNTYPED
} SceGxmAttributeFormat;

typedef enum SceGxmDepthStencilFormat {
    SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24 = 0
} SceGxmDepthStencilFormat;

typedef enum SceGxmPrimitiveType {
    SCE_GXM_PRIMITIVE_TRIANGLES = 0
} SceGxmPrimitiveType;
#define SCE_GXM_PRIMITIVE_TRIANGLE_STRIP 1
#define SCE_GXM_PRIMITIVE_TRIANGLE_FAN 2
#define SCE_GXM_PRIMITIVE_LINES 3
#define SCE_GXM_PRIMITIVE_POINTS 4

typedef enum SceGxmRegionClipMode {
    SCE_GXM_REGION_CLIP_NONE = 0x00000000u,
    SCE_GXM_REGION_CLIP_ALL = 0x40000000u,
    SCE_GXM_REGION_CLIP_OUTSIDE = 0x80000000u,
    SCE_GXM_REGION_CLIP_INSIDE = 0xC0000000u
} SceGxmRegionClipMode;

typedef enum SceGxmDepthFunc {
    SCE_GXM_DEPTH_FUNC_NEVER = 0,
    SCE_GXM_DEPTH_FUNC_LESS,
    SCE_GXM_DEPTH_FUNC_EQUAL,
    SCE_GXM_DEPTH_FUNC_LESS_EQUAL,
    SCE_GXM_DEPTH_FUNC_GREATER,
    SCE_GXM_DEPTH_FUNC_NOT_EQUAL,
    SCE_GXM_DEPTH_FUNC_GREATER_EQUAL,
    SCE_GXM_DEPTH_FUNC_ALWAYS
} SceGxmDepthFunc;

typedef enum SceGxmStencilFunc {
    SCE_GXM_STENCIL_FUNC_NEVER = 0,
    SCE_GXM_STENCIL_FUNC_LESS,
    SCE_GXM_STENCIL_FUNC_EQUAL,
    SCE_GXM_STENCIL_FUNC_LESS_EQUAL,
    SCE_GXM_STENCIL_FUNC_GREATER,
    SCE_GXM_STENCIL_FUNC_NOT_EQUAL,
    SCE_GXM_STENCIL_FUNC_GREATER_EQUAL,
    SCE_GXM_STENCIL_FUNC_ALWAYS
} SceGxmStencilFunc;

typedef enum SceGxmStencilOp {
    SCE_GXM_STENCIL_OP_KEEP = 0,
    SCE_GXM_STENCIL_OP_ZERO,
    SCE_GXM_STENCIL_OP_REPLACE,
    SCE_GXM_STENCIL_OP_INCR,
    SCE_GXM_STENCIL_OP_DECR,
    SCE_GXM_STENCIL_OP_INVERT,
    SCE_GXM_STENCIL_OP_INCR_WRAP,
    SCE_GXM_STENCIL_OP_DECR_WRAP
} SceGxmStencilOp;

typedef enum SceGxmCullMode {
    SCE_GXM_CULL_NONE = 0,
    SCE_GXM_CULL_CW,
    SCE_GXM_CULL_CCW
} SceGxmCullMode;

typedef enum SceGxmColorFormat {
    SCE_GXM_COLOR_FORMAT_A8B8G8R8 = 0,
    SCE_GXM_COLOR_FORMAT_F16F16_GR = 1
} SceGxmColorFormat;

typedef enum SceGxmColorSurfaceType {
    SCE_GXM_COLOR_SURFACE_LINEAR = 0,
    SCE_GXM_COLOR_SURFACE_TILED = 1,
    SCE_GXM_COLOR_SURFACE_SWIZZLED = 2
} SceGxmColorSurfaceType;

typedef enum SceGxmColorSurfaceScaleMode {
    SCE_GXM_COLOR_SURFACE_SCALE_NONE = 0
} SceGxmColorSurfaceScaleMode;

typedef enum SceGxmOutputRegisterSize {
    SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT = 0
} SceGxmOutputRegisterSize;

typedef enum SceGxmDepthStencilSurfaceType {
    SCE_GXM_DEPTH_STENCIL_SURFACE_LINEAR = 0,
    SCE_GXM_DEPTH_STENCIL_SURFACE_TILED = 1
} SceGxmDepthStencilSurfaceType;

typedef enum SceGxmOutputRegisterFormat {
    SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4 = 0,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_HALF2 = 1
} SceGxmOutputRegisterFormat;

typedef enum SceGxmMultisampleMode {
    SCE_GXM_MULTISAMPLE_NONE = 0
} SceGxmMultisampleMode;

typedef enum SceGxmTextureFormat {
    SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR = 1,
    SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1BGR = 2,
    SCE_GXM_TEXTURE_FORMAT_U8_R111 = 3,
    SCE_GXM_TEXTURE_FORMAT_U8_RRRR = 4,
    SCE_GXM_TEXTURE_FORMAT_U8_1RRR = 5,
    SCE_GXM_TEXTURE_FORMAT_U5U6U5_RGB = 6,
    SCE_GXM_TEXTURE_FORMAT_F16F16_00GR = 7,
    SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR = 8,
    SCE_GXM_TEXTURE_FORMAT_UBC2_ABGR = 9,
    SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR = 10,
    SCE_GXM_TEXTURE_FORMAT_UBC4_1RRR = 11,
    SCE_GXM_TEXTURE_FORMAT_UBC5_00GR = 12,
    SCE_GXM_TEXTURE_FORMAT_UBC4_R111 = 13 /* BC4 data in alpha, RGB = 1 (white * coverage) */
} SceGxmTextureFormat;

typedef enum SceGxmTextureFilter {
    SCE_GXM_TEXTURE_FILTER_POINT = 0,
    SCE_GXM_TEXTURE_FILTER_LINEAR = 1
} SceGxmTextureFilter;

typedef enum SceGxmTextureMipFilter {
    SCE_GXM_TEXTURE_MIP_FILTER_DISABLED = 0,
    SCE_GXM_TEXTURE_MIP_FILTER_ENABLED = 1
} SceGxmTextureMipFilter;

typedef enum SceGxmTextureAddrMode {
    SCE_GXM_TEXTURE_ADDR_REPEAT = 0,
    SCE_GXM_TEXTURE_ADDR_CLAMP = 1
} SceGxmTextureAddrMode;

typedef enum SceGxmIndexFormat {
    SCE_GXM_INDEX_FORMAT_U16 = 0,
    SCE_GXM_INDEX_FORMAT_U32 = 1
} SceGxmIndexFormat;

typedef enum SceGxmIndexSource {
    SCE_GXM_INDEX_SOURCE_INDEX_16BIT = 0,
    SCE_GXM_INDEX_SOURCE_INDEX_32BIT = 1,
    SCE_GXM_INDEX_SOURCE_INSTANCE_16BIT = 2,
    SCE_GXM_INDEX_SOURCE_INSTANCE_32BIT = 3
} SceGxmIndexSource;

typedef enum SceGxmFragmentProgramMode {
    SCE_GXM_FRAGMENT_PROGRAM_ENABLED = 0,
    SCE_GXM_FRAGMENT_PROGRAM_DISABLED = 1
} SceGxmFragmentProgramMode;

typedef enum SceGxmDepthWriteMode {
    SCE_GXM_DEPTH_WRITE_ENABLED = 0,
    SCE_GXM_DEPTH_WRITE_DISABLED = 1
} SceGxmDepthWriteMode;

typedef enum SceGxmTwoSidedMode {
    SCE_GXM_TWO_SIDED_DISABLED = 0,
    SCE_GXM_TWO_SIDED_ENABLED = 1
} SceGxmTwoSidedMode;

typedef enum SceGxmDepthStencilForceLoadMode {
    SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_DISABLED = 0,
    SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_ENABLED = 1
} SceGxmDepthStencilForceLoadMode;

typedef enum SceGxmDepthStencilForceStoreMode {
    SCE_GXM_DEPTH_STENCIL_FORCE_STORE_DISABLED = 0,
    SCE_GXM_DEPTH_STENCIL_FORCE_STORE_ENABLED = 1
} SceGxmDepthStencilForceStoreMode;

typedef enum SceGxmSceneFlags {
    SCE_GXM_SCENE_FRAGMENT_SET_DEPENDENCY = 1u << 0,
    SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY = 1u << 1
} SceGxmSceneFlags;

typedef enum SceGxmBlendFunc {
    SCE_GXM_BLEND_FUNC_NONE = 0,
    SCE_GXM_BLEND_FUNC_ADD,
    SCE_GXM_BLEND_FUNC_SUBTRACT,
    SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT,
    SCE_GXM_BLEND_FUNC_MIN,
    SCE_GXM_BLEND_FUNC_MAX
} SceGxmBlendFunc;

typedef enum SceGxmBlendFactor {
    SCE_GXM_BLEND_FACTOR_ZERO = 0,
    SCE_GXM_BLEND_FACTOR_ONE,
    SCE_GXM_BLEND_FACTOR_SRC_COLOR,
    SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR,
    SCE_GXM_BLEND_FACTOR_SRC_ALPHA,
    SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
    SCE_GXM_BLEND_FACTOR_DST_COLOR,
    SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR,
    SCE_GXM_BLEND_FACTOR_DST_ALPHA,
    SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA,
    SCE_GXM_BLEND_FACTOR_SRC_ALPHA_SATURATE,
    SCE_GXM_BLEND_FACTOR_DST_ALPHA_SATURATE
} SceGxmBlendFactor;

typedef enum SceGxmColorMask {
    SCE_GXM_COLOR_MASK_NONE = 0,
    SCE_GXM_COLOR_MASK_A = 1 << 0,
    SCE_GXM_COLOR_MASK_R = 1 << 1,
    SCE_GXM_COLOR_MASK_G = 1 << 2,
    SCE_GXM_COLOR_MASK_B = 1 << 3,
    SCE_GXM_COLOR_MASK_ALL = 15
} SceGxmColorMask;

typedef enum SceGxmTransferFormat {
    SCE_GXM_TRANSFER_FORMAT_U8U8U8U8_ABGR = 0x00060000u
} SceGxmTransferFormat;

typedef enum SceGxmTransferColorKeyMode {
    SCE_GXM_TRANSFER_COLORKEY_NONE = 0,
    SCE_GXM_TRANSFER_COLORKEY_PASS = 1,
    SCE_GXM_TRANSFER_COLORKEY_REJECT = 2
} SceGxmTransferColorKeyMode;

typedef enum SceGxmTransferType {
    SCE_GXM_TRANSFER_LINEAR = 0,
    SCE_GXM_TRANSFER_TILED = 1,
    SCE_GXM_TRANSFER_SWIZZLED = 2
} SceGxmTransferType;

typedef enum SceGxmTransferFlags {
    SCE_GXM_TRANSFER_FRAGMENT_SYNC = 1,
    SCE_GXM_TRANSFER_VERTEX_SYNC = 2
} SceGxmTransferFlags;

typedef enum SceGxmParameterCategory {
    SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE = 0,
    SCE_GXM_PARAMETER_CATEGORY_UNIFORM = 1,
    SCE_GXM_PARAMETER_CATEGORY_SAMPLER = 2,
    SCE_GXM_PARAMETER_CATEGORY_UNIFORM_BUFFER = 4
} SceGxmParameterCategory;

typedef enum SceGxmParameterType {
    SCE_GXM_PARAMETER_TYPE_F32 = 0,
    SCE_GXM_PARAMETER_TYPE_F16 = 1,
    SCE_GXM_PARAMETER_TYPE_C10 = 2,
    SCE_GXM_PARAMETER_TYPE_U32 = 3,
    SCE_GXM_PARAMETER_TYPE_S32 = 4,
    SCE_GXM_PARAMETER_TYPE_U16 = 5,
    SCE_GXM_PARAMETER_TYPE_S16 = 6,
    SCE_GXM_PARAMETER_TYPE_U8 = 7,
    SCE_GXM_PARAMETER_TYPE_S8 = 8,
    SCE_GXM_PARAMETER_TYPE_AGGREGATE = 9
} SceGxmParameterType;

typedef struct SceGxmBlendInfo {
    uint8_t colorMask;
    uint8_t colorFunc : 4;
    uint8_t alphaFunc : 4;
    uint8_t colorSrc : 4;
    uint8_t colorDst : 4;
    uint8_t alphaSrc : 4;
    uint8_t alphaDst : 4;
} SceGxmBlendInfo;

typedef struct SceGxmRenderTarget SceGxmRenderTarget;
typedef struct SceGxmSyncObject SceGxmSyncObject;
typedef struct SceGxmContext SceGxmContext;
typedef struct SceGxmVertexProgram SceGxmVertexProgram;
typedef struct SceGxmFragmentProgram SceGxmFragmentProgram;
typedef struct SceGxmShaderPatcher SceGxmShaderPatcher;
typedef struct SceGxmRegisteredProgram SceGxmRegisteredProgram;
typedef SceGxmRegisteredProgram *SceGxmShaderPatcherId;
typedef struct SceGxmProgram SceGxmProgram;
typedef struct SceGxmProgramParameter SceGxmProgramParameter;

typedef struct SceGxmVertexAttribute {
    uint16_t streamIndex;
    uint16_t offset;
    uint8_t format;
    uint8_t componentCount;
    uint16_t regIndex;
} SceGxmVertexAttribute;

typedef struct SceGxmVertexStream {
    uint16_t stride;
    uint16_t indexSource;
} SceGxmVertexStream;

typedef struct SceGxmTexture {
    const void *data;
    unsigned int format;
    unsigned int width, height;
    unsigned int mip_count;
    unsigned int layout; /* 0 swizzled, 1 linear, 2 tiled, 3 cube */
    unsigned int min_filter, mag_filter, mip_filter;
    unsigned int uaddr, vaddr;
    unsigned int lod_bias;
    unsigned int pm_uid; /* PortMaster owned-texture table id (0 = unnamed/stack texture) */
} SceGxmTexture;

typedef struct SceGxmColorSurface {
    SceGxmColorFormat format;
    SceGxmColorSurfaceType type;
    void *data;
    unsigned int width, height, stride;
    unsigned int enabled;
} SceGxmColorSurface;

typedef struct SceGxmDepthStencilSurface {
    SceGxmDepthStencilFormat format;
    SceGxmDepthStencilSurfaceType type;
    void *depth_data;
    void *stencil_data;
    unsigned int stride;
    float background_depth;
    unsigned char background_stencil;
    unsigned int force_load, force_store;
    unsigned int enabled;
} SceGxmDepthStencilSurface;

typedef struct SceGxmNotification {
    volatile unsigned int *address;
    unsigned int value;
} SceGxmNotification;

typedef struct SceGxmContextParams {
    void *hostMem;
    SceSize hostMemSize;
    void *vdmRingBufferMem;
    SceSize vdmRingBufferMemSize;
    void *vertexRingBufferMem;
    SceSize vertexRingBufferMemSize;
    void *fragmentRingBufferMem;
    SceSize fragmentRingBufferMemSize;
    void *fragmentUsseRingBufferMem;
    SceSize fragmentUsseRingBufferMemSize;
    unsigned int fragmentUsseRingBufferOffset;
} SceGxmContextParams;

typedef struct SceGxmRenderTargetParams {
    uint32_t flags;
    uint16_t width;
    uint16_t height;
    uint16_t scenesPerFrame;
    uint16_t multisampleMode;
    uint32_t multisampleLocations;
    SceUID driverMemBlock;
} SceGxmRenderTargetParams;

typedef void *(SceGxmShaderPatcherHostAllocCallback)(void *userData, SceSize size);
typedef void (SceGxmShaderPatcherHostFreeCallback)(void *userData, void *mem);
typedef void *(SceGxmShaderPatcherBufferAllocCallback)(void *userData, SceSize size);
typedef void (SceGxmShaderPatcherBufferFreeCallback)(void *userData, void *mem);
typedef void *(SceGxmShaderPatcherUsseAllocCallback)(void *userData, SceSize size, unsigned int *usseOffset);
typedef void (SceGxmShaderPatcherUsseFreeCallback)(void *userData, void *mem);

typedef struct SceGxmShaderPatcherParams {
    void *userData;
    SceGxmShaderPatcherHostAllocCallback *hostAllocCallback;
    SceGxmShaderPatcherHostFreeCallback *hostFreeCallback;
    SceGxmShaderPatcherBufferAllocCallback *bufferAllocCallback;
    SceGxmShaderPatcherBufferFreeCallback *bufferFreeCallback;
    void *bufferMem;
    SceSize bufferMemSize;
    SceGxmShaderPatcherUsseAllocCallback *vertexUsseAllocCallback;
    SceGxmShaderPatcherUsseFreeCallback *vertexUsseFreeCallback;
    void *vertexUsseMem;
    SceSize vertexUsseMemSize;
    unsigned int vertexUsseOffset;
    SceGxmShaderPatcherUsseAllocCallback *fragmentUsseAllocCallback;
    SceGxmShaderPatcherUsseFreeCallback *fragmentUsseFreeCallback;
    void *fragmentUsseMem;
    SceSize fragmentUsseMemSize;
    unsigned int fragmentUsseOffset;
} SceGxmShaderPatcherParams;

#define SCE_GXM_MINIMUM_CONTEXT_HOST_MEM_SIZE (2 * 1024)
#define SCE_GXM_DEFAULT_PARAMETER_BUFFER_SIZE (16 * 1024 * 1024)
#define SCE_GXM_DEFAULT_VDM_RING_BUFFER_SIZE (128 * 1024)
#define SCE_GXM_DEFAULT_VERTEX_RING_BUFFER_SIZE (2 * 1024 * 1024)
#define SCE_GXM_DEFAULT_FRAGMENT_RING_BUFFER_SIZE (512 * 1024)
#define SCE_GXM_DEFAULT_FRAGMENT_USSE_RING_BUFFER_SIZE (16 * 1024)
#define SCE_GXM_MAX_VERTEX_ATTRIBUTES 16
#define SCE_GXM_MAX_VERTEX_STREAMS 16
#define SCE_GXM_MAX_TEXTURE_UNITS 16
#define SCE_GXM_MAX_UNIFORM_BUFFERS 14
#define SCE_GXM_TILE_SIZEX 32u
#define SCE_GXM_TILE_SIZEY 32u
#define SCE_GXM_DEPTHSTENCIL_SURFACE_ALIGNMENT 16u
#define SCE_GXM_TEXTURE_ALIGNMENT 16u

int sceGxmInitialize(const SceGxmInitializeParams *params);
int sceGxmTerminate(void);
volatile unsigned int *sceGxmGetNotificationRegion(void);
int sceGxmNotificationWait(const SceGxmNotification *notification);
int sceGxmMapMemory(void *base, SceSize size, SceGxmMemoryAttribFlags attr);
int sceGxmUnmapMemory(void *base);
int sceGxmMapVertexUsseMemory(void *base, SceSize size, unsigned int *offset);
int sceGxmUnmapVertexUsseMemory(void *base);
int sceGxmMapFragmentUsseMemory(void *base, SceSize size, unsigned int *offset);
int sceGxmUnmapFragmentUsseMemory(void *base);
int sceGxmDisplayQueueAddEntry(SceGxmSyncObject *oldBuffer, SceGxmSyncObject *newBuffer, const void *callbackData);
int sceGxmDisplayQueueFinish(void);
int sceGxmSyncObjectCreate(SceGxmSyncObject **syncObject);
int sceGxmSyncObjectDestroy(SceGxmSyncObject *syncObject);
int sceGxmCreateContext(const SceGxmContextParams *params, SceGxmContext **context);
int sceGxmDestroyContext(SceGxmContext *context);
int sceGxmSetVertexProgram(SceGxmContext *context, const SceGxmVertexProgram *vertexProgram);
int sceGxmSetFragmentProgram(SceGxmContext *context, const SceGxmFragmentProgram *fragmentProgram);
int sceGxmReserveVertexDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer);
int sceGxmReserveFragmentDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer);
int sceGxmSetVertexStream(SceGxmContext *context, unsigned int streamIndex, const void *streamData);
int sceGxmSetVertexTexture(SceGxmContext *context, unsigned int textureIndex, const SceGxmTexture *texture);
int sceGxmSetFragmentTexture(SceGxmContext *context, unsigned int textureIndex, const SceGxmTexture *texture);
int sceGxmSetVertexUniformBuffer(SceGxmContext *context, unsigned int bufferIndex, const void *bufferData);
int sceGxmSetFragmentUniformBuffer(SceGxmContext *context, unsigned int bufferIndex, const void *bufferData);
int sceGxmDraw(SceGxmContext *context, SceGxmPrimitiveType primType, SceGxmIndexFormat indexType, const void *indexData, unsigned int indexCount);
int sceGxmDrawInstanced(SceGxmContext *context, SceGxmPrimitiveType primType, SceGxmIndexFormat indexType, const void *indexData, unsigned int indexCount, unsigned int indexWrap);
int sceGxmBeginScene(SceGxmContext *context, unsigned int flags, const SceGxmRenderTarget *renderTarget, const void *validRegion,
                     SceGxmSyncObject *vertexSyncObject, SceGxmSyncObject *fragmentSyncObject, const SceGxmColorSurface *colorSurface,
                     const SceGxmDepthStencilSurface *depthStencil);
int sceGxmEndScene(SceGxmContext *context, const SceGxmNotification *vertexNotification, const SceGxmNotification *fragmentNotification);
void sceGxmSetFrontDepthFunc(SceGxmContext *context, SceGxmDepthFunc depthFunc);
void sceGxmSetBackDepthFunc(SceGxmContext *context, SceGxmDepthFunc depthFunc);
void sceGxmSetFrontFragmentProgramEnable(SceGxmContext *context, SceGxmFragmentProgramMode enable);
void sceGxmSetBackFragmentProgramEnable(SceGxmContext *context, SceGxmFragmentProgramMode enable);
void sceGxmSetFrontDepthWriteEnable(SceGxmContext *context, SceGxmDepthWriteMode enable);
void sceGxmSetBackDepthWriteEnable(SceGxmContext *context, SceGxmDepthWriteMode enable);
void sceGxmSetFrontStencilRef(SceGxmContext *context, unsigned int sref);
void sceGxmSetBackStencilRef(SceGxmContext *context, unsigned int sref);
void sceGxmSetFrontStencilFunc(SceGxmContext *context, SceGxmStencilFunc func, SceGxmStencilOp stencilFail, SceGxmStencilOp depthFail,
                               SceGxmStencilOp depthPass, unsigned char compareMask, unsigned char writeMask);
void sceGxmSetBackStencilFunc(SceGxmContext *context, SceGxmStencilFunc func, SceGxmStencilOp stencilFail, SceGxmStencilOp depthFail,
                              SceGxmStencilOp depthPass, unsigned char compareMask, unsigned char writeMask);
void sceGxmSetFrontDepthBias(SceGxmContext *context, int factor, int units);
void sceGxmSetTwoSidedEnable(SceGxmContext *context, SceGxmTwoSidedMode enable);
void sceGxmSetViewport(SceGxmContext *context, float xOffset, float xScale, float yOffset, float yScale, float zOffset, float zScale);
void sceGxmSetRegionClip(SceGxmContext *context, SceGxmRegionClipMode mode, unsigned int xMin, unsigned int yMin, unsigned int xMax, unsigned int yMax);
void sceGxmSetCullMode(SceGxmContext *context, SceGxmCullMode mode);
void sceGxmFinish(SceGxmContext *context);
int sceGxmPadHeartbeat(const SceGxmColorSurface *displaySurface, SceGxmSyncObject *displaySyncObject);
int sceGxmColorSurfaceInit(SceGxmColorSurface *surface, SceGxmColorFormat colorFormat, SceGxmColorSurfaceType surfaceType,
                           SceGxmColorSurfaceScaleMode scaleMode, SceGxmOutputRegisterSize outputRegisterSize, unsigned int width,
                           unsigned int height, unsigned int strideInPixels, void *data);
int sceGxmDepthStencilSurfaceInit(SceGxmDepthStencilSurface *surface, SceGxmDepthStencilFormat depthStencilFormat,
                                  SceGxmDepthStencilSurfaceType surfaceType, unsigned int strideInSamples, void *depthData, void *stencilData);
void sceGxmDepthStencilSurfaceSetBackgroundDepth(SceGxmDepthStencilSurface *surface, float backgroundDepth);
void sceGxmDepthStencilSurfaceSetBackgroundStencil(SceGxmDepthStencilSurface *surface, unsigned char backgroundStencil);
void sceGxmDepthStencilSurfaceSetForceLoadMode(SceGxmDepthStencilSurface *surface, SceGxmDepthStencilForceLoadMode forceLoad);
void sceGxmDepthStencilSurfaceSetForceStoreMode(SceGxmDepthStencilSurface *surface, SceGxmDepthStencilForceStoreMode forceStore);

int sceGxmProgramCheck(const SceGxmProgram *program);
unsigned int sceGxmProgramGetSize(const SceGxmProgram *program);
SceBool sceGxmProgramIsDiscardUsed(const SceGxmProgram *program);
unsigned int sceGxmProgramGetDefaultUniformBufferSize(const SceGxmProgram *program);
unsigned int sceGxmProgramGetParameterCount(const SceGxmProgram *program);
const SceGxmProgramParameter *sceGxmProgramGetParameter(const SceGxmProgram *program, unsigned int index);
const SceGxmProgramParameter *sceGxmProgramFindParameterByName(const SceGxmProgram *program, const char *name);
SceGxmParameterCategory sceGxmProgramParameterGetCategory(const SceGxmProgramParameter *parameter);
const char *sceGxmProgramParameterGetName(const SceGxmProgramParameter *parameter);
SceGxmParameterType sceGxmProgramParameterGetType(const SceGxmProgramParameter *parameter);
unsigned int sceGxmProgramParameterGetComponentCount(const SceGxmProgramParameter *parameter);
unsigned int sceGxmProgramParameterGetArraySize(const SceGxmProgramParameter *parameter);
unsigned int sceGxmProgramParameterGetResourceIndex(const SceGxmProgramParameter *parameter);
unsigned int sceGxmProgramParameterGetContainerIndex(const SceGxmProgramParameter *parameter);
SceBool sceGxmProgramParameterIsSamplerCube(const SceGxmProgramParameter *parameter);
int sceGxmSetUniformDataF(void *uniformBuffer, const SceGxmProgramParameter *parameter, unsigned int componentOffset,
                         unsigned int componentCount, const float *sourceData);

int sceGxmShaderPatcherCreate(const SceGxmShaderPatcherParams *params, SceGxmShaderPatcher **shaderPatcher);
int sceGxmShaderPatcherDestroy(SceGxmShaderPatcher *shaderPatcher);
int sceGxmShaderPatcherRegisterProgram(SceGxmShaderPatcher *shaderPatcher, const SceGxmProgram *programHeader, SceGxmShaderPatcherId *programId);
int sceGxmShaderPatcherUnregisterProgram(SceGxmShaderPatcher *shaderPatcher, SceGxmShaderPatcherId programId);
int sceGxmShaderPatcherCreateVertexProgram(SceGxmShaderPatcher *shaderPatcher, SceGxmShaderPatcherId programId,
                                           const SceGxmVertexAttribute *attributes, unsigned int attributeCount,
                                           const SceGxmVertexStream *streams, unsigned int streamCount,
                                           SceGxmVertexProgram **vertexProgram);
int sceGxmShaderPatcherCreateFragmentProgram(SceGxmShaderPatcher *shaderPatcher, SceGxmShaderPatcherId programId,
                                             SceGxmOutputRegisterFormat outputFormat, SceGxmMultisampleMode multisampleMode,
                                             const SceGxmBlendInfo *blendInfo, const SceGxmProgram *vertexProgram,
                                             SceGxmFragmentProgram **fragmentProgram);
int sceGxmShaderPatcherReleaseVertexProgram(SceGxmShaderPatcher *shaderPatcher, SceGxmVertexProgram *vertexProgram);
int sceGxmShaderPatcherReleaseFragmentProgram(SceGxmShaderPatcher *shaderPatcher, SceGxmFragmentProgram *fragmentProgram);
unsigned int sceGxmShaderPatcherGetVertexUsseMemAllocated(const SceGxmShaderPatcher *shaderPatcher);
unsigned int sceGxmShaderPatcherGetFragmentUsseMemAllocated(const SceGxmShaderPatcher *shaderPatcher);

int sceGxmTextureInitSwizzled(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat, unsigned int width,
                              unsigned int height, unsigned int mipCount);
int sceGxmTextureInitSwizzledArbitrary(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat, unsigned int width,
                                       unsigned int height, unsigned int mipCount);
int sceGxmTextureInitLinear(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat, unsigned int width,
                            unsigned int height, unsigned int mipCount);
int sceGxmTextureInitTiled(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat, unsigned int width,
                           unsigned int height, unsigned int mipCount);
int sceGxmTextureInitCube(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat, unsigned int width,
                          unsigned int height, unsigned int mipCount);
int sceGxmTextureSetMinFilter(SceGxmTexture *texture, SceGxmTextureFilter minFilter);
int sceGxmTextureSetMagFilter(SceGxmTexture *texture, SceGxmTextureFilter magFilter);
int sceGxmTextureSetMipFilter(SceGxmTexture *texture, SceGxmTextureMipFilter mipFilter);
int sceGxmTextureSetUAddrMode(SceGxmTexture *texture, SceGxmTextureAddrMode addrMode);
int sceGxmTextureSetVAddrMode(SceGxmTexture *texture, SceGxmTextureAddrMode addrMode);
int sceGxmTextureSetLodBias(SceGxmTexture *texture, unsigned int bias);
unsigned int sceGxmTextureGetLodBias(const SceGxmTexture *texture);
int sceGxmTextureSetMipmapCount(SceGxmTexture *texture, unsigned int mipCount);

int sceGxmTransferCopy(uint32_t width, uint32_t height, uint32_t colorKeyValue, uint32_t colorKeyMask,
                       SceGxmTransferColorKeyMode colorKeyMode, SceGxmTransferFormat srcFormat, SceGxmTransferType srcType,
                       const void *srcAddress, uint32_t srcX, uint32_t srcY, int32_t srcStride, SceGxmTransferFormat destFormat,
                       SceGxmTransferType destType, void *destAddress, uint32_t destX, uint32_t destY, int32_t destStride,
                       SceGxmSyncObject *syncObject, uint32_t syncFlags, const SceGxmNotification *notification);
int sceGxmTransferDownscale(SceGxmTransferFormat srcFormat, const void *srcAddress, unsigned int srcX, unsigned int srcY,
                            unsigned int srcWidth, unsigned int srcHeight, int srcStride, SceGxmTransferFormat destFormat,
                            void *destAddress, unsigned int destX, unsigned int destY, int destStride, SceGxmSyncObject *syncObject,
                            unsigned int syncFlags, const SceGxmNotification *notification);
int sceGxmTransferFinish(void);

int sceGxmCreateRenderTarget(const SceGxmRenderTargetParams *params, SceGxmRenderTarget **renderTarget);
int sceGxmDestroyRenderTarget(SceGxmRenderTarget *renderTarget);

#ifdef __cplusplus
}
#endif

#endif
