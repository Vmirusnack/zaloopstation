# Cosmix in WebAssembly

The same DSP as the VST3 and the native engine (`synth/Source/Dsp.h`), compiled to WebAssembly and played by an AudioWorklet.
The page uses it when there is no native engine (browser, phone), so Cosmix tracks sound everywhere.

- `cosmix_wasm.cpp`: small C API (`cx_create`, `cx_set`, `cx_note_on`, `cx_render` ...)
- `build.sh`: builds `cosmix.wasm` with Zig's bundled clang and WASI libc++ (`pip install ziglang`), no Emscripten
- `cxw.js`: the worklet and the page glue; `embed.py` writes it, with the wasm as base64, into `app/www/index.html`
- `test.mjs` / `test_native.cpp`: render the same notes through wasm and through native code; the checksums must be identical

Rebuild: `./wasm/build.sh && python3 wasm/embed.py`
