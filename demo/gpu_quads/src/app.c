/* The gpu module's smoke demo: 10,000 rounded rectangles, each one instance of one draw call. C moves them
 * every frame and writes the whole instance buffer; the shader builds each quad's corners from the vertex
 * index and cuts the rounded corners with a signed distance, anti-aliased over one pixel. */
#include "cdom.h"
#include "cdom_gpu.h"

#define W 960
#define H 600
#define COUNT 10000

/* One instance: the rectangle (x, y, w, h in CSS pixels), its colour (RGBA bytes) and its corner radius. */
typedef struct {
    float x, y, w, h;
    uint32_t colour;
    float radius;
} quad;

static quad quads[COUNT];
static float vx[COUNT], vy[COUNT];
static float view[4] = {W, H, 0, 0};
static uint32_t pipeline, instances, uniforms;
static cd_id canvas, status_text;

static const char shader[] =
    "struct View { size: vec2f, pad: vec2f };\n"
    "@group(0) @binding(0) var<uniform> view: View;\n"
    "struct Out {\n"
    "    @builtin(position) pos: vec4f,\n"
    "    @location(0) local: vec2f,\n"
    "    @location(1) half: vec2f,\n"
    "    @location(2) colour: vec4f,\n"
    "    @location(3) radius: f32,\n"
    "};\n"
    "@vertex fn vs(@builtin(vertex_index) v: u32, @location(0) rect: vec4f, @location(1) colour: vec4f,\n"
    "        @location(2) radius: f32) -> Out {\n"
    "    var corners = array<vec2f, 6>(vec2f(0, 0), vec2f(1, 0), vec2f(0, 1), vec2f(0, 1), vec2f(1, 0), vec2f(1, 1));\n"
    "    let c = corners[v];\n"
    "    let half = rect.zw * 0.5;\n"
    "    let local = (c * 2.0 - 1.0) * (half + 1.0);\n"
    "    let p = rect.xy + half + local;\n"
    "    var o: Out;\n"
    "    o.pos = vec4f(p.x / view.size.x * 2.0 - 1.0, 1.0 - p.y / view.size.y * 2.0, 0.0, 1.0);\n"
    "    o.local = local;\n"
    "    o.half = half;\n"
    "    o.colour = colour;\n"
    "    o.radius = radius;\n"
    "    return o;\n"
    "}\n"
    "@fragment fn fs(i: Out) -> @location(0) vec4f {\n"
    "    let q = abs(i.local) - i.half + i.radius;\n"
    "    let d = length(max(q, vec2f(0.0))) + min(max(q.x, q.y), 0.0) - i.radius;\n"
    "    let aa = max(fwidth(d), 0.0001);\n"
    "    let cover = clamp(0.5 - d / aa, 0.0, 1.0) * i.colour.a;\n"
    "    return vec4f(i.colour.rgb * cover, cover);\n"
    "}\n";

static const uint32_t layout[] = {
    1,
    sizeof(quad), CD_GPU_STEP_INSTANCE, 3,
    0, CD_GPU_F32X4, 0,
    1, CD_GPU_UNORM8X4, 16,
    2, CD_GPU_F32, 20,
};

static float frand(float lo, float hi) { return lo + (hi - lo) * (float)(cd_rand() % 10000u) / 10000.0f; }

static void seed(void) {
    for (uint32_t i = 0; i < COUNT; i++) {
        quad *q = &quads[i];
        q->w = frand(6, 28);
        q->h = frand(6, 28);
        q->x = frand(0, W - q->w);
        q->y = frand(0, H - q->h);
        q->radius = frand(1, (q->w < q->h ? q->w : q->h) * 0.5f);
        uint32_t d = cd_rand();
        q->colour = (64 + (d & 191u)) | ((64 + ((d >> 8) & 191u)) << 8) | ((96 + ((d >> 16) & 159u)) << 16) | (0xd0u << 24);
        vx[i] = frand(-90, 90);
        vy[i] = frand(-90, 90);
    }
}

static double last_ms;

static void move(float dt) {
    for (uint32_t i = 0; i < COUNT; i++) {
        quad *q = &quads[i];
        q->x += vx[i] * dt;
        q->y += vy[i] * dt;
        if (q->x < 0) { q->x = 0; vx[i] = -vx[i]; }
        if (q->y < 0) { q->y = 0; vy[i] = -vy[i]; }
        if (q->x > W - q->w) { q->x = W - q->w; vx[i] = -vx[i]; }
        if (q->y > H - q->h) { q->y = H - q->h; vy[i] = -vy[i]; }
    }
}

void cd_on_frame(double ms) {
    float dt = last_ms ? (float)(ms - last_ms) / 1000.0f : 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    last_ms = ms;
    move(dt);
    cd_gpu_write(instances, 0, quads, sizeof quads);
    cd_gpu_frame_begin(0.043f, 0.063f, 0.125f, 1.0f);
    cd_gpu_draw(pipeline, &instances, 1, 6, COUNT, 0);
    cd_gpu_frame_end();
}

static void ready(int32_t status) {
    if (status != CD_GPU_OK) {
        cd_set_text_node(status_text, status == CD_GPU_NO_WEBGPU ? "No WebGPU in this browser" : "WebGPU failed to start");
        cd_frames(false);
        return;
    }
    cd_gpu_resize(W, H);
    uniforms = cd_gpu_buffer(sizeof view, CD_GPU_UNIFORM);
    cd_gpu_write(uniforms, 0, view, sizeof view);
    instances = cd_gpu_buffer(sizeof quads, CD_GPU_VERTEX);
    pipeline = cd_gpu_pipeline(shader, sizeof shader - 1, "vs", "fs", layout, sizeof layout, CD_GPU_BLEND_PREMUL);
    cd_gpu_bind(pipeline, 0, 0, CD_GPU_BIND_BUFFER, uniforms);
    cd_set_text_node(status_text, "10000 rounded rectangles, one draw call");
    cd_frames(true);
}

void cd_main(void) {
    cd_open("main"); cd_class("stage");
    cd_open("h1"); cd_text("GPU quads"); cd_close();
    cd_open("p"); cd_text("Starting WebGPU"); cd_name_text(status_text = cd_id_new()); cd_close();
    canvas = cd_open_id("canvas"); cd_class("view"); cd_close();
    cd_close();
    seed();
    cd_gpu_init(canvas, ready);
}
