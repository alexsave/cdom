# cdom-sys

cdom's C API for Rust. A Rust app builds to one `.wasm` that runs on the unchanged `shim/cdom.js` and `shim/page.html`, the same as a C app.

- `build.rs` compiles `src/cdom.c`, `src/mini.c` and `src/cdom_gpu.c` for `wasm32-unknown-unknown` with cdom.mk's own flags (`CDOM_OPT` and `CDOM_CFLAGS`, which it asks make for), into a static library that is linked whole, so every export the shim calls is in the module.
- `src/bindings.rs` is bindgen's output for `cdom.h` and `cdom_gpu.h`, checked in: a user needs no bindgen. `./regen.sh` writes it again after a header changes (`cargo install bindgen-cli`).
- `src/lib.rs` adds `CdomAlloc`, the global allocator an app must use, and `tmp(&str)`.

## What an app needs

1. **The target and the C compiler.** `rustup target add wasm32-unknown-unknown`, and a clang that targets wasm32 (`WASM_CC`, as in cdom.mk; `clang` unless set) and `make`.
2. **A cdylib.** `crate-type = ["cdylib"]`: no entry point, and the memory is exported as `memory`, which is what cdom.mk's `--no-entry` and `--export-memory` give a C app.
3. **The link flags** that a Rust cdylib does not already have, in the app's `.cargo/config.toml` (copy this crate's): `--stack-first` and the `--export-if-defined` of the string table's bounds and `cd_lits_stamp`. Cargo gives a build script's link arguments to no other crate, so they cannot come from here.
4. **The entry point.** The shim calls the export `cd_start` (in cdom.c), which calls the app's `cd_main`. Rust defines it, and any hook it wants (`cd_on_frame`, ...), as `#[unsafe(no_mangle)] pub extern "C" fn`; a hook it leaves out keeps cdom's empty weak default.
5. **One heap.** cdom's heap owns the memory from `__heap_base` up and grows it with `memory.grow`; Rust's default allocator also grows it, and the two would hand out the same pages. So:

   ```rust
   #[global_allocator]
   static ALLOC: cdom_sys::CdomAlloc = cdom_sys::CdomAlloc;
   ```

6. **Strings.** cdom.h's `cd_open("div")` is a C macro that bindgen cannot carry, so Rust calls the function with a `cd_str`: `cd_open(cd_tmpz(c"div".as_ptr()))`, or `cdom_sys::tmp("div")`. A C string literal in read-only data is its own id once the linker defines `__rodata_start` (below); any other string is read when it is used.
7. **The page.** After cargo, `tools/cdlits` takes the module apart from its string table and `tools/cdpage` writes the page, the two steps cdom.mk's rules run. `./page.sh <example>` does all three.

## `__rodata_start` and the linker

cdom.c needs `__rodata_start` and `__rodata_end`, which wasm-ld defines from LLVM 23 on. rustc links with its own rust-lld (LLVM 22 in Rust 1.97), which does not. So `build.rs` asks rustc for its LLVM version, and below 23 it also links `rodata_fallback.c`, which puts both symbols at one address: nothing counts as read-only data, every runtime string is read on each use, and `cd_bound_set` and the shim's string cache lose a literal's id. It says so in a cargo warning. To link with wasm-ld 23 instead, set `-C linker=/usr/lib/llvm-23/bin/wasm-ld` in the app's rustflags and `CDOM_SYS_RODATA=linker`.

## A tiny example

```rust
use cdom_sys::*;

#[global_allocator]
static ALLOC: CdomAlloc = CdomAlloc;

#[unsafe(no_mangle)]
pub extern "C" fn cd_main() {
    unsafe {
        cd_open(cd_tmpz(c"p".as_ptr()));
        cd_text(tmp("Hello from Rust"));
        cd_close();
    }
}
```

`examples/quads` is the GPU module's smoke demo (`demo/gpu_quads` in C): 10,000 instanced anti-aliased rounded rectangles that move each frame, one draw call. `./page.sh quads` writes `examples/quads/build/index.html`.
