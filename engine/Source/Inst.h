// Built-in instruments of Loop Engine (besides Cosmix): Kick Designer, Drum Kit and Hard Synth.
// They are ports of the instruments in the page (Web Audio) with the same parameter names, so a project sounds the same in both engines.
// Plain C++ (no JUCE). Audio thread: no allocation, no locks.
#pragma once
#include "Fx.h"
#include <cstdint>

namespace le
{
enum class InstType { None, Kick, Drums, Hard, Synth, Bass, Pad, Keys, Sfx, Wt, KickPk, Kb, E808, Plugin };

inline const std::vector<PDef>& instDefs (InstType t)
{
    static const std::vector<PDef> none,
        kick { { "punch", 300 }, { "sweep", 45 }, { "len", 260 }, { "click", 0.35f }, { "tail", 0.6f }, { "tlen", 450 }, { "tune", 0 }, { "drive", 0.45f }, { "clip", 0.3f }, { "mode", 0 } },
        drums { { "kit", 0 } },
        hard { { "wave", 0 }, { "uni", 3 }, { "det", 14 }, { "wid", 0.6f }, { "sub", 0 }, { "fm", 0 }, { "fmr", 2 }, { "ftype", 0 }, { "cut", 0.7f }, { "res", 1.5f }, { "fenv", 1 }, { "fdec", 200 },
               { "dive", 0 }, { "divet", 80 }, { "vib", 0 }, { "vrate", 5.5f }, { "drive", 0.3f }, { "clip", 0.2f }, { "mode", 0 }, { "atk", 4 }, { "dec", 250 }, { "sus", 0.8f }, { "rel", 0.2f } };
    // the four basic instruments of the page share three parameters: waveform, cutoff (0-1) and release (seconds)
    static const std::vector<PDef> sfx { { "kind", 0 }, { "tone", 0.35f }, { "res", 2.5f }, { "lvl", 0.8f } };
    static const std::vector<PDef> e808 { { "mode", 0 }, { "wave", 0.1f }, { "tune", 0 }, { "dive", 4 }, { "divet", 25 }, { "click", 0.12f }, { "dec", 1400 }, { "sus", 0 }, { "rel", 90 }, { "gl", 0 }, { "lp", 0.9f }, { "drive", 0.15f }, { "clip", 0.1f }, { "dm", 0 }, { "vol", 0.9f },
        { "sh", 0 }, { "noise", 0 }, { "atk", 1.5f }, { "fine", 0 }, { "kt", 1 }, { "oct", 0 }, { "dat", 0 }, { "gc", 0 }, { "vm", 1 }, { "res", 0 }, { "slope", 0 }, { "sub", 0.5f }, { "punch", 0.5f }, { "body", 0.5f }, { "crush", 0 }, { "warm", 0 }, { "mix", 1 }, { "soft", 0 }, { "hard", 0 }, { "ceil", 1 }, { "out", 1 } };   // 808: mode 0 bass / 1 kick, times in ms, dm = overload curve (see Shaper)
    static const std::vector<PDef> kpk { { "pk", 1 }, { "key", 5 }, { "tune", 0 }, { "plen", 400 }, { "drive", 0 }, { "clip", 0 }, { "mode", 0 } };   // sample-pack kick: sample number, its key (0-11), tune in semitones, length in ms, shaper
    static const std::vector<PDef> kbd { { "base", 1000 }, { "root", -1 }, { "vol", 1 } };   // Kick Builder: the page renders one kick per pitch class (samples base+0..11); root -1 = pitch by the note, else fixed
    static const std::vector<PDef> wtd { { "drive", 0 }, { "clip", 0 }, { "mode", 0 } };   // the shaper after the synth; everything else is in InstSpec::wt
    static const std::vector<PDef> basic { { "wave", 0 }, { "cutoff", 0.5f }, { "rel", 0.25f } };
    switch (t) { case InstType::Kick: return kick; case InstType::Drums: return drums; case InstType::Hard: return hard;
                 case InstType::Synth: case InstType::Bass: case InstType::Pad: case InstType::Keys: return basic; case InstType::Sfx: return sfx; case InstType::Wt: return wtd; case InstType::KickPk: return kpk; case InstType::Kb: return kbd; case InstType::E808: return e808; default: return none; }
}
inline InstType instTypeFromName (const std::string& n)
{
    return n == "kick" ? InstType::Kick : n == "drums" ? InstType::Drums : n == "hard" ? InstType::Hard
         : n == "synth" ? InstType::Synth : n == "bass" ? InstType::Bass : n == "pad" ? InstType::Pad : n == "keys" ? InstType::Keys : n == "sfx" ? InstType::Sfx : n == "wt" ? InstType::Wt : n == "kickpk" ? InstType::KickPk : n == "kbs" ? InstType::Kb : n == "e808" ? InstType::E808 : n == "vsti" ? InstType::Plugin : InstType::None;
}

inline const std::vector<std::string>& instSupported() { static const std::vector<std::string> n { "kick", "drums", "hard", "synth", "bass", "pad", "keys", "sfx", "wt", "kickpk", "kbs", "e808" }; return n; }


// ---- Wavetable synth data: the patch and the mip-mapped tables (same layout as the page's ls-wt worklet) ----
struct WtOsc { int on = 0; double pos = 0, tr = 0, lvl = 0.8, pan = 0; int uni = 1; double det = 0.25, bl = 0.75, wid = 0.7, ph = 0, rnd = 1; int wm = 0; double wa = 0; };
// ---- the Wavetable synth's own effect rack: eight serial slots, each an effect with its own LFO (the page's wfx*) ----
// Types: 1 dist, 2 chorus, 3 flanger, 4 phaser, 5 delay, 6 reverb, 7 eq, 8 filter, 9 compressor (the compressor stays in the page: its Web Audio node has no exact twin here).
// A slot's parameters sit in p[] in the order of its definition; options (dist type, filter type and slope, delay mode and division) are stored as numbers.
struct WfxDef { const char* name; int n; const char* keys[8]; double def[8]; int opt; };       // opt: bit mask of the parameters that are options
inline const WfxDef& wfxDef (int ty)
{
    static const WfxDef D[10] {
        { "", 0, {}, {}, 0 },
        { "dist", 5, { "ty", "drive", "tone", "out", "mix" }, { 0, .5, 12000, 0, 1 }, 1 },
        { "chorus", 4, { "rate", "depth", "delay", "mix" }, { .6, .5, 14, .5 }, 0 },
        { "flanger", 5, { "rate", "depth", "delay", "fb", "mix" }, { .25, .6, 5, .55, .5 }, 0 },
        { "phaser", 5, { "rate", "depth", "center", "q", "mix" }, { .4, .6, 900, 1.5, .5 }, 0 },
        { "delay", 7, { "sync", "time", "div", "fb", "tone", "pp", "mix" }, { 1, 330, 5, .4, 6000, 1, .3 }, 1 | 4 },
        { "reverb", 5, { "size", "pre", "lc", "hc", "mix" }, { 2.2, 15, 120, 9000, .3 }, 0 },
        { "eq", 7, { "lg", "lf", "mg", "mf", "mq", "hg", "hf" }, { 0, 90, 0, 1000, 1, 0, 8000 }, 0 },
        { "filter", 5, { "ty", "sl", "cut", "q", "mix" }, { 0, 24, 2000, .9, 1 }, 1 | 2 },
        { "comp", 6, { "thr", "ratio", "atk", "rel", "mk", "mix" }, { -20, 4, 8, 140, 4, 1 }, 0 } };
    return D[ty < 0 || ty > 9 ? 0 : ty];
}
inline int wfxTypeByName (const std::string& n) { for (int t = 1; t <= 9; ++t) if (n == wfxDef (t).name) return t; return 0; }
// the index of an option given by name ("soft", "lowpass"...), -1 when it is not one
inline int wfxOptByName (int ty, int param, const std::string& n)
{
    static const char* dist[] { "soft", "hard", "tube", "fold" }; static const char* flt[] { "lowpass", "highpass", "bandpass", "notch" };
    const char** l = ty == 1 && param == 0 ? dist : ty == 8 && param == 0 ? flt : nullptr; if (l == nullptr) return -1;
    for (int i = 0; i < 4; ++i) if (n == l[i]) return i;
    return -1;
}
struct WfxSlot
{
    int ty = 0; bool on = true; double p[8] {}; int d = 0, sh = 0, sync = 0, div = 4; double rate = 1, a = 0.5;      // d: which parameter the LFO moves (0 none, else the index in the effect's list of destinations)
    void init (int t) { ty = t; const WfxDef& f = wfxDef (t); for (int i = 0; i < 8; ++i) p[i] = i < f.n ? f.def[i] : 0; }
};

struct WtCfg
{
    WtOsc a, b; double subLvl = 0; int subSh = 0; double subOct = -1, nz = 0;
    int fty = 2; double fcut = 1000, fres = 0.12, fdrv = 0, fkt = 0;
    double e[3][5] { { 0.003, 0, 0.4, 0.7, 0.2 }, { 0.001, 0, 0.25, 0, 0.2 }, { 0.001, 0, 0.25, 0, 0.2 } };
    double l[3][4] { { 0, 2, 0, 4 }, { 1, 0.5, 0, 4 }, { 4, 4, 1, 0.5 } };          // shape, rate, sync, beats
    int ms[8] {}, md[8] {}; double ma[8] {};                                         // modulation matrix: source, destination, amount
    double bpm = 120, root = 48, gain = 1.9, gl = 0, acc = 0; int vox = 8, fix = 0;
    WfxSlot fx[8];                                                                   // the effect rack after the voices
};
struct WtTable
{
    static constexpr int NLV = 10, TS = 2049;
    int fr = 0; std::vector<float> mips[NLV];
    static void fft (double* re, double* im, int n, bool inv)
    {
        for (int i = 1, j = 0; i < n; ++i) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); } }
        thread_local static std::vector<double> twc, tws; if ((int) twc.size() != n / 2) { twc.assign ((size_t) n / 2, 0); tws.assign ((size_t) n / 2, 0); for (int k = 0; k < n / 2; ++k) { twc[(size_t) k] = std::cos (2 * 3.14159265358979323846 * k / n); tws[(size_t) k] = std::sin (2 * 3.14159265358979323846 * k / n); } }
        const double sg = inv ? 1 : -1;
        for (int len = 2; len <= n; len <<= 1)
        {
            const int h = len >> 1, st = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0, j = i; k < h; ++k, ++j)
                {
                    const double wr = twc[(size_t) (k * st)], wi = sg * tws[(size_t) (k * st)], xr = re[j + h] * wr - im[j + h] * wi, xi = re[j + h] * wi + im[j + h] * wr;
                    re[j + h] = re[j] - xr; im[j + h] = im[j] - xi; re[j] += xr; im[j] += xi;
                }
        }
        if (inv) for (int i = 0; i < n; ++i) { re[i] /= n; im[i] /= n; }
    }
    // data: fr frames of 2048 samples. One band-limited copy of every frame per octave (mip), built here (not on the audio thread).
    static std::shared_ptr<WtTable> build (int frames, const float* data)
    {
        auto t = std::make_shared<WtTable>(); t->fr = frames;
        for (int m = 0; m < NLV; ++m) t->mips[m].assign ((size_t) frames * TS + 2, 0.0f);
        std::vector<double> re (2048), im (2048), r2 (2048), i2 (2048);
        for (int f = 0; f < frames; ++f)
        {
            for (int i = 0; i < 2048; ++i) { re[(size_t) i] = data[(size_t) f * 2048 + (size_t) i]; im[(size_t) i] = 0; }
            fft (re.data(), im.data(), 2048, false); re[0] = 0; im[0] = 0;
            for (int m = 0; m < NLV; ++m)
            {
                const int H = 1024 >> m;
                for (int k = 0; k < 2048; ++k) { const int kk = k <= 1024 ? k : 2048 - k; if (kk <= H) { r2[(size_t) k] = re[(size_t) k]; i2[(size_t) k] = im[(size_t) k]; } else { r2[(size_t) k] = 0; i2[(size_t) k] = 0; } }
                fft (r2.data(), i2.data(), 2048, true);
                float* mm = t->mips[m].data() + (size_t) f * TS;
                for (int i = 0; i < 2048; ++i) mm[i] = (float) r2[(size_t) i];
                mm[2048] = (float) r2[0];
            }
        }
        return t;
    }
};

