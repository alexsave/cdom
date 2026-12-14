//! cdom's C API for Rust: bindgen's bindings to cdom.h and cdom_gpu.h (src/bindings.rs, made by regen.sh), the C
//! built for wasm32 by build.rs, and CdomAlloc, the global allocator a cdom app must use (README.md).
#![no_std]
#![allow(non_camel_case_types, non_upper_case_globals, non_snake_case, dead_code)]

include!("bindings.rs");

use core::alloc::{GlobalAlloc, Layout};

unsafe extern "C" {
    fn malloc(n: usize) -> *mut u8;
    fn free(p: *mut u8);
    fn realloc(p: *mut u8, n: usize) -> *mut u8;
}

/// Rust's allocations from cdom's heap. cdom's heap owns the memory from __heap_base up and grows it with
/// memory.grow, so a second allocator that also grows the memory (Rust's default on wasm32) would hand out pages
/// cdom counts as its own. One heap: `#[global_allocator] static A: cdom_sys::CdomAlloc = cdom_sys::CdomAlloc;`.
/// cdom's blocks are 8-byte aligned; a larger alignment takes more and keeps the block's start before the
/// aligned pointer.
pub struct CdomAlloc;

const NATURAL: usize = 8;

unsafe impl GlobalAlloc for CdomAlloc {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        unsafe {
            if layout.align() <= NATURAL {
                return malloc(layout.size());
            }
            let base = malloc(layout.size() + layout.align());
            let at = ((base as usize + 4 + layout.align() - 1) & !(layout.align() - 1)) as *mut u8;
            *(at as *mut usize).sub(1) = base as usize;
            at
        }
    }
    unsafe fn dealloc(&self, ptr: *mut u8, layout: Layout) {
        unsafe {
            if layout.align() <= NATURAL {
                free(ptr);
            } else {
                free(*(ptr as *mut usize).sub(1) as *mut u8);
            }
        }
    }
    unsafe fn realloc(&self, ptr: *mut u8, layout: Layout, new_size: usize) -> *mut u8 {
        unsafe {
            if layout.align() <= NATURAL {
                return realloc(ptr, new_size);
            }
            let fresh = self.alloc(Layout::from_size_align_unchecked(new_size, layout.align()));
            core::ptr::copy_nonoverlapping(ptr, fresh, core::cmp::min(layout.size(), new_size));
            self.dealloc(ptr, layout);
            fresh
        }
    }
}

/// A Rust string as a cdom string: its bytes are read by the next call that takes a cd_str (cd_tmp in cdom.h).
pub fn tmp(s: &str) -> cd_str {
    unsafe { cd_tmp(s.as_ptr() as *const core::ffi::c_char, s.len() as u32) }
}
