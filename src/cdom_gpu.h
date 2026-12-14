/* cdom_gpu: a small C API over WebGPU. Link src/cdom_gpu.c to use it (APP_MODULES += gpu).
 *
 * One wasm import per operation, and every GPU object is a small int id the shim keeps (0 is none, and
 * also what a call answers when it failed: no device yet, a bad argument). C never holds a JS object.
 *
 * The flow: cd_gpu_init on a <canvas>, and wait for the ready callback. Then make buffers, textures,
 * samplers and pipelines, bind uniforms and textures to a pipeline's groups, and each frame (from
 * cd_on_frame, say) cd_gpu_frame_begin, any number of cd_gpu_draw, cd_gpu_frame_end.
 *
 * Sizes are in CSS pixels where C gives them (cd_gpu_resize) and the shim multiplies by the screen's
 * devicePixelRatio for the canvas's backing store, so a picture is sharp on a HiDPI screen. A shader that
 * works in CSS pixels takes the CSS size in a uniform; clip space is the same at any ratio.
 *
 * Every draw is a triangle list. The canvas is configured with the browser's preferred format
 * (navigator.gpu.getPreferredCanvasFormat) and premultiplied alpha. */
#ifndef CDOM_GPU_H
#define CDOM_GPU_H
#include <stdint.h>
#include "cdom.h"

/* The ready callback's status. */
#define CD_GPU_OK 0
#define CD_GPU_NO_WEBGPU 1   /* no navigator.gpu: the browser has no WebGPU, or it is off */
#define CD_GPU_NO_ADAPTER 2  /* requestAdapter answered null or failed */
#define CD_GPU_NO_DEVICE 3   /* requestDevice failed, or the canvas has no webgpu context */
#define CD_GPU_LOST 4        /* the device was lost after it was ready (the callback runs a second time) */

typedef void (*cd_gpu_ready_fn)(int32_t status);

/* Starts the async adapter and device request on the canvas element canvas (a cd_id, as cd_open_id
 * answers) and calls ready once, from the event loop, with CD_GPU_OK or an error. Nothing else in this
 * header works before CD_GPU_OK. The canvas's size is its CSS box at the time of the call (and the
 * shim keeps it at that box times devicePixelRatio) until cd_gpu_resize sets one. */
void cd_gpu_init(cd_id canvas, cd_gpu_ready_fn ready);

/* Sets the canvas's CSS size (w by h CSS pixels, its style width and height) and its backing store
 * (w * devicePixelRatio by h * devicePixelRatio, rounded). */
void cd_gpu_resize(uint32_t w, uint32_t h);

/* Buffers. usage is an OR of these; every buffer can also be written (COPY_DST). size is in bytes and
 * rounded up to a multiple of 4. */
#define CD_GPU_VERTEX 1
#define CD_GPU_INDEX 2
#define CD_GPU_UNIFORM 4
#define CD_GPU_STORAGE 8
uint32_t cd_gpu_buffer(uint32_t size, uint32_t usage);
/* Copies len bytes at ptr into buffer at offset (both multiples of 4), read during the call. */
void cd_gpu_write(uint32_t buffer, uint32_t offset, const void *ptr, uint32_t len);

/* Textures: 2D, one mip level, sampled in a shader (texture_2d<f32>). */
#define CD_GPU_RGBA8 0       /* rgba8unorm, 4 bytes a texel */
#define CD_GPU_RGBA8_SRGB 1  /* rgba8unorm-srgb */
#define CD_GPU_R8 2          /* r8unorm, 1 byte a texel (a glyph atlas) */
uint32_t cd_gpu_texture(uint32_t w, uint32_t h, uint32_t format);
/* Copies a w by h block of texels at ptr into tex at 0,0; a row is bytes_per_row bytes apart in C. */
void cd_gpu_texture_write(uint32_t tex, const void *ptr, uint32_t w, uint32_t h, uint32_t bytes_per_row);