// a sample the page decoded and sent (the kick pack): float32 per channel at its own rate
struct Sample { double rate = 48000; std::vector<float> l, r; };
struct InstSpec
{
    InstType type = InstType::None;
    std::array<float, 40> v {};
    std::string plug, plugState;                     // a plug-in instrument (type "vsti"): its identifier from the scan and the state the page keeps (base64)
    std::shared_ptr<const WtCfg> wt;                 // Wavetable synth: the whole patch (parsed once when the project arrives)
    std::shared_ptr<const WtTable> tab[2];           // Wavetable synth: the two oscillator tables
    std::shared_ptr<const Sample> smp;               // sample-pack kick: the sample v[0] names (attached by the renderer)
    std::array<std::shared_ptr<const Sample>, 12> kbs; // Kick Builder: the rendered kick of each pitch class (attached by the renderer)
    void init (InstType t) { type = t; v.fill (0.0f); const auto& d = instDefs (t); for (size_t i = 0; i < d.size() && i < v.size(); ++i) v[i] = d[i].def; }
    bool setNum (const std::string& key, double x) { const auto& d = instDefs (type); for (size_t i = 0; i < d.size(); ++i) if (key == d[i].k) { v[i] = (float) x; return true; } return false; }
    bool setStr (const std::string& key, const std::string& s)
    {
        if (type == InstType::Plugin) { if (key == "plug") { plug = s; return true; } if (key == "state") { plugState = s; return true; } return false; }
        float x = 0;
        if (type == InstType::E808)
        {
            if (key == "mode") x = s == "kick" ? 1.0f : 0.0f;
            else if (key == "dm") { static const char* m[] { "tanh", "hard", "fold", "tube", "fuzz", "bit", "rect", "tape" }; for (int i = 0; i < 8; ++i) if (s == m[i]) x = (float) i; }
            else if (key == "sh") { static const char* m[] { "sine", "tri", "hybrid", "sat" }; for (int i = 0; i < 4; ++i) if (s == m[i]) x = (float) i; }
            else return false;
            return setNum (key, x);
        }
        if (key == "mode") x = s == "hard" ? 1.0f : s == "fold" ? 2.0f : 0.0f;
        else if (key == "wave") x = s == "square" ? 1.0f : s == "triangle" ? 2.0f : s == "sine" ? 3.0f : 0.0f;
        else if (key == "ftype") x = s == "highpass" ? 1.0f : s == "bandpass" ? 2.0f : 0.0f;
        else if (key == "kit") x = s == "hard" ? 1.0f : 0.0f;
        else if (key == "kind") x = s == "down" ? 1.0f : s == "sweep" ? 2.0f : s == "impact" ? 3.0f : 0.0f;
        else return false;
        return setNum (key, x);
    }
};

inline double mtofD (int p) { return 440.0 * std::pow (2.0, (p - 69) / 12.0); }
// Web Audio low-pass / high-pass take Q in dB; band-pass takes a plain Q
inline double qDb (double db) { return std::pow (10.0, db / 20.0); }

#include "WtRack.h"

class Inst
{
public:
    virtual ~Inst() = default;
    virtual void prepare (double sampleRate) { sr = sampleRate; }
    virtual void noteOn (int pitch, float vel, const InstSpec& p) = 0;
    virtual void noteOnLen (int pitch, float vel, const InstSpec& p, int64_t lenSamples) { (void) lenSamples; noteOn (pitch, vel, p); }   // lenSamples: length of the note when known (0 for live notes)
    virtual void noteOff (int pitch) = 0;
    virtual void allOff() = 0;
    virtual void render (float* L, float* R, int n, const InstSpec& p) = 0;     // overwrites L and R
    virtual void warm (const InstSpec& p) { (void) p; }                           // control thread, on a new instrument: get anything heavy ready before the first block
protected:
    double sr = 48000;
};

// ---- Kick Designer: pitched body with a fast sweep, a tail oscillator, a click, then the shared shaper ----------------------------------
class KickInst : public Inst
{
public:
    void noteOn (int pitch, float vel, const InstSpec& p) override
    {
        if (cur.on) { fade = cur; fade.killing = true; }
        Voice v; v.on = true; v.g = std::pow (std::max (0.0f, vel), 1.2f);
        double tf = mtofD (pitch); while (tf > 78) tf /= 2; while (tf < 38) tf *= 2; tf *= std::pow (2.0, p.v[6] / 12.0);
        v.tf = tf; v.punch = p.v[0]; v.tauS = std::max (0.002, p.v[1] / 1000.0 / 3.0); v.tauB = p.v[2] / 1000.0 / 4.0; v.tail = p.v[4]; v.tauT = p.v[5] / 1000.0 / 4.0; v.click = p.v[3];
        v.endT = std::max (p.v[2], p.v[4] > 0.01f ? p.v[5] : 0.0f) / 1000.0 * 1.4 + 0.2;
        cur = v; (void) v;
    }
    void noteOff (int) override {}
    void allOff() override { cur.on = false; fade.on = false; }
    void render (float* L, float* R, int n, const InstSpec& p) override
    {
        std::memset (L, 0, sizeof (float) * (size_t) n);
        voiceRender (cur, L, n); voiceRender (fade, L, n);
        shaper.setCurve (p.v[7], p.v[8], (int) p.v[9]);
        shaper.process (L, n, 0);
        for (int i = 0; i < n; ++i) { L[i] *= 0.5f; R[i] = L[i]; }
    }
private:
    struct Voice { bool on = false, killing = false; double g = 1, tf = 50, punch = 300, tauS = .015, tauB = .06, tail = .6, tauT = .1, click = .35, endT = 1, t = 0, ph = 0, ph2 = 0; unsigned rng = 12345; double hpz = 0, hpx = 0, kill = 1; };
    void voiceRender (Voice& v, float* out, int n)
    {
        if (! v.on) return;
        const double dt = 1.0 / sr, killK = std::exp (-1.0 / (0.004 * sr)), hpA = std::exp (-2.0 * kPiD * 2200.0 / sr);
        for (int i = 0; i < n; ++i)
        {
            const double t = v.t;
            const double f = v.tf + (v.punch - v.tf) * std::exp (-t / v.tauS);
            v.ph += f * dt; v.ph -= std::floor (v.ph);
            double be = t < 0.002 ? t / 0.002 : t < 0.004 ? 1.0 : std::exp (-(t - 0.004) / v.tauB);
            double s = std::sin (2 * kPiD * v.ph) * be;
            if (v.tail > 0.01)
            {
                v.ph2 += v.tf * dt; v.ph2 -= std::floor (v.ph2);
                const double te = t < 0.012 ? v.tail * t / 0.012 : t < 0.02 ? v.tail : v.tail * std::exp (-(t - 0.02) / v.tauT);
                s += std::sin (2 * kPiD * v.ph2) * te;
            }
            if (v.click > 0.01 && t < 0.03)
            {
                v.rng = v.rng * 1664525u + 1013904223u; const double nz = (double) (int) v.rng / 2147483648.0;
                const double hp = hpA * (v.hpz + nz - v.hpx); v.hpz = hp; v.hpx = nz;       // one-pole high-pass at 2.2 kHz
                const double ce = t < 0.012 ? v.click * 0.8 * std::pow (0.001 / (v.click * 0.8), t / 0.012) : 0.0;
                s += hp * ce;
            }
            if (v.killing) { v.kill *= killK; s *= v.kill; if (v.kill < 1e-4) { v.on = false; break; } }
            out[i] += (float) (s * v.g);
            v.t += dt;
            if (v.t > v.endT) { v.on = false; break; }
        }
    }
    Voice cur, fade; Shaper shaper;
};

