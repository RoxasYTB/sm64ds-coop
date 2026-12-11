#!/bin/sh
# Builds web/levelcore.wasm (SM64DS level decoder: NDS fs, LZ10, BMD, textures, KCL).
set -e
cd "$(dirname "$0")"
export PATH="$HOME/.cargo/bin:$HOME/.local/bin:$PATH"
rustup target list --installed | grep -q wasm32-unknown-unknown || rustup target add wasm32-unknown-unknown
cargo build --release --target wasm32-unknown-unknown
cp target/wasm32-unknown-unknown/release/levelcore.wasm ../web/levelcore.wasm
ls -l ../web/levelcore.wasm
