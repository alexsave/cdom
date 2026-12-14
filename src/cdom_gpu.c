/* cdom_gpu: the WebGPU imports and the export that answers init (cdom_gpu.h). Separate from cdom.c so an
 * app without a GPU does not carry them. */
#include "cdom.h"
#include "cdom_gpu.h"

#define IMPORT(n) __attribute__((import_module("cdom"), import_name(n)))
#define EXPORT(n) __attribute__((export_name(n)))

IMPORT("gpu_init") void j_gpu_init(cd_id canvas);
IMPORT("gpu_resize") void j_gpu_resize(uint32_t w, uint32_t h);
IMPORT("gpu_buffer") uint32_t j_gpu_buffer(uint32_t size, uint32_t usage);
IMPORT("gpu_write") void j_gpu_write(uint32_t buffer, uint32_t offset, const void *ptr, uint32_t len);
IMPORT("gpu_texture") uint32_t j_gpu_texture(uint32_t w, uint32_t h, uint32_t format);
IMPORT("gpu_texture_write") void j_gpu_texture_write(uint32_t tex, const void *ptr, uint32_t w, uint32_t h,
    uint32_t bytes_per_row);
IMPORT("gpu_sampler") uint32_t j_gpu_sampler(uint32_t filter);
IMPORT("gpu_pipeline") uint32_t j_gpu_pipeline(const char *wgsl, uint32_t len, const char *vs, uint32_t vs_len,
    const char *fs, uint32_t fs_len, const void *layout, uint32_t layout_len, uint32_t blend);
IMPORT("gpu_bind") void j_gpu_bind(uint32_t pipeline, uint32_t group, uint32_t binding, uint32_t kind, uint32_t id);
IMPORT("gpu_frame_begin") void j_gpu_frame_begin(float r, float g, float b, float a);
IMPORT("gpu_draw") void j_gpu_draw(uint32_t pipeline, const uint32_t *vbufs, uint32_t count,
    uint32_t vertex_count, uint32_t instance_count, uint32_t first_instance);
IMPORT("gpu_frame_end") void j_gpu_frame_end(void);

static cd_gpu_ready_fn ready_fn;

static uint32_t length(const char *s) {
    uint32_t n = 0;
    while (s && s[n]) n++;
    return n;
}

void cd_gpu_init(cd_id canvas, cd_gpu_ready_fn ready) {
    ready_fn = ready;
    j_gpu_init(canvas);
}
void cd_gpu_resize(uint32_t w, uint32_t h) { j_gpu_resize(w, h); }
uint32_t cd_gpu_buffer(uint32_t size, uint32_t usage) { return j_gpu_buffer(size, usage); }
void cd_gpu_write(uint32_t buffer, uint32_t offset, const void *ptr, uint32_t len) {
    j_gpu_write(buffer, offset, ptr, len);
}
uint32_t cd_gpu_texture(uint32_t w, uint32_t h, uint32_t format) { return j_gpu_texture(w, h, format); }
void cd_gpu_texture_write(uint32_t tex, const void *ptr, uint32_t w, uint32_t h, uint32_t bytes_per_row) {
    j_gpu_texture_write(tex, ptr, w, h, bytes_per_row);
}
uint32_t cd_gpu_sampler(uint32_t filter) { return j_gpu_sampler(filter); }
uint32_t cd_gpu_pipeline(const char *wgsl, uint32_t len, const char *vs, const char *fs,
    const void *layout, uint32_t layout_len, uint32_t blend) {
    return j_gpu_pipeline(wgsl, len, vs, length(vs), fs, length(fs), layout, layout_len, blend);
}
void cd_gpu_bind(uint32_t pipeline, uint32_t group, uint32_t binding, uint32_t kind, uint32_t id) {
    j_gpu_bind(pipeline, group, binding, kind, id);
}
void cd_gpu_frame_begin(float r, float g, float b, float a) { j_gpu_frame_begin(r, g, b, a); }
void cd_gpu_draw(uint32_t pipeline, const uint32_t *vbufs, uint32_t count,
    uint32_t vertex_count, uint32_t instance_count, uint32_t first_instance) {
    j_gpu_draw(pipeline, vbufs, count, vertex_count, instance_count, first_instance);
}
void cd_gpu_frame_end(void) { j_gpu_frame_end(); }

/* The shim calls this once the device is ready or could not be had, and again if it is lost. */
EXPORT("cd_gpu_ready_done") void cd_gpu_ready_done(int32_t status) {
    if (ready_fn) ready_fn(status);
    cd_flush();
}