// ---- 808 Bass / Kick: a sine / triangle / hybrid / saturated sub (plus noise and a click) with a pitch attack and drop, three glide curves, keytrack, octave and fine tune;
//      then the overload shaper (mode, warmth, crush, mix), three low-end boosts (40 / 80 / 150 Hz), a 12 Hz high-pass, a 12 or 24 dB tone filter with resonance and a clipper.
//      Mode 0 Bass holds the note, mode 1 Kick is a one-shot. The formulas are the page's e8Voice / e8Curve / e8Clipper. ----
namespace e8
{
    constexpr int N = 4096;
    inline bool curve (const InstSpec& p, float* c)                          // false: no shaping (identity)
    {
        const float dr = p.v[11], cl = p.v[12], cr = p.v[29], wm = p.v[30], mx = p.v[31]; const int mode = (int) p.v[13];
        if (dr < 0.01f && cl < 0.01f && cr < 0.01f && wm < 0.01f) return false;
        const float k = mode == 2 ? 1 + dr * 7 : 1 + dr * dr * 60, lim = 1 - cl * 0.5f, pre = 1 + cl * 1.5f; const bool lin = dr < 0.01f && cl < 0.01f;
        for (int i = 0; i < N; ++i)
        {
            const float x = (float) i / (N - 1) * 2 - 1, xi = x + wm * 0.3f * x * x; float y;
            if (lin) y = xi;
            else
            {
                if (mode == 1) y = std::max (-1.0f, std::min (1.0f, xi * k));
                else if (mode == 2) y = std::sin (xi * k * 1.5708f);
                else if (mode == 3) y = xi >= 0 ? std::tanh (xi * k) : std::tanh (xi * k * 0.5f) * 0.85f;
                else if (mode == 4) y = (xi < 0 ? -1.0f : 1.0f) * (1 - std::exp (-std::fabs (xi) * k * 0.7f));
                else if (mode == 5) { const float L = std::max (2.0f, std::round (std::pow (2.0f, 6 - dr * 5))); y = std::round (std::tanh (xi * (1 + dr * 3)) * L) / L; }
                else if (mode == 6) y = std::tanh (k * 0.6f * (std::fabs (xi) * 0.65f + xi * 0.35f));
                else if (mode == 7) y = std::atan (xi * k * 1.3f) / 1.5708f;
                else y = std::tanh (xi * k);
                y = std::max (-lim, std::min (lim, y * pre)) / lim;
            }
            if (cr > 0.01f) { const float Lq = std::pow (2.0f, 10 - cr * 8); y = std::round (y * Lq) / Lq; }
            c[i] = x * (1 - mx) + y * mx;
        }
        return true;
    }
    inline bool clipper (const InstSpec& p, float* c)
    {
        const float so = p.v[32], ha = p.v[33]; if (so < 0.01f && ha < 0.01f) return false;
        const float ks = 1 + so * 1.5f, kh = 1 + ha * 3;
        for (int i = 0; i < N; ++i) { float y = (float) i / (N - 1) * 2 - 1; if (so >= 0.01f) y = std::tanh (y * ks) / std::tanh (ks); if (ha >= 0.01f) y = std::max (-1.0f, std::min (1.0f, y * kh)); c[i] = y; }
        return true;
    }
}
class E808Inst : public Inst
{
public:
    void prepare (double s) override { Inst::prepare (s); hp.reset(); lp.reset(); lp2.reset(); for (auto& b : pk) b.reset(); hp.set (Biquad::HP, sr, 12.0, qDb (1.0)); sig[0] = -1; }
    void noteOn (int pitch, float vel, const InstSpec& p) override
    {
        const bool kick = p.v[0] > 0.5f; const int sh = (int) p.v[15], vm = (int) p.v[23], gc = (int) p.v[22];
        const int note = (p.v[19] < 0.5f ? 36 : pitch) + 12 * (int) std::lround (p.v[20]);
        const double f = mtofD (note) * std::pow (2.0, p.v[2] / 12.0 + p.v[18] / 1200.0);
        const bool leg = ! kick && vm > 0 && p.v[9] > 1.0f && prevValid && (vm == 2 || prevOpen || clock < prevEnd + 0.03) && clock - prevT < 8.0;
        if (cur.on) { fade = cur; fade.killing = true; fade.killK = std::exp (-1.0 / ((fade.kick ? 0.004 : 0.006) * sr)); fade.kill = 1; }
        Voice v; v.on = true; v.kick = kick; v.pitch = pitch; v.g = std::pow (std::max (0.0f, vel), 1.2f); v.sh = sh;
        v.f = f; v.f0 = leg ? prevF : f * std::pow (2.0, p.v[3] / 12.0); v.tcF = std::max (0.003, (leg ? p.v[9] : p.v[4]) / 3000.0);
        v.leg = leg; v.gc = gc; v.gl = std::max (0.001, p.v[9] / 1000.0); v.da = (leg ? 0.0 : p.v[21] / 1000.0); if (v.da <= 0.0005) v.da = 0;
        v.g1 = sh == 1 ? 0.0 : sh == 2 ? 0.7 : 1.0; v.g2 = sh == 1 ? 1.0 : sh == 2 ? 0.7 : p.v[1] * 0.8; v.noise = p.v[16] * 0.35;
        v.click = p.v[5]; v.cg = p.v[5] * 0.9 * v.g; v.atk = std::max (0.0005, (double) p.v[17] / 1000.0);
        v.amp = 0.7 * v.g * p.v[14]; v.tauE = std::max (0.01, (double) p.v[6] / 5000.0); v.T = kick ? 0.0 : v.amp * p.v[7]; v.rt = std::max (0.01, (double) p.v[8] / 1000.0);
        v.end = kick ? p.v[6] / 1000.0 * 1.5 + 0.12 : 1e9;
        cur = v;
        if (! kick) { prevValid = true; prevF = f; prevT = clock; prevOpen = true; prevEnd = clock; }
    }
    void noteOff (int pitch) override
    {
        if (cur.on && ! cur.kick && cur.tOff < 0 && cur.pitch == pitch) { cur.tOff = cur.t; prevOpen = false; prevEnd = clock; }
    }
    void allOff() override { cur.on = false; fade.on = false; prevOpen = false; }
    void render (float* L, float* R, int n, const InstSpec& p) override
    {
        std::memset (L, 0, sizeof (float) * (size_t) n);
        voiceRender (cur, L, n); voiceRender (fade, L, n);
        const float sg[8] { p.v[11], p.v[12], p.v[13], p.v[29], p.v[30], p.v[31], p.v[32], p.v[33] };
        if (sig[0] < 0 || std::memcmp (sg, sig, sizeof sg) != 0)
        {
            std::memcpy (sig, sg, sizeof sg); ++cid;
            if (e8::curve (p, c1)) shaper.setRaw (c1, e8::N, cid * 2); else shaper.setCurve (0, 0, 0);
            if (e8::clipper (p, c2)) clip.setRaw (c2, e8::N, cid * 2 + 1); else clip.setCurve (0, 0, 0);
        }
        shaper.process (L, n, 0);
        const float eq[5] { p.v[26], p.v[27], p.v[28], p.v[10], p.v[24] * 100 + p.v[25] };
        if (std::memcmp (eq, eqSig, sizeof eq) != 0)
        {
            std::memcpy (eqSig, eq, sizeof eq); const double fq[3] { 40, 80, 150 };
            for (int i = 0; i < 3; ++i) pk[i].set (Biquad::Peak, sr, fq[i], 1.0, (eq[i] - 0.5) * 18.0);
            const double fl = std::min (20000.0, 120.0 * std::pow (166.0, (double) p.v[10]));
            lp.set (Biquad::LP, sr, fl, qDb (0.7 + p.v[24] * 18.0)); lp2.set (Biquad::LP, sr, p.v[25] > 0.5f ? fl : 20000.0, qDb (0.7));
        }
        const double outG = 0.75 * p.v[35] * std::pow (10.0, (double) p.v[34] - 1.0);
        for (int i = 0; i < n; ++i)
        {
            double x = L[i]; for (auto& b : pk) x = b.run (0, x);
            L[i] = (float) lp2.run (0, lp.run (0, hp.run (0, x)));
        }
        clip.process (L, n, 0);
        for (int i = 0; i < n; ++i) { L[i] = (float) (L[i] * outG); R[i] = L[i]; }
        clock += (double) n / sr;
    }
private:
    struct Voice
    {
        bool on = false, killing = false, kick = false, leg = false; int pitch = 0, sh = 0, gc = 0; double g = 1, f = 50, f0 = 50, tcF = .01, gl = .1, da = 0, g1 = 1, g2 = .1, noise = 0, click = .1, cg = 0, atk = .0015, amp = .6, tauE = .28, T = 0, rt = .09, end = 1e9, tOff = -1;
        double t = 0, ph = 0, kill = 1, killK = .99; unsigned rng = 12345; double hpz = 0, hpx = 0, nz = 0, nx = 0;
    };
    void voiceRender (Voice& v, float* out, int n)
    {
        if (! v.on) return;
        const double dt = 1.0 / sr, hpA = std::exp (-2.0 * kPiD * 1800.0 / sr), nA = std::exp (-2.0 * kPiD * 300.0 / sr);
        for (int i = 0; i < n; ++i)
        {
            const double t = v.t; double f;
            if (v.leg) { if (v.gc == 1) f = t < v.gl ? v.f0 + (v.f - v.f0) * t / v.gl : v.f; else if (v.gc == 2) { const double u = std::min (1.0, t / v.gl); f = v.f0 + (v.f - v.f0) * u * u * (3 - 2 * u); } else f = v.f + (v.f0 - v.f) * std::exp (-t / v.tcF); }
            else if (v.da > 0) f = t < v.da ? v.f + (v.f0 - v.f) * t / v.da : v.f + (v.f0 - v.f) * std::exp (-(t - v.da) / v.tcF);
            else f = v.f + (v.f0 - v.f) * std::exp (-t / v.tcF);
            v.ph += f * dt; v.ph -= std::floor (v.ph);
            const double tri = v.ph < 0.25 ? 4 * v.ph : v.ph < 0.75 ? 2 - 4 * v.ph : 4 * v.ph - 4, sn = std::sin (2 * kPiD * v.ph);
            double s = v.g1 * (v.sh == 3 ? std::tanh (sn * 2.2) / 0.97574 : sn) + v.g2 * tri;
            if (v.noise > 0.0003) { v.rng = v.rng * 1664525u + 1013904223u; const double w = (double) (int) v.rng / 2147483648.0; const double h = nA * (v.nz + w - v.nx); v.nz = h; v.nx = w; s += h * v.noise; }
            s *= t < v.atk ? v.amp * t / v.atk : v.T + (v.amp - v.T) * std::exp (-(t - v.atk) / v.tauE);
            if (v.click > 0.01 && t < 0.03)
            {
                v.rng = v.rng * 1664525u + 1013904223u; const double w = (double) (int) v.rng / 2147483648.0;
                const double hpv = hpA * (v.hpz + w - v.hpx); v.hpz = hpv; v.hpx = w;
                const double ce = t < 0.012 && v.cg > 0.001 ? v.cg * std::pow (0.001 / v.cg, t / 0.012) : 0.0;
                s += hpv * ce;
            }
            double rel = 1;
            if (v.kick) { if (t > v.end) { v.on = false; break; } if (t > v.end - 0.05) rel = (v.end - t) / 0.05; }
            else if (v.tOff >= 0) { rel = std::exp (-(t - v.tOff) / (v.rt / 4)); if (t > v.tOff + v.rt * 2 + 0.2 || rel < 1e-5) { v.on = false; break; } }
            s *= rel;
            if (v.killing) { v.kill *= v.killK; s *= v.kill; if (v.kill < 1e-4) { v.on = false; break; } }
            out[i] += (float) s;
            v.t += dt;
        }
    }
    Voice cur, fade; Shaper shaper, clip; Biquad hp, lp, lp2, pk[3]; float c1[e8::N] {}, c2[e8::N] {}, sig[8] { -1 }, eqSig[5] { -1, -1, -1, -1, -1 }; int cid = 0;
    double clock = 0, prevF = 50, prevT = 0, prevEnd = 0; bool prevValid = false, prevOpen = false;
};

