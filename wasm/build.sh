#!/bin/sh
# Builds wasm/cosmix.wasm with Zig's bundled clang + WASI libc/libc++ (pip install ziglang). No Emscripten needed.
set -e
cd "$(dirname "$0")"
python3 -m ziglang c++ -target wasm32-wasi -mexec-model=reactor -O2 -std=c++17 -fno-exceptions -fno-rtti -include mutex_shim.h -msimd128 \
  -Wl,--export-dynamic -Wl,--strip-all -Wl,--initial-memory=16777216 -Wl,--max-memory=134217728 -Wl,-z,stack-size=1048576 \
  -o cosmix.wasm cosmix_wasm.cpp
ls -l cosmix.wasm
