// Cosmix effect rack: four slots after the synth voices. Plain C++ (no JUCE); the effects themselves are the ones of Loop Engine (engine/Source/Fx.h).
// Every slot has a type and four knobs (0..1). The table below says what each knob means for each type, the page and the plugin use the same table.
#pragma once
#include "../../engine/Source/Fx.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace ls
{
constexpr int kRackSlots = 4, kRackTypes = 8;

struct RackKnob { const char* label; int idx; float lo, hi; bool log; float def; };   // idx = position in FxSpec::v; def = default position 0..1
struct RackDef { const char* name; le::FxType t; int n; RackKnob k[4]; };

inline const RackDef& rackDef (int type)
{
    static const RackDef defs[kRackTypes] = {
        { "Off", le::FxType::None, 0, {} },
        { "Distortion", le::FxType::Dist, 3, { { "Drive", 0, 0.f, 36.f, false, 0.4f }, { "Tone", 1, 500.f, 16000.f, true, 0.8f }, { "Mix", 2, 0.f, 1.f, false, 0.5f } } },
        { "Chorus", le::FxType::Chorus, 3, { { "Rate", 0, 0.1f, 5.f, true, 0.45f }, { "Depth", 1, 0.f, 1.f, false, 0.5f }, { "Mix", 2, 0.f, 1.f, false, 0.4f } } },
        { "Phaser", le::FxType::Phaser, 3, { { "Rate", 0, 0.05f, 4.f, true, 0.45f }, { "Depth", 1, 0.f, 1.f, false, 0.7f }, { "Mix", 2, 0.f, 1.f, false, 0.5f } } },
        { "Delay", le::FxType::Delay, 4, { { "Time", 0, 20.f, 1000.f, false, 0.35f }, { "Feedback", 1, 0.f, 0.95f, false, 0.35f }, { "Mix", 2, 0.f, 1.f, false, 0.3f }, { "Tone", 3, 500.f, 16000.f, true, 0.8f } } },
        { "Reverb", le::FxType::Reverb, 4, { { "Size", 0, 0.3f, 5.f, false, 0.3f }, { "Pre-delay", 1, 0.f, 100.f, false, 0.15f }, { "Tone", 2, 1000.f, 16000.f, true, 0.7f }, { "Mix", 3, 0.f, 1.f, false, 0.25f } } },
        { "Filter", le::FxType::Filter, 3, { { "Mode", 0, 0.f, 2.f, false, 0.f }, { "Cutoff", 1, 40.f, 16000.f, true, 0.7f }, { "Resonance", 2, 0.5f, 10.f, true, 0.2f } } },
        { "Tremolo", le::FxType::Trem, 2, { { "Rate", 0, 0.5f, 20.f, true, 0.5f }, { "Depth", 1, 0.f, 1.f, false, 0.6f } } },
    };
    return defs[std::clamp (type, 0, kRackTypes - 1)];
}

inline float rackMap (const RackKnob& k, float n)
{
    n = std::clamp (n, 0.0f, 1.0f);
    return k.log ? k.lo * std::pow (k.hi / k.lo, n) : k.lo + (k.hi - k.lo) * n;
}

struct RackSlot { int type = 0; float p[4] = { 0.5f, 0.5f, 0.5f, 0.5f }; };

class Rack
{
public:
    void prepare (double sampleRate) { sr = sampleRate; for (int i = 0; i < kRackSlots; ++i) { fx[i].reset(); cur[i] = 0; } }

    void process (float* L, float* R, int n, const RackSlot* slots)
    {
        for (int i = 0; i < kRackSlots; ++i)
        {
            const int t = std::clamp (slots[i].type, 0, kRackTypes - 1);
            if (t != cur[i]) { cur[i] = t; fx[i] = t ? le::makeFx (rackDef (t).t, sr) : nullptr; }   // a new effect is built when the type changes (not every block)
            if (! fx[i]) continue;
            const RackDef& d = rackDef (t);
            le::FxSpec sp; sp.init (d.t);
            for (int k = 0; k < d.n; ++k) sp.v[(size_t) d.k[k].idx] = rackMap (d.k[k], slots[i].p[k]);
            if (d.t == le::FxType::Filter) sp.v[0] = std::floor (sp.v[0] + 0.5f);
            fx[i]->process (L, R, n, sp);
        }
    }

private:
    double sr = 48000;
    std::shared_ptr<le::Fx> fx[kRackSlots];
    int cur[kRackSlots] = {};
};
}
