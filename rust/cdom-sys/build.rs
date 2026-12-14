// Builds cdom's C for wasm32 into a static library that every crate using cdom-sys links whole, so the exports
// the shim calls (cd_start, cd_event, cd_gpu_ready_done, ...) are always in the module. The compile flags are
// cdom.mk's own (CDOM_OPT and CDOM_CFLAGS, printed by make), never a copy of them.
//
// WASM_CC names the clang (cdom.mk's WASM_CC, clang unless set). CDOM_SYS_RODATA: "linker" (the linker defines
// __rodata_start and __rodata_end, wasm-ld from LLVM 23 on) or "fallback" (they are defined here at one address,
// so no pointer counts as read-only data: every runtime string is read on each use, and cd_bound_set and the
// shim's string cache lose a literal's id). Unset, the choice follows the LLVM version rustc reports, since
// rustc links with its own rust-lld unless told otherwise.
use std::env;
use std::path::PathBuf;
use std::process::Command;

fn make_var(top: &PathBuf, name: &str) -> String {
    let script = format!("cdom-print-var:\n\t@echo $({})\n", name);
    let mut child = Command::new("make")
        .args(["-s", "--no-print-directory", "-f"])
        .arg(top.join("cdom.mk"))
        .args(["-f", "-", "cdom-print-var"])
        .arg(format!("CDOM={}", top.display()))
        .stdin(std::process::Stdio::piped())
        .stdout(std::process::Stdio::piped())
        .spawn()
        .expect("cdom-sys: make is needed to read cdom.mk's flags");
    use std::io::Write;
    child.stdin.take().unwrap().write_all(script.as_bytes()).unwrap();
    let out = child.wait_with_output().unwrap();
    assert!(out.status.success(), "cdom-sys: make could not print {} from cdom.mk", name);
    String::from_utf8(out.stdout).unwrap().trim().to_string()
}

fn rustc_llvm_major() -> u32 {
    let rustc = env::var("RUSTC").unwrap_or_else(|_| "rustc".into());
    let out = Command::new(rustc).arg("-vV").output().map(|o| String::from_utf8_lossy(&o.stdout).into_owned());
    out.ok()
        .and_then(|text| text.lines().find_map(|l| l.strip_prefix("LLVM version: ").map(str::to_string)))
        .and_then(|v| v.split('.').next().and_then(|m| m.parse().ok()))
        .unwrap_or(0)
}

fn main() {
    let here = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let top = here.join("../..").canonicalize().unwrap();
    let src = top.join("src");
    let target = env::var("TARGET").unwrap();
    if !target.starts_with("wasm32") {
        // A host build (cargo check, docs) has the bindings and no C.
        return;
    }
    let opt = make_var(&top, "CDOM_OPT");
    let cflags = make_var(&top, "CDOM_CFLAGS");
    let mut files = vec![src.join("cdom.c"), src.join("mini.c"), src.join("cdom_gpu.c")];
    let rodata = env::var("CDOM_SYS_RODATA").unwrap_or_else(|_| {
        if rustc_llvm_major() >= 23 { "linker".into() } else { "fallback".into() }
    });
    if rodata == "fallback" {
        println!("cargo:warning=cdom-sys: the linker is older than LLVM 23, so __rodata_start comes from rodata_fallback.c (see build.rs)");
        files.push(here.join("rodata_fallback.c"));
    }
    let mut build = cc::Build::new();
    build.compiler(env::var("WASM_CC").unwrap_or_else(|_| "clang".into()));
    build.no_default_flags(true).cargo_metadata(false);
    for flag in opt.split_whitespace().chain(cflags.split_whitespace()) {
        build.flag(flag);
    }
    for f in &files {
        build.file(f);
        println!("cargo:rerun-if-changed={}", f.display());
    }
    build.compile("cdom");
    let out = PathBuf::from(env::var("OUT_DIR").unwrap());
    println!("cargo:rustc-link-search=native={}", out.display());
    println!("cargo:rustc-link-lib=static:+whole-archive=cdom");
    for h in ["cdom.h", "cdom_gpu.h"] {
        println!("cargo:rerun-if-changed={}", src.join(h).display());
    }
    println!("cargo:rerun-if-changed={}", top.join("cdom.mk").display());
    println!("cargo:rerun-if-env-changed=WASM_CC");
    println!("cargo:rerun-if-env-changed=CDOM_SYS_RODATA");
    // cdom.mk's link flags that a Rust cdylib does not already have are in .cargo/config.toml (README.md): cargo
    // gives a build script's link arguments to no other crate, so the app's own build sets them.
}