// ---- Sample-pack kick: a tuned kick sample, pitched by the note's distance from the sample's key, choked by the next hit, then the shared shaper -----------
class KickPkInst : public Inst
{
public:
    explicit KickPkInst (bool kickBuilder = false) : kb (kickBuilder) {}
    void noteOn (int pitch, float vel, const InstSpec& p) override
    {
        if (kb)   // Kick Builder: the page rendered the kick for each pitch class; play it as it is (no pitching, no shaper, no fade)
        {
            const int pc = p.v[1] >= 0 ? (int) p.v[1] % 12 : ((pitch % 12) + 12) % 12; const auto& sm = p.kbs[(size_t) pc];
            if (! sm || sm->l.empty()) return;
            if (cur.on) { fade = cur; fade.killing = true; }
            Voice v; v.on = true; v.s = sm; v.g = std::pow (std::max (0.0f, vel), 1.2) * p.v[2]; v.step = sm->rate / sr; v.len = (double) sm->l.size() / v.step; v.noFade = true; cur = v; return;
        }
        if (! p.smp || p.smp->l.empty()) return;
        if (cur.on) { fade = cur; fade.killing = true; }
        const Sample& S = *p.smp; const int key = (int) p.v[1], pc = ((pitch % 12) + 12) % 12, delta = ((pc - key + 18) % 12) - 6;
        Voice v; v.on = true; v.s = p.smp; v.g = std::pow (std::max (0.0f, vel), 1.2) * 0.7; v.step = std::pow (2.0, (delta + p.v[2]) / 12.0) * S.rate / sr;
        const double dur = (double) S.l.size() / S.rate, rate = std::pow (2.0, (delta + p.v[2]) / 12.0);
        v.len = std::min (dur / rate, (double) p.v[3] / 1000.0) * sr; v.pos = 0; v.t = 0;
        cur = v;
    }
    void noteOff (int) override {}
    void allOff() override { cur.on = false; fade.on = false; }
    void render (float* L, float* R, int n, const InstSpec& p) override
    {
        std::memset (L, 0, sizeof (float) * (size_t) n); std::memset (R, 0, sizeof (float) * (size_t) n);
        voiceRender (cur, L, R, n); voiceRender (fade, L, R, n);
        if (kb) { const bool st = cur.s && ! cur.s->r.empty(); for (int i = 0; i < n; ++i) if (! st) R[i] = L[i]; return; }
        const bool stereo = p.smp && ! p.smp->r.empty();
        shaper.setCurve (p.v[4], p.v[5], (int) p.v[6]);
        shaper.process (L, n, 0); if (stereo) shaper.process (R, n, 1);
        for (int i = 0; i < n; ++i) { L[i] *= 0.5f; R[i] = stereo ? R[i] * 0.5f : L[i]; }
    }
private:
    struct Voice { bool on = false, killing = false, noFade = false; std::shared_ptr<const Sample> s; double g = 1, step = 1, len = 0, pos = 0, t = 0, kill = 1; };
    void voiceRender (Voice& v, float* oL, float* oR, int n)
    {
        if (! v.on) return;
        const Sample& S = *v.s; const bool st = ! S.r.empty(); const int N = (int) S.l.size();
        const double killK = std::exp (-1.0 / (0.004 * sr)), fadeStart = std::max (0.0, v.len - 0.008 * sr);
        for (int i = 0; i < n; ++i)
        {
            if (v.t >= v.len) { v.on = false; break; }
            const int k = (int) v.pos; if (k >= N - 1) { v.on = false; break; }
            const double f = v.pos - k;
            double a = 1.0; if (! v.noFade && v.t > fadeStart) a = std::max (0.0, 1.0 - (v.t - fadeStart) / std::max (1.0, v.len - fadeStart));
            double g = v.g * a; if (v.killing) { v.kill *= killK; g *= v.kill; if (v.kill < 1e-4) { v.on = false; break; } }
            oL[i] += (float) ((S.l[(size_t) k] * (1 - f) + S.l[(size_t) k + 1] * f) * g);
            if (st) oR[i] += (float) ((S.r[(size_t) k] * (1 - f) + S.r[(size_t) k + 1] * f) * g);
            v.pos += v.step; v.t += 1.0;
        }
    }
    bool kb = false; Voice cur, fade; Shaper shaper;
};

// ---- Drum kit: the synthesised General MIDI drums of the page ----------------------------------------------------------------------------
class DrumInst : public Inst
{
public:
    void noteOn (int pitch, float vel, const InstSpec& p) override
    {
        const double v = std::pow (std::max (0.0f, vel), 1.3f);
        const bool hardKit = p.v[0] > 0.5f;
        Hit* h = nullptr; for (auto& x : hits) if (! x.on) { h = &x; break; }
        if (! h) { h = &hits[0]; for (auto& x : hits) if (x.age > h->age) h = &x; }
        *h = Hit(); h->on = true;
        auto pitched = [&] (double f0, double f1, double d, double peak) { Comp c; c.kind = 0; c.f = f0; c.fr = std::pow (f1 / f0, 1.0 / (d * 0.4 * sr)); c.fN = (int) (d * 0.4 * sr); setEnv (c, peak, d, 0); h->add (c); };
        auto noise = [&] (Biquad::Kind k, double fr, double d, double peak, double q, bool dbq, double at = 0, double len = -1) { Comp c; c.kind = 1; c.flt.set (k, sr, fr, dbq ? qDb (q) : q); setEnv (c, peak, d, at); c.noiseLeft = (int) ((len < 0 ? d + 0.05 : len) * sr); h->add (c); };
        auto metal = [&] (double d, double peak) { Comp c; c.kind = 2; c.flt.set (Biquad::HP, sr, 9000, qDb (1)); static const double fr[6] = { 205.3, 304.4, 369.6, 522.7, 540, 800 }; for (int i = 0; i < 6; ++i) c.mf[i] = fr[i]; setEnv (c, peak, d, 0); c.noiseLeft = (int) ((d + 0.05) * sr); h->add (c); };
        if (hardKit && pitch != 36 && pitch != 35)
        {
            if (pitch == 38 || pitch == 40) { pitched (240, 160, .14, .55 * v); noise (Biquad::BP, 2600, .24, .9 * v, .7, false); noise (Biquad::HP, 5000, .2, .35 * v, 1, true); }
            else if (pitch == 39) { for (int i = 0; i < 4; ++i) noise (Biquad::BP, 1600, i < 3 ? .011 : .32, .8 * v, .8, false, i * .009, .1); }
            else if (pitch == 42 || pitch == 44) { noise (Biquad::HP, 9500, .04, .4 * v, 1, true); metal (.035, .14 * v); }
            else if (pitch == 46) { noise (Biquad::HP, 8500, .26, .34 * v, 1, true); metal (.26, .16 * v); }
            else if (pitch == 49 || pitch == 51) { noise (Biquad::HP, 4500, 1.8, .4 * v, 1, true); metal (1.8, .18 * v); }
            else if (pitch == 37) { pitched (1200, 700, .03, .5 * v); noise (Biquad::HP, 3500, .04, .35 * v, 1, true); }
            else { const double b = tomBase (pitch, true); pitched (b * 2.2, b, .34, .85 * v); }
            return;
        }
        if (pitch == 36 || pitch == 35) { pitched (160, 44, .42, 1.1 * v); noise (Biquad::LP, 900, .02, .4 * v, 1, true); }
        else if (pitch == 38 || pitch == 40) { pitched (220, 140, .12, .5 * v); noise (Biquad::HP, 1500, .2, .75 * v, 1, true); }
        else if (pitch == 37) { pitched (900, 600, .03, .5 * v); noise (Biquad::HP, 3000, .03, .3 * v, 1, true); }
        else if (pitch == 39) { for (int i = 0; i < 3; ++i) noise (Biquad::BP, 1300, i < 2 ? .012 : .18, .7 * v, 1.2, false, i * .011, .1); }
        else if (pitch == 42 || pitch == 44) noise (Biquad::HP, 7500, .055, .45 * v, 1, true);
        else if (pitch == 46) noise (Biquad::HP, 7000, .35, .4 * v, 1, true);
        else if (pitch == 49 || pitch == 51) noise (Biquad::HP, 5200, 1.3, .45 * v, 1, true);
        else { const double b = tomBase (pitch, false); pitched (b * 1.8, b, .3, .8 * v); }
    }
    void noteOff (int) override {}
    void allOff() override { for (auto& h : hits) h.on = false; }
    void render (float* L, float* R, int n, const InstSpec&) override
    {
        std::memset (L, 0, sizeof (float) * (size_t) n);
        for (auto& h : hits) if (h.on) h.render (L, n, sr);
        for (int i = 0; i < n; ++i) R[i] = L[i];
    }
private:
    static double tomBase (int p, bool hard)
    {
        if (hard) { switch (p) { case 41: return 80; case 43: return 100; case 45: return 130; case 47: return 155; case 48: return 190; case 50: return 220; default: return 140; } }
        switch (p) { case 41: return 90; case 43: return 110; case 45: return 140; case 47: return 165; case 48: return 200; case 50: return 230; default: return 150; }
    }
    struct Comp
    {
        int kind = 0; double env = 0, k = 1; int left = 0, delay = 0;
        double ph = 0, f = 100, fr = 1; int fN = 0; Biquad flt; unsigned rng = 777; int noiseLeft = 0; double mf[6] {}, mph[6] {};
    };
    void setEnv (Comp& c, double peak, double d, double at) const { c.env = peak; c.k = std::pow (0.0008 / peak, 1.0 / (d * sr)); c.left = (int) (d * sr); c.delay = (int) (at * sr); }
    struct Hit
    {
        bool on = false; int age = 0; Comp c[8]; int n = 0;
        void add (const Comp& x) { if (n < 8) c[n++] = x; }
        void render (float* out, int cnt, double sr)
        {
            bool any = false;
            for (int i = 0; i < cnt; ++i)
            {
                double acc = 0;
                for (int j = 0; j < n; ++j)
                {
                    Comp& q = c[j];
                    if (q.delay > 0) { --q.delay; any = true; continue; }
                    if (q.left <= 0) continue;
                    any = true; --q.left;
                    double s = 0;
                    if (q.kind == 0) { s = std::sin (2 * kPiD * q.ph); q.ph += q.f / sr; q.ph -= std::floor (q.ph); if (q.fN > 0) { q.f *= q.fr; --q.fN; } }
                    else if (q.kind == 1) { if (q.noiseLeft > 0) { --q.noiseLeft; q.rng = q.rng * 1664525u + 1013904223u; s = q.flt.run (0, (double) (int) q.rng / 2147483648.0); } }
                    else { double m = 0; for (int s6 = 0; s6 < 6; ++s6) { q.mph[s6] += q.mf[s6] / sr; q.mph[s6] -= std::floor (q.mph[s6]); m += q.mph[s6] < 0.5 ? 1.0 : -1.0; } if (q.noiseLeft > 0) { --q.noiseLeft; s = q.flt.run (0, m); } }
                    acc += s * q.env; q.env *= q.k;
                }
                out[i] += (float) acc;
            }
            age += cnt; if (! any) on = false;
        }
    };
    Hit hits[24];
};

