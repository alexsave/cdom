#!/bin/sh
# Writes src/bindings.rs from cdom.h and cdom_gpu.h with bindgen (cargo install bindgen-cli), for wasm32. Run it after
# a change to either header and commit the result: users of the crate never need bindgen.
# -fvisibility=default: wasm32 makes declarations hidden by default, and bindgen skips a hidden function.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
top="$(cd "$here/../.." && pwd)"
bindgen "$here/wrapper.h" -o "$here/src/bindings.rs" \
    --allowlist-function 'cd_.*' --allowlist-type 'cd_.*' --allowlist-var 'CD_.*' \
    --use-core --no-layout-tests --no-doc-comments \
    -- --target=wasm32 -fvisibility=default -std=c23 -nostdlib -isystem "$top/src/libc" -I"$top/src"
