//! demo/gpu_quads in Rust: 10,000 instanced anti-aliased rounded rectangles that move each frame, one draw call,
//! on the unchanged shim/cdom.js and page.html. ./page.sh quads builds it to examples/quads/build/index.html.
#![allow(static_mut_refs)]

use cdom_sys::*;
use core::ffi::c_char;

#[global_allocator]
static ALLOC: CdomAlloc = CdomAlloc;

const W: f32 = 960.0;
const H: f32 = 600.0;
const COUNT: usize = 10000;

/// One instance: the rectangle (x, y, w, h in CSS pixels), its colour (RGBA bytes) and its corner radius.
#[repr(C)]
#[derive(Clone, Copy)]
struct Quad {
    x: f32,
    y: f32,
    w: f32,
    h: f32,
    colour: u32,
    radius: f32,
}

const ZERO: Quad = Quad { x: 0.0, y: 0.0, w: 0.0, h: 0.0, colour: 0, radius: 0.0 };
static mut QUADS: [Quad; COUNT] = [ZERO; COUNT];
static mut VEL: [[f32; 2]; COUNT] = [[0.0; 2]; COUNT];
static mut PIPELINE: u32 = 0;
static mut INSTANCES: u32 = 0;
static mut STATUS: cd_id = 0;
static mut LAST_MS: f64 = 0.0;

static SHADER: &str = include_str!("quads.wgsl");

static LAYOUT: [u32; 13] = [
    1,
    core::mem::size_of::<Quad>() as u32, CD_GPU_STEP_INSTANCE, 3,
    0, CD_GPU_F32X4, 0,
    1, CD_GPU_UNORM8X4, 16,
    2, CD_GPU_F32, 20,
];

fn c(s: &core::ffi::CStr) -> *const c_char {
    s.as_ptr()
}

fn frand(lo: f32, hi: f32) -> f32 {
    lo + (hi - lo) * (unsafe { cd_rand() } % 10000) as f32 / 10000.0
}

fn seed() {
    let quads = unsafe { &mut QUADS };
    let vel = unsafe { &mut VEL };
    for i in 0..COUNT {
        let q = &mut quads[i];
        q.w = frand(6.0, 28.0);
        q.h = frand(6.0, 28.0);
        q.x = frand(0.0, W - q.w);
        q.y = frand(0.0, H - q.h);
        q.radius = frand(1.0, q.w.min(q.h) * 0.5);
        let d = unsafe { cd_rand() };
        q.colour = (64 + (d & 191)) | ((64 + ((d >> 8) & 191)) << 8) | ((96 + ((d >> 16) & 159)) << 16) | (0xd0 << 24);
        vel[i] = [frand(-90.0, 90.0), frand(-90.0, 90.0)];
    }
}

fn step(dt: f32) {
    let quads = unsafe { &mut QUADS };
    let vel = unsafe { &mut VEL };
    for (q, v) in quads.iter_mut().zip(vel.iter_mut()) {
        q.x += v[0] * dt;
        q.y += v[1] * dt;
        if q.x < 0.0 { q.x = 0.0; v[0] = -v[0]; }
        if q.y < 0.0 { q.y = 0.0; v[1] = -v[1]; }
        if q.x > W - q.w { q.x = W - q.w; v[0] = -v[0]; }
        if q.y > H - q.h { q.y = H - q.h; v[1] = -v[1]; }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn cd_on_frame(ms: f64) {
    unsafe {
        let dt = if LAST_MS > 0.0 { ((ms - LAST_MS) / 1000.0).min(0.1) as f32 } else { 0.0 };
        LAST_MS = ms;
        step(dt);
        cd_gpu_write(INSTANCES, 0, QUADS.as_ptr().cast(), core::mem::size_of_val(&QUADS) as u32);
        cd_gpu_frame_begin(0.043, 0.063, 0.125, 1.0);
        cd_gpu_draw(PIPELINE, &INSTANCES, 1, 6, COUNT as u32, 0);
        cd_gpu_frame_end();
    }
}

unsafe extern "C" fn ready(status: i32) {
    unsafe {
        if status != CD_GPU_OK as i32 {
            cd_set_text_node(STATUS, cd_tmpz(c(c"WebGPU failed to start")));
            cd_frames(false);
            return;
        }
        cd_gpu_resize(W as u32, H as u32);
        static VIEW: [f32; 4] = [W, H, 0.0, 0.0];
        let uniforms = cd_gpu_buffer(16, CD_GPU_UNIFORM);
        cd_gpu_write(uniforms, 0, VIEW.as_ptr().cast(), 16);
        INSTANCES = cd_gpu_buffer(core::mem::size_of_val(&QUADS) as u32, CD_GPU_VERTEX);
        PIPELINE = cd_gpu_pipeline(SHADER.as_ptr().cast(), SHADER.len() as u32, c(c"vs"), c(c"fs"),
            LAYOUT.as_ptr().cast(), core::mem::size_of_val(&LAYOUT) as u32, CD_GPU_BLEND_PREMUL);
        cd_gpu_bind(PIPELINE, 0, 0, CD_GPU_BIND_BUFFER, uniforms);
        cd_set_text_node(STATUS, cd_tmpz(c(c"10000 rounded rectangles from Rust, one draw call")));
        cd_frames(true);
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn cd_main() {
    unsafe {
        cd_open(cd_tmpz(c(c"main")));
        cd_class(cd_tmpz(c(c"stage")));
        cd_open(cd_tmpz(c(c"h1")));
        cd_text(cd_tmpz(c(c"GPU quads (Rust)")));
        cd_close();
        cd_open(cd_tmpz(c(c"p")));
        cd_text(cd_tmpz(c(c"Starting WebGPU")));
        STATUS = cd_id_new();
        cd_name_text(STATUS);
        cd_close();
        let canvas = cd_open_id(cd_tmpz(c(c"canvas")));
        cd_class(cd_tmpz(c(c"view")));
        cd_close();
        cd_close();
        seed();
        cd_gpu_init(canvas, Some(ready));
    }
}