// ---- Hard Synth: unison oscillators, FM, vibrato, pitch dive, resonant filter with envelope, sub, then the shared shaper -------------------
class HardInst : public Inst
{
public:
    static constexpr int kVoices = 24;
    void noteOn (int pitch, float vel, const InstSpec& p) override
    {
        Voice* v = nullptr; for (auto& x : vs) if (! x.on) { v = &x; break; }
        if (! v) { v = &vs[0]; for (auto& x : vs) if (x.t > v->t) v = &x; }
        *v = Voice(); v->on = true; v->pitch = pitch; v->amp = 0.34 * std::pow (std::max (0.0f, vel), 1.3f); v->f = mtofD (pitch);
        v->n = std::max (1, (int) std::lround (p.v[1])); for (int i = 0; i < 9; ++i) { v->ph[i] = 0; }
        (void) p;
    }
    void noteOff (int pitch) override { for (auto& x : vs) if (x.on && ! x.rel && x.pitch == pitch) { x.rel = true; } }
    void allOff() override { for (auto& x : vs) x.on = false; }
    void render (float* L, float* R, int n, const InstSpec& p) override
    {
        std::memset (L, 0, sizeof (float) * (size_t) n); std::memset (R, 0, sizeof (float) * (size_t) n);
        for (auto& v : vs) if (v.on) voiceRender (v, L, R, n, p);
        shaper.setCurve (p.v[16], p.v[17], (int) p.v[18]);
        shaper.process (L, n, 0); shaper.process (R, n, 1);
        for (int i = 0; i < n; ++i) { L[i] *= 0.4f; R[i] *= 0.4f; }
    }
private:
    struct Voice
    {
        bool on = false, rel = false; int pitch = 60, n = 1; double amp = 0.3, f = 440, t = 0, e = 0.0001, relG = 1; bool atkDone = false;
        double ph[9] {}, phSub = 0, phM = 0, phV = 0; Biquad flt; int cnt = 0;
    };
    static double blep (double t, double dt) { if (t < dt) { t /= dt; return t + t - t * t - 1; } if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; } return 0; }
    static double wave (int kind, double ph, double dt)
    {
        switch (kind)
        {
            case 1: { double y = ph < 0.5 ? 1.0 : -1.0; y += blep (ph, dt); double p2 = ph + 0.5; p2 -= std::floor (p2); y -= blep (p2, dt); return y; }
            case 2: return 4.0 * std::fabs (ph - 0.5) - 1.0;
            case 3: return std::sin (2 * kPiD * ph);
            default: return 2.0 * ph - 1.0 - blep (ph, dt);
        }
    }
    void voiceRender (Voice& v, float* L, float* R, int n, const InstSpec& p)
    {
        const int kind = (int) p.v[0], ftype = (int) p.v[7];
        const double det = p.v[2], wid = p.v[3], sub = p.v[4], fm = p.v[5], fmr = p.v[6], cutP = p.v[8], res = p.v[9], fenv = p.v[10], fdec = p.v[11], dive = p.v[12], divet = p.v[13], vib = p.v[14], vrate = p.v[15];
        const double atk = std::max (0.001, p.v[19] / 1000.0), dec = std::max (0.01, p.v[20] / 1000.0 / 3.0), sus = p.v[21], rt = std::max (0.02, (double) p.v[22]);
        const double base = std::min (16000.0, 100.0 * std::pow (160.0, cutP)), fmax = std::min (20000.0, base * std::pow (2.0, fenv)), tauF = std::max (0.004, fdec / 1000.0 / 3.0);
        const double tauD = std::max (0.004, divet / 1000.0 / 3.0), gs = 1.0 / std::sqrt ((double) v.n), dt = 1.0 / sr;
        const double decK = std::exp (-1.0 / (dec * sr)), relK = std::exp (-1.0 / (rt / 4.0 * sr)), atkInc = v.amp / (atk * sr);
        double pl[9], pr[9];
        for (int i = 0; i < v.n; ++i) { const double pn = v.n > 1 ? (i / (double) (v.n - 1) * 2 - 1) * wid * (i % 2 ? 1 : -1) : 0.0, x = (pn + 1) * 0.5 * kPiD * 0.5; pl[i] = std::cos (x); pr[i] = std::sin (x); if (v.n == 1) { pl[i] = pr[i] = 1.0; } }
        for (int s = 0; s < n; ++s)
        {
            const double t = v.t;
            if ((v.cnt++ & 15) == 0)
            {
                const double fc = base + (fmax - base) * std::exp (-t / tauF);
                v.flt.set (ftype == 2 ? Biquad::BP : ftype == 1 ? Biquad::HP : Biquad::LP, sr, fc, ftype == 2 ? std::max (0.1, res) : qDb (res));
            }
            double fb = v.f; if (dive > 0) fb = v.f + (v.f * std::pow (2.0, dive / 12.0) - v.f) * std::exp (-t / tauD);
            double dev = 0;
            if (fm > 0.005) { const double mg = v.f * fm * 1.2 + (v.f * fm * 3.0 - v.f * fm * 1.2) * std::exp (-t / 0.15); v.phM += v.f * fmr * dt; v.phM -= std::floor (v.phM); dev = mg * std::sin (2 * kPiD * v.phM); }
            double vc = 0; if (vib > 0.5) { v.phV += vrate * dt; v.phV -= std::floor (v.phV); vc = vib * std::min (1.0, t / 0.12) * std::sin (2 * kPiD * v.phV); }
            double l = 0, r = 0;
            for (int i = 0; i < v.n; ++i)
            {
                const double d = v.n > 1 ? (i / (double) (v.n - 1) * 2 - 1) * det : 0.0;
                const double fi = (fb + dev) * std::pow (2.0, (d + vc) / 1200.0), inc = std::max (0.0, fi) * dt;
                v.ph[i] += inc; v.ph[i] -= std::floor (v.ph[i]);
                const double y = wave (kind, v.ph[i], std::min (0.45, inc)) * gs;
                l += y * pl[i]; r += y * pr[i];
            }
            double fl = v.flt.run (0, l), fr = v.flt.run (1, r);
            if (sub > 0.01) { v.phSub += v.f * 0.5 * dt; v.phSub -= std::floor (v.phSub); const double ss = std::sin (2 * kPiD * v.phSub) * sub * 0.8; fl += ss; fr += ss; }
            // amp envelope: linear attack, then an exponential approach to the sustain level; release is a separate multiplier
            if (! v.atkDone) { v.e += atkInc; if (v.e >= v.amp) { v.e = v.amp; v.atkDone = true; } }
            else { const double tgt = v.amp * sus; v.e = tgt + (v.e - tgt) * decK; }
            if (v.rel) { v.relG *= relK; }
            const double g = v.e * v.relG;
            L[s] += (float) (fl * g); R[s] += (float) (fr * g);
            v.t += dt;
            if (v.rel && v.relG < 1e-4) { v.on = false; break; }
            if (v.t > 60.0) { v.on = false; break; }
        }
    }
    Voice vs[kVoices]; Shaper shaper;
};

// ---- Basic instruments of the page: Synth (2 detuned oscillators), Bass (saw + sub sine), Pad (3 detuned oscillators), Keys (FM electric piano) ----
// Same formulas as startVoice() in the page: one resonant low-pass, a linear attack then an exponential approach to the sustain level, and an exponential release.
// Chromium's low-pass takes its resonance in dB and turns it into a Q of 1 / d, d = sqrt((4 - sqrt(16 - 16 / g^2)) / 2), g = 10^(dB / 20)
// Web Audio normalises its band-limited saw and square to a peak of 1; the Gibbs overshoot of the band-limited shape is about 18 %, so they are 0.85 of the ideal shape
constexpr double kWebPeak = 0.85;
// a Web Audio oscillator starts at zero going up (it is a sine series), so the phase at which our wave shapes cross zero upwards
inline double oscStartPhase (int kind) { return kind == 0 ? 0.5 : kind == 2 ? 0.75 : 0.0; }
inline double oscBlep (double t, double dt) { if (t < dt) { t /= dt; return t + t - t * t - 1; } if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; } return 0; }
inline double oscWave (int kind, double ph, double dt)
{
    switch (kind)
    {
        case 1: { double y = ph < 0.5 ? 1.0 : -1.0; y += oscBlep (ph, dt); double p2 = ph + 0.5; p2 -= std::floor (p2); y -= oscBlep (p2, dt); return y * kWebPeak; }
        case 2: return 4.0 * std::fabs (ph - 0.5) - 1.0;
        case 3: return std::sin (2 * kPiD * ph);
        default: return (2.0 * ph - 1.0 - oscBlep (ph, dt)) * kWebPeak;
    }
}

