#!/bin/sh
# Builds an example (./page.sh quads) to examples/<name>/build/index.html: cargo builds the .wasm, cdom's
# tools/cdlits moves its string literals into a table (as cdom.mk's link does), and tools/cdpage writes the page
# with the unchanged shim/cdom.min.js and shim/page.html, the CSS of examples/<name>/ in its head.
set -e
name="${1:-quads}"
here="$(cd "$(dirname "$0")" && pwd)"
top="$(cd "$here/../.." && pwd)"
cargo build --manifest-path "$here/Cargo.toml" --release --target wasm32-unknown-unknown --example "$name"
make -s -f "$top/cdom.mk" CDOM="$top" "$top/tools/out/cdlits" "$top/tools/out/cdpage"
out="$here/examples/$name/build"
mkdir -p "$out"
wasm="$here/target/wasm32-unknown-unknown/release/examples/$(echo "$name" | tr - _).wasm"
"$top/tools/out/cdlits" "$wasm" "$out/app.wasm" "$out/app.wasm.lits"
cd "$here/examples/$name"
"$top/tools/out/cdpage" --css-list . build/index.html.csslist
"$top/tools/out/cdpage" --page "$top/shim/page.html" --out build/index.html --shim "$top/shim/cdom.min.js" \
    --lits build/app.wasm.lits --wasm build/app.wasm --title "$name" --css-dir .
echo "page.sh: wrote $out/index.html"