/* A sampler, clamp to edge on both axes. */
#define CD_GPU_NEAREST 0
#define CD_GPU_LINEAR 1
uint32_t cd_gpu_sampler(uint32_t filter);

/* The vertex layout descriptor that cd_gpu_pipeline reads: little-endian uint32 words, in this order.
 *
 *     nbuffers
 *     then for each buffer (slot 0, 1, ...):
 *         stride            bytes from one vertex (or instance) to the next
 *         step              CD_GPU_STEP_VERTEX or CD_GPU_STEP_INSTANCE
 *         nattrs
 *         then for each attribute:
 *             location      @location(n) in the vertex shader
 *             format        a CD_GPU_F* below
 *             offset        bytes from the start of the vertex
 *
 * len is the descriptor's size in bytes. A pipeline with no vertex buffers (a shader that builds its
 * corners from @builtin(vertex_index)) passes the one word 0, or ptr 0 and len 0. An array of uint32_t
 * written by hand is the descriptor:
 *
 *     static const uint32_t layout[] = {
 *         1,                                   one buffer
 *         32, CD_GPU_STEP_INSTANCE, 2,         32 bytes an instance, two attributes
 *         0, CD_GPU_F32X4, 0,                  @location(0) vec4f at 0
 *         1, CD_GPU_UNORM8X4, 16,              @location(1) vec4f from 4 bytes at 16
 *     };
 */
#define CD_GPU_STEP_VERTEX 0
#define CD_GPU_STEP_INSTANCE 1
#define CD_GPU_F32 0
#define CD_GPU_F32X2 1
#define CD_GPU_F32X3 2
#define CD_GPU_F32X4 3
#define CD_GPU_UNORM8X4 4
#define CD_GPU_U32 5
#define CD_GPU_U32X2 6
#define CD_GPU_U32X4 7
#define CD_GPU_SINT32 8

/* Blend modes. ALPHA: straight alpha (src * a + dst * (1 - a)). PREMUL: the shader's colour is already
 * multiplied by its alpha. ADD: src + dst. */
#define CD_GPU_BLEND_NONE 0
#define CD_GPU_BLEND_ALPHA 1
#define CD_GPU_BLEND_PREMUL 2
#define CD_GPU_BLEND_ADD 3

/* A render pipeline from WGSL source (len bytes of UTF-8 at wgsl, read during the call) with the vertex
 * and fragment entry points named vs and fs (0-terminated), the vertex layout above and a blend mode.
 * Its bind group layouts are the shader's own ("auto"). A WGSL error is reported on the console; the
 * pipeline's draws then draw nothing. */
uint32_t cd_gpu_pipeline(const char *wgsl, uint32_t len, const char *vs, const char *fs,
    const void *layout, uint32_t layout_len, uint32_t blend);

/* Binds a resource to @group(group) @binding(binding) of pipeline: a buffer (as a uniform or storage
 * buffer, whole), a texture (its default view) or a sampler, by id. A draw uses what is bound when it
 * is made; a change after a draw takes effect from the next one. */
#define CD_GPU_BIND_BUFFER 0
#define CD_GPU_BIND_TEXTURE 1
#define CD_GPU_BIND_SAMPLER 2
void cd_gpu_bind(uint32_t pipeline, uint32_t group, uint32_t binding, uint32_t kind, uint32_t id);

/* A frame: begin clears the canvas to r, g, b, a (0 to 1, straight alpha); each draw records one draw
 * call; end submits them and the browser shows the picture at its next paint. vbufs points at count
 * buffer ids, one per vertex buffer slot of the pipeline's layout, in slot order (0 and 0 for none). */
void cd_gpu_frame_begin(float r, float g, float b, float a);
void cd_gpu_draw(uint32_t pipeline, const uint32_t *vbufs, uint32_t count,
    uint32_t vertex_count, uint32_t instance_count, uint32_t first_instance);
void cd_gpu_frame_end(void);

#endif