class BasicInst : public Inst
{
public:
    static constexpr int kVoices = 24;
    explicit BasicInst (InstType t) : mode (t) {}
    void noteOn (int pitch, float vel, const InstSpec& p) override
    {
        Voice* v = nullptr; for (auto& x : vs) if (! x.on) { v = &x; break; }
        if (! v) { v = &vs[0]; for (auto& x : vs) if (x.t > v->t) v = &x; }
        *v = Voice(); v->on = true; v->pitch = pitch; v->f = mtofD (pitch);
        const double vv = std::pow (std::max (0.0f, vel), 1.3f), cutP = std::max (0.0f, std::min (1.0f, p.v[1]));
        v->cut = 200.0 * std::pow (60.0, cutP); v->kind = (int) p.v[0]; v->rt = std::max (0.03, (double) p.v[2] * (mode == InstType::Pad ? 1.2 : 1.0));
        v->amp = 0.22 * vv; v->atk = 0.006; v->dec = 0.25; v->sus = 0.7; v->q = 1.2;
        auto cents = [] (double c) { return std::pow (2.0, c / 1200.0); };
        switch (mode)
        {
            case InstType::Synth: v->n = 2; v->mul[0] = cents (-8); v->mul[1] = cents (8); v->wv[0] = v->wv[1] = v->kind; break;
            case InstType::Bass: v->n = 2; v->mul[0] = 1; v->mul[1] = 0.5; v->wv[0] = v->kind == 3 ? 3 : 0; v->wv[1] = 3; v->amp = 0.3 * vv; v->sus = 0.8; v->q = 3.0; break;
            case InstType::Pad: v->n = 3; v->mul[0] = cents (-13); v->mul[1] = 1; v->mul[2] = cents (13); v->wv[0] = v->wv[1] = v->wv[2] = v->kind; v->atk = 0.4; v->sus = 0.9; v->amp = 0.11 * vv; break;
            default: v->n = 2; v->mul[0] = 1; v->mul[1] = 2.0 * cents (3); v->wv[0] = 3; v->wv[1] = 2; v->amp = 0.2 * vv; v->dec = 0.8; v->sus = 0.35; v->mg0 = v->f * 1.6 * vv + v->f * 0.4; break;
        }
        for (int i = 0; i < v->n; ++i) v->ph[i] = oscStartPhase (v->wv[i]);
    }
    void noteOff (int pitch) override { for (auto& x : vs) if (x.on && ! x.rel && x.pitch == pitch) x.rel = true; }
    void allOff() override { for (auto& x : vs) x.on = false; }
    void render (float* L, float* R, int n, const InstSpec&) override
    {
        std::memset (L, 0, sizeof (float) * (size_t) n);
        for (auto& v : vs) if (v.on) voiceRender (v, L, n);
        std::memcpy (R, L, sizeof (float) * (size_t) n);
    }
private:
    struct Voice
    {
        bool on = false, rel = false, atkDone = false; int pitch = 60, n = 2, kind = 0, wv[3] {}, cnt = 0;
        double f = 440, cut = 1000, rt = 0.25, amp = 0.2, atk = 0.006, dec = 0.25, sus = 0.7, q = 1.2, mul[3] {}, ph[3] {}, phM = 0, mg0 = 0, t = 0, e = 0.0001, relG = 1;
        Biquad flt;
    };
    void voiceRender (Voice& v, float* out, int n)
    {
        const double dt = 1.0 / sr, gs = 1.0 / std::sqrt ((double) v.n), atk = std::max (0.001, v.atk), decK = std::exp (-1.0 / (v.dec / 3.0 * sr)), relK = std::exp (-1.0 / (v.rt / 4.0 * sr)), atkInc = v.amp / (atk * sr);
        for (int s = 0; s < n; ++s)
        {
            const double t = v.t;
            if ((v.cnt++ & 15) == 0)
            {
                double fc = v.cut;
                if (mode == InstType::Synth) fc = v.cut + (std::min (v.cut * 3, 16000.0) - v.cut) * std::exp (-t / 0.12);
                else if (mode == InstType::Bass) fc = v.cut + 120 + (v.cut * 2.5 + 200 - (v.cut + 120)) * std::exp (-t / 0.09);
                else if (mode == InstType::Keys) fc = std::max (v.cut, 2000.0);
                v.flt.set (Biquad::LP, sr, std::min (fc, 20000.0), qLpWeb (v.q));
            }
            double y;
            if (mode == InstType::Keys)
            {
                const double mg = v.f * 0.05 + (v.mg0 - v.f * 0.05) * std::exp (-t / 0.35);
                v.phM += v.f * dt; v.phM -= std::floor (v.phM);
                v.ph[0] += (v.f + mg * std::sin (2 * kPiD * v.phM)) * dt; v.ph[0] -= std::floor (v.ph[0]);
                const double inc = v.f * v.mul[1] * dt; v.ph[1] += inc; v.ph[1] -= std::floor (v.ph[1]);
                y = (std::sin (2 * kPiD * v.ph[0]) + oscWave (2, v.ph[1], inc)) * gs;
            }
            else
            {
                y = 0;
                for (int i = 0; i < v.n; ++i) { const double inc = v.f * v.mul[i] * dt; v.ph[i] += inc; v.ph[i] -= std::floor (v.ph[i]); y += oscWave (v.wv[i], v.ph[i], std::min (0.45, inc)); }
                y *= gs;
            }
            y = v.flt.run (0, y);
            if (! v.atkDone) { v.e += atkInc; if (v.e >= v.amp) { v.e = v.amp; v.atkDone = true; } }
            else { const double tgt = v.amp * v.sus; v.e = tgt + (v.e - tgt) * decK; }
            if (v.rel) v.relG *= relK;
            out[s] += (float) (y * v.e * v.relG);
            v.t += dt;
            if ((v.rel && v.relG < 1e-4) || v.t > 60.0) { v.on = false; break; }
        }
    }
    InstType mode; Voice vs[kVoices];
};

// ---- FX Riser / Impact (same graph as sfxVoice() in the page): riser, downlifter and noise sweep are a noise band-pass sweep plus a saw glide over the note length; impact is a pitch-dropping sine and a closing noise thump ----
class SfxInst : public Inst
{
public:
    void noteOn (int pitch, float vel, const InstSpec& p) override { noteOnLen (pitch, vel, p, 0); }
    void noteOnLen (int pitch, float vel, const InstSpec& p, int64_t len) override
    {
        Voice* v = nullptr; for (auto& x : vs) if (! x.on) { v = &x; break; }
        if (! v) { v = &vs[0]; for (auto& x : vs) if (x.t > v->t) v = &x; }
        *v = Voice(); v->on = true; v->kind = (int) p.v[0]; v->tone = p.v[1]; v->res = std::max (0.05, (double) p.v[2]);
        v->v = std::pow (std::max (0.0f, vel), 1.3f) * p.v[3]; v->f0 = mtofD (pitch); v->seed = 0x9E3779B9u * (uint32_t) (++counter) + 12345u;
        v->d = std::max (0.15, len > 0 ? (double) len / sr : 1.5);      // live notes: the page plans the sweep only at note-off, here they sweep for 1.5 s
        v->tsPh = 0;
    }
    void noteOff (int) override {}
    void allOff() override { for (auto& x : vs) x.on = false; }
    void render (float* L, float* R, int n, const InstSpec&) override
    {
        std::memset (L, 0, sizeof (float) * (size_t) n);
        for (auto& v : vs) if (v.on) voiceRender (v, L, n);
        std::memcpy (R, L, sizeof (float) * (size_t) n);
    }
private:
    struct Voice { bool on = false; int kind = 0, cnt = 0; double tone = 0.35, res = 2.5, v = 0.5, f0 = 440, d = 1.5, t = 0, tsPh = 0, sinPh = 0; uint32_t seed = 1; Biquad flt; };
    static double expRamp (double a, double b, double x) { return a * std::pow (b / a, std::min (1.0, std::max (0.0, x))); }
    double noise (Voice& v) { v.seed ^= v.seed << 13; v.seed ^= v.seed >> 17; v.seed ^= v.seed << 5; return (double) v.seed / 2147483648.0 - 1.0; }
    void voiceRender (Voice& v, float* out, int n)
    {
        const double dt = 1.0 / sr;
        for (int s = 0; s < n; ++s)
        {
            const double t = v.t; double y;
            if (v.kind == 3)
            {   // impact: 110 -> 30 Hz sine over 0.6 s, gain v -> .001 over 2.2 s; noise through a low-pass 2500 -> 90 Hz over 1.2 s, gain v*.8 -> .001 over 1.4 s, noise lasts 1.5 s
                if ((v.cnt++ & 15) == 0) v.flt.set (Biquad::LP, sr, expRamp (2500, 90, t / 1.2), qLpWeb (1.0));
                v.sinPh += expRamp (110, 30, t / 0.6) * dt; v.sinPh -= std::floor (v.sinPh);
                y = std::sin (2 * kPiD * v.sinPh) * v.v * expRamp (1.0, 0.001 / std::max (1e-9, v.v), t / 2.2) ;
                if (t < 1.5) y += v.flt.run (0, noise (v)) * v.v * 0.8 * expRamp (1.0, 0.001 / std::max (1e-9, v.v * 0.8), t / 1.4);
                if (t > 2.3) { v.on = false; break; }
            }
            else
            {
                const bool up = v.kind != 1; const double x = t / v.d;
                if ((v.cnt++ & 15) == 0) v.flt.set (Biquad::BP, sr, up ? expRamp (250, 9000, x) : expRamp (9000, 250, x), v.res);
                const double f = up ? expRamp (v.f0, v.f0 * 4, x) : expRamp (v.f0 * 4, v.f0, x);
                v.tsPh += f * dt; v.tsPh -= std::floor (v.tsPh);
                double e;
                if (t < v.d - 0.01) e = up ? expRamp (0.02, v.v, t / std::max (1e-4, v.d - 0.01)) : expRamp (v.v, 0.02, t / std::max (1e-4, v.d - 0.01));
                else if (t < v.d + 0.02) { const double e0 = up ? v.v : 0.02; e = e0 * (1.0 - (t - (v.d - 0.01)) / 0.03); }
                else e = 0;
                y = (v.flt.run (0, noise (v)) * (1.0 - v.tone * 0.7) + oscWave (0, v.tsPh, std::min (0.45, f * dt)) * v.tone * 0.35) * e;
                if (t > v.d + 0.05) { v.on = false; break; }
            }
            out[s] += (float) y; v.t += dt;
        }
    }
    Voice vs[8]; uint32_t counter = 0;
};

