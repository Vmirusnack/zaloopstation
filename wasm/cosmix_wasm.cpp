// Cosmix for the browser: the same DSP (synth/Source/Dsp.h) compiled to WebAssembly and driven by an AudioWorklet.
// A tiny C API; no exceptions, no threads. Built with scripts in wasm/build.sh.
#include "../engine/Source/Core.h"
#include <cstdlib>

namespace
{
struct Inst
{
    ls::Synth synth;
    ls::P p;
    std::vector<float> L, R;
    explicit Inst (int sr) { synth.prepare (sr); L.assign (4096, 0.f); R.assign (4096, 0.f); }
};
}

#define EXPORT extern "C" __attribute__ ((visibility ("default")))

EXPORT void* cx_create (int sampleRate) { return new Inst (sampleRate); }
EXPORT void cx_destroy (void* h) { delete (Inst*) h; }
// parameter by its plugin id ("a_table", "cut", "fx1_p2" ...). Returns 1 when the id is known.
EXPORT int cx_set (void* h, const char* id, float v) { return le::setSynthParam (((Inst*) h)->p, id, v) ? 1 : 0; }
EXPORT void cx_note_on (void* h, int note, float vel) { auto* i = (Inst*) h; i->synth.noteOn (note, vel, i->p); }
EXPORT void cx_note_off (void* h, int note) { ((Inst*) h)->synth.noteOff (note); }
EXPORT void cx_all_off (void* h) { ((Inst*) h)->synth.allOff(); }
EXPORT void cx_bend (void* h, float norm) { ((Inst*) h)->synth.setBend (norm); }
EXPORT void cx_sustain (void* h, int on) { ((Inst*) h)->synth.sustain (on != 0); }
// user wavetable: nFloats float32 values, frames of 2048 samples. Returns 1 on success.
EXPORT int cx_table (void* h, int slot, const float* data, int nFloats)
{
    const int nf = nFloats / ls::kTable;
    if (nf < 1 || nf > ls::kMaxFrames || slot < 0 || slot >= ls::kCustom) return 0;
    ((Inst*) h)->synth.bank().setCustom (slot, ls::buildTableSet (data, nf, "User"));
    return 1;
}
EXPORT void* cx_alloc (int bytes) { return std::malloc ((size_t) bytes); }
EXPORT void cx_free (void* p) { std::free (p); }
// renders n frames (n <= 4096); returns a pointer to 2*n floats: left block then right block
EXPORT float* cx_render (void* h, int n)
{
    auto* i = (Inst*) h; n = std::min (n, 4096);
    std::fill (i->L.begin(), i->L.begin() + n, 0.f); std::fill (i->R.begin(), i->R.begin() + n, 0.f);
    i->synth.render (i->L.data(), i->R.data(), n, i->p);
    return i->L.data();   // L and R are separate vectors: expose both pointers below
}
EXPORT float* cx_right (void* h) { return ((Inst*) h)->R.data(); }
EXPORT int cx_active (void* h) { return ((Inst*) h)->synth.activeVoices(); }