// ---- Wavetable synth (same maths as the page's ls-wt worklet): two wavetable oscillators with unison and warp, sub, noise, filter, 3 envelopes, 3 LFOs, 8-slot modulation matrix ----
class WtInst : public Inst
{
public:
    WtInst() { for (auto& v : vs) v = Voice(); }
    void prepare (double s) override { Inst::prepare (s); rack.prepare (s); }
    void warm (const InstSpec& sp) override { if (sp.wt) rack.warm (*sp.wt); }
    void noteOn (int pitch, float vel, const InstSpec& sp) override
    {
        if (! sp.wt) return;
        const WtCfg& C = *sp.wt; const int vox = std::max (1, std::min (16, C.vox));
        const double velD = vel;
        if (vox == 1 && C.gl > 0)
        {   // slide: a note that starts while another is still held glides to the new pitch without retriggering
            for (auto& x : vs) if (x.on && ! x.kill && ! x.rel) { x.id = pitch; x.p = pitch; x.vel = velD; x.ser = ++serial; x.acc = (C.acc > 0 && velD >= 0.85) ? 1 : 0; return; }
        }
        int act = 0; for (auto& v : vs) if (v.on && ! v.kill) ++act;
        while (act >= vox)
        {
            Voice* o = nullptr; for (auto& v : vs) if (v.on && ! v.kill && (! o || v.ser < o->ser)) o = &v;
            if (! o) break;
            o->kill = true; --act;
        }
        Voice* v = nullptr; for (auto& x : vs) if (! x.on) { v = &x; break; }
        if (! v) { double lo = 1e9; for (auto& x : vs) if (x.el[0] < lo) { lo = x.el[0]; v = &x; } }
        v->on = true; v->id = pitch; v->ser = ++serial; v->p = pitch; v->pc = pitch; v->acc = (C.acc > 0 && velD >= 0.85) ? 1 : 0; v->vel = velD; v->rel = false; v->kill = false; v->bpm = C.bpm > 0 ? C.bpm : 120; v->rnd = rnd(); v->g = 0;
        for (int k = 0; k < 3; ++k) { v->es[k] = 0; v->el[k] = 0; v->et[k] = 0; v->lf[k] = 0; v->lh[k] = rnd(); }
        for (int i = 0; i < 16; ++i) { v->pa[i] = std::fmod (C.a.ph + C.a.rnd * (rnd() * 0.5 + 0.5), 1.0); v->pb[i] = std::fmod (C.b.ph + C.b.rnd * (rnd() * 0.5 + 0.5), 1.0); }
        v->ps = 0; for (double& x : v->fs) x = 0;
    }
    void noteOff (int pitch) override { for (auto& v : vs) if (v.on && v.id == pitch && ! v.kill) v.rel = true; }
    void allOff() override { for (auto& v : vs) if (v.on) v.kill = true; }
    void render (float* L, float* R, int n, const InstSpec& sp) override
    {
        std::memset (L, 0, sizeof (float) * (size_t) n); std::memset (R, 0, sizeof (float) * (size_t) n);
        if (! sp.wt) return;
        for (int i = 0; i < n;)
        {
            const int c = std::min (16, n - i);
            for (auto& v : vs) if (v.on) voiceBlock (v, c, L, R, i, sp);
            i += c;
        }
        if (WtRack::anyActive (*sp.wt)) rack.process (L, R, n, *sp.wt);      // the effect rack sits between the voices and the drive stage
        shaper.setCurve (sp.v[0], sp.v[1], (int) sp.v[2]);
        shaper.process (L, n, 0); shaper.process (R, n, 1);
        for (int i = 0; i < n; ++i) { L[i] *= 0.5f; R[i] *= 0.5f; }     // the page's output gain after the shaper
    }
private:
    struct Voice
    {
        bool on = false, rel = false, kill = false; int id = 0, acc = 0; uint64_t ser = 0; double p = 60, pc = 60, vel = 1, rnd = 0, bpm = 120, g = 0, ps = 0;
        int es[3] {}; double el[3] {}, et[3] {}, lf[3] {}, lh[3] {}, pa[16] {}, pb[16] {}, fs[12] {};
    };
    static double sat (double x) { x = x < -3 ? -3 : x > 3 ? 3 : x; return x * (27 + x * x) / (27 + 9 * x * x); }
    static double clampf (double x, double a, double b) { return x < a ? a : x > b ? b : x; }
    double rnd() { uint32_t x = ns; x ^= x << 13; x ^= x >> 17; x ^= x << 5; ns = x; return (double) ns / 2147483648.0 - 1; }
    void envStep (Voice& v, int k, const double* E, double dt)
    {
        int st = v.es[k]; double lv = v.el[k], t = v.et[k];
        if (v.rel && st < 4) { st = 4; t = 0; }
        switch (st)
        {
            case 0: if (E[0] <= 0.0005) { lv = 1; st = 1; t = 0; } else { lv += dt / E[0]; if (lv >= 1) { lv = 1; st = 1; t = 0; } } break;
            case 1: t += dt; if (t >= E[1]) { st = 2; t = 0; } break;
            case 2: { const double s = E[3]; lv = s + (lv - s) * std::exp (-5 * dt / std::max (0.001, E[2])); if (std::fabs (lv - s) < 0.0005) { lv = s; st = 3; } } break;
            case 3: lv = E[3]; break;
            default: lv *= std::exp (-5 * dt / std::max (0.002, E[4]));
        }
        v.es[k] = st; v.el[k] = lv; v.et[k] = t;
    }
    void renderOsc (const WtOsc& O, const WtTable* tab, double* phs, double note, double posM, double pitM, double warM, double lvlM, double detM, int n)
    {
        if (! O.on || tab == nullptr) return;
        static const double FMR[4] { 1, 2, 3, 5 };
        const double srd = sr;
        const int nU = std::max (1, std::min (16, O.uni));
        const double pos = clampf (O.pos + posM, 0, 1), wa = clampf (O.wa + warM, 0, 1), lvl = std::max (0.0, O.lvl + lvlM);
        if (lvl < 0.0001) return;
        const double semis = note + O.tr + (pitM + md[5]) * 48, base = 440 * std::pow (2.0, (semis - 69) / 12);
        const double detc = 100 * std::pow (clampf (O.det + detM, 0, 1), 1.5); const int wm = O.wm;
        const int fr = tab->fr; double fp = pos * (fr - 1); int i0 = (int) std::floor (fp), i1 = std::min (i0 + 1, fr - 1); double ff = fp - i0;
        if (i0 >= fr - 1) { i0 = fr - 1; i1 = fr - 1; ff = 0; }
        double wmul = 1;
        if (wm == 1 || wm == 2) wmul = 1 + 3 * wa; else if (wm == 3) wmul = 1 + 7 * wa; else if (wm == 4) wmul = 1 / (0.5 - 0.4 * wa); else if (wm == 5) wmul = 1 + wa; else if (wm >= 6 && wm <= 9) wmul = 1 + wa * FMR[wm - 6] * 1.5;
        const double sq = wm == 4 ? 0.5 - 0.4 * wa : 0.5, fmr = wm >= 6 && wm <= 9 ? FMR[wm - 6] : 1, fma = wa * 0.5, q = 2 + (1 - wa) * 62, expo = 1 + 3 * wa, sync = 1 + 7 * wa;
        double ss = 0;
        for (int j = 0; j < nU; ++j) { const double x = nU > 1 ? (double) j / (nU - 1) * 2 - 1 : 0, w = 1 + (O.bl - 1) * std::fabs (x); wj[j] = w; ss += w * w; }
        const double norm = lvl / std::sqrt (ss); const int o0 = i0 * WtTable::TS, o1 = i1 * WtTable::TS;
        for (int j = 0; j < nU; ++j)
        {
            const double x = nU > 1 ? (double) j / (nU - 1) * 2 - 1 : 0, cents = x * detc;
            double inc = base * std::pow (2.0, cents / 1200) / srd; if (inc > 0.45) inc = 0.45;
            const double ie = inc * wmul; int m = 0, h = 1024; const double lim = 0.5 / ie; while (h > lim && m < 9) { h >>= 1; ++m; }
            const float* T = tab->mips[m].data();
            const double pn = std::max (-1.0, std::min (1.0, x * (j & 1 ? -1 : 1) * O.wid + O.pan)), ang = (pn + 1) * 0.7853981633974483, gl = std::cos (ang) * wj[j] * norm, gr = std::sin (ang) * wj[j] * norm;
            double ph = phs[j];
            for (int s = 0; s < n; ++s)
            {
                ph += inc; if (ph >= 1) ph -= 1;
                double x2 = ph;
                switch (wm)
                {
                    case 1: x2 = std::pow (ph, expo); break;
                    case 2: x2 = 1 - std::pow (1 - ph, expo); break;
                    case 3: x2 = ph * sync; x2 -= std::floor (x2); break;
                    case 4: x2 = ph < sq ? ph / sq * 0.5 : 0.5 + (ph - sq) / (1 - sq) * 0.5; break;
                    case 5: x2 = ph + wa * ((ph < 0.5 ? 2 * ph : 2 - 2 * ph) - ph); break;
                    case 6: case 7: case 8: case 9: x2 = ph + fma * std::sin (6.283185307179586 * fmr * ph); x2 -= std::floor (x2); break;
                    default: break;
                }
                if (x2 >= 1) x2 = 0.99999; else if (x2 < 0) x2 = 0;
                const double idx = x2 * 2048; const int i = (int) idx; const double fq = idx - i, a0 = T[o0 + i];
                double y = a0 + (T[o0 + i + 1] - a0) * fq;
                if (ff > 0) { const double b0 = T[o1 + i]; y += (b0 + (T[o1 + i + 1] - b0) * fq - y) * ff; }
                if (wm == 10 && wa > 0.001) y = std::round (y * q) / q;
                mL[s] = (float) ((double) mL[s] + y * gl); mR[s] = (float) ((double) mR[s] + y * gr);
            }
            phs[j] = ph;
        }
    }
    void voiceBlock (Voice& v, int n, float* L, float* R, int off, const InstSpec& sp)
    {
        const WtCfg& C = *sp.wt; const double srd = sr, dt = n / srd;
        for (int k = 0; k < 3; ++k) envStep (v, k, C.e[k], dt);
        if (C.gl > 0 && v.pc != v.p) { v.pc += (v.p - v.pc) * (1 - std::exp (-dt / std::max (0.003, C.gl * 0.35))); if (std::fabs (v.p - v.pc) < 0.002) v.pc = v.p; } else v.pc = v.p;
        if (v.kill) v.el[0] *= std::exp (-dt / 0.003);
        sv[0] = 0; sv[1] = v.el[1]; sv[2] = v.el[2];
        for (int k = 0; k < 3; ++k)
        {
            const double* Lf = C.l[k]; const double rate = Lf[2] != 0 ? (v.bpm / 60) / Lf[3] : Lf[1]; double ph = v.lf[k] + rate * dt;
            if (ph >= 1) { ph -= std::floor (ph); v.lh[k] = rnd(); }
            v.lf[k] = ph; double y;
            switch ((int) Lf[0]) { case 0: y = std::sin (6.283185307179586 * ph); break; case 1: y = ph < 0.25 ? 4 * ph : ph < 0.75 ? 2 - 4 * ph : 4 * ph - 4; break; case 2: y = 2 * ph - 1; break; case 3: y = ph < 0.5 ? 1 : -1; break; default: y = v.lh[k]; }
            sv[3 + k] = y;
        }
        sv[6] = v.vel; sv[7] = clampf ((v.p - 60) / 36, -1, 1); sv[8] = v.rnd;
        for (double& x : md) x = 0;
        for (int i = 0; i < 8; ++i) if (C.ms[i] && C.md[i]) md[C.md[i]] += sv[C.ms[i]] * C.ma[i];
        if (v.acc) { md[10] += C.acc * 0.12 * (0.4 + sv[1] * 0.6); md[11] += C.acc * 0.12; }
        const double note = C.fix ? C.root : v.pc;
        for (int s = 0; s < n; ++s) { mL[s] = 0; mR[s] = 0; }
        renderOsc (C.a, sp.tab[0].get(), v.pa, note, md[1], md[3], md[6], md[8], md[12], n);
        renderOsc (C.b, sp.tab[1].get(), v.pb, note, md[2], md[4], md[7], md[9], md[13], n);
        const double sl = clampf (C.subLvl + md[14], 0, 1) * 0.7, nl = clampf (C.nz + md[15], 0, 1) * 0.5;
        if (sl > 0.0005)
        {
            const double f = 440 * std::pow (2.0, (note + C.subOct * 12 + md[5] * 48 - 69) / 12), inc = std::min (0.45, f / srd); const int sh = C.subSh; double ph = v.ps;
            for (int s = 0; s < n; ++s)
            {
                ph += inc; if (ph >= 1) ph -= 1;
                const double y = sh == 0 ? std::sin (6.283185307179586 * ph) : sh == 1 ? (ph < 0.25 ? 4 * ph : ph < 0.75 ? 2 - 4 * ph : 4 * ph - 4) : (ph < 0.5 ? 0.8 : -0.8);
                mL[s] = (float) ((double) mL[s] + y * sl); mR[s] = (float) ((double) mR[s] + y * sl);
            }
            v.ps = ph;
        }
        if (nl > 0.0005) for (int s = 0; s < n; ++s) { const double y = rnd() * nl; mL[s] = (float) ((double) mL[s] + y); mR[s] = (float) ((double) mR[s] + y); }
        const int ty = C.fty; double* fs = v.fs;
        if (ty >= 8)
        {
            const bool acid = ty == 9; const double cut = clampf (C.fcut * std::pow (2.0, md[10] * 7 + C.fkt * (note - 60) / 12), 20, std::min (18000.0, 0.45 * srd)), res = clampf (C.fres + md[11], 0, 1);
            const double g = std::min (0.92, 1 - std::exp (-6.283185307179586 * cut / (2 * srd))), k = (acid ? 3.7 : 4.1) * res, dr = 1 + clampf (C.fdrv + md[17], 0, 1) * 6, mk = 1 + res * (acid ? 0.55 : 0.4);
            for (int c = 0; c < 2; ++c)
            {
                float* buf = c ? mR : mL; const int o = c * 4; double s0 = fs[o], s1 = fs[o + 1], s2 = fs[o + 2], s3 = fs[o + 3], xp = fs[8 + c];
                double t0 = sat (s0), t1 = sat (s1), t2 = sat (s2), t3 = sat (s3);
                for (int s = 0; s < n; ++s)
                {
                    const double x = buf[s] * dr;
                    for (int q = 0; q < 2; ++q)
                    {
                        const double xi = q ? x : (x + xp) * 0.5, u = sat ((acid ? xi * 1.1 : xi) - k * s3);
                        s0 += g * (u - t0); t0 = sat (s0); s1 += g * (t0 - t1); t1 = sat (s1); s2 += g * (t1 - t2); t2 = sat (s2); s3 += g * (t2 - t3); t3 = sat (s3);
                    }
                    xp = x; buf[s] = (float) ((acid ? s2 + (s3 - s2) * 0.4 : s3) * mk);
                }
                fs[o] = std::fabs (s0) < 1e-15 ? 0 : s0; fs[o + 1] = std::fabs (s1) < 1e-15 ? 0 : s1; fs[o + 2] = std::fabs (s2) < 1e-15 ? 0 : s2; fs[o + 3] = std::fabs (s3) < 1e-15 ? 0 : s3; fs[8 + c] = xp;
            }
        }
        else if (ty > 0)
        {
            const double cut = clampf (C.fcut * std::pow (2.0, md[10] * 7 + C.fkt * (note - 60) / 12), 20, std::min (20000.0, 0.45 * srd)), res = clampf (C.fres + md[11], 0, 1);
            const bool two = ty == 2 || ty == 4 || ty == 6; const double Q = two ? 0.6 + res * res * 9 : 0.6 + res * res * 18, g = std::tan (3.14159265358979323846 * cut / srd), k = 1 / Q, a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const double dr = 1 + clampf (C.fdrv + md[17], 0, 1) * 8, comp = 1 / (1 + 0.12 * (dr - 1)); const bool use = dr > 1.01; const int mode = ty <= 2 ? 0 : ty <= 4 ? 1 : ty <= 6 ? 2 : 3;
            for (int c = 0; c < 2; ++c)
            {
                float* buf = c ? mR : mL; double a = fs[c * 2], b = fs[c * 2 + 1], a_ = fs[4 + c * 2], b_ = fs[5 + c * 2];
                for (int s = 0; s < n; ++s)
                {
                    double x = buf[s]; if (use) x = sat (x * dr) * comp * 1.2;
                    double v3 = x - b, v1 = a1 * a + a2 * v3, v2 = b + a2 * a + a3 * v3; a = 2 * v1 - a; b = 2 * v2 - b;
                    double y = mode == 0 ? v2 : mode == 1 ? x - k * v1 - v2 : mode == 2 ? v1 * k : x - k * v1;
                    if (two) { v3 = y - b_; v1 = a1 * a_ + a2 * v3; v2 = b_ + a2 * a_ + a3 * v3; a_ = 2 * v1 - a_; b_ = 2 * v2 - b_; y = mode == 0 ? v2 : mode == 1 ? y - k * v1 - v2 : mode == 2 ? v1 * k : y - k * v1; }
                    buf[s] = (float) y;
                }
                fs[c * 2] = std::fabs (a) < 1e-15 ? 0 : a; fs[c * 2 + 1] = std::fabs (b) < 1e-15 ? 0 : b; fs[4 + c * 2] = std::fabs (a_) < 1e-15 ? 0 : a_; fs[5 + c * 2] = std::fabs (b_) < 1e-15 ? 0 : b_;
            }
        }
        const double vg = std::pow (v.vel, 1.2) * C.gain * (1 + v.acc * C.acc * 0.4), g1 = v.el[0] * std::max (0.0, 1 + md[16]) * vg, g0 = v.g; v.g = g1;
        for (int s = 0; s < n; ++s) { const double gg = g0 + (g1 - g0) * (s + 1) / n; L[off + s] = (float) ((double) L[off + s] + (double) mL[s] * gg); R[off + s] = (float) ((double) R[off + s] + (double) mR[s] * gg); }
        const double* E1 = C.e[0];
        if ((v.es[0] == 3 && E1[3] < 1e-4) || (v.es[0] == 4 && v.el[0] < 1e-4) || (v.kill && v.el[0] < 1e-4)) v.on = false;
    }
    Voice vs[16]; uint64_t serial = 0; uint32_t ns = 2463534242u; double md[20] {}, sv[9] {}, wj[16] {}; float mL[16] {}, mR[16] {}; Shaper shaper; WtRack rack;
};

inline std::shared_ptr<Inst> makeInst (InstType t, double sr)
{
    std::shared_ptr<Inst> i;
    switch (t) { case InstType::KickPk: i = std::make_shared<KickPkInst>(); break; case InstType::Kb: i = std::make_shared<KickPkInst> (true); break; case InstType::Kick: i = std::make_shared<KickInst>(); break; case InstType::Drums: i = std::make_shared<DrumInst>(); break; case InstType::Hard: i = std::make_shared<HardInst>(); break; case InstType::E808: i = std::make_shared<E808Inst>(); break;
        case InstType::Synth: case InstType::Bass: case InstType::Pad: case InstType::Keys: i = std::make_shared<BasicInst> (t); break; case InstType::Sfx: i = std::make_shared<SfxInst>(); break; case InstType::Wt: i = std::make_shared<WtInst>(); break; default: return nullptr; }
    i->prepare (sr);
    return i;
}
}
