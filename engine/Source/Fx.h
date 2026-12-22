// Built-in effects of Loop Engine. Plain C++ (no JUCE) so the engine, the tests and later the Android library share it.
// Every effect works on a stereo pair of float buffers in place. Parameters arrive in an FxSpec (a fixed array of floats),
// so the audio thread never touches strings or maps. Internal state is double precision where it matters (filters).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <atomic>
#include <string>
#include <vector>

namespace le
{
constexpr double kPiD = 3.14159265358979323846;

enum class FxType { None, Eq, Comp, Delay, Limiter, Filter, Reverb, Chorus, Phaser, Trem, Dist, Ott, Ladder, HarmDist, Rumble, ProEq, KeyHarm, Clip, Imager, Plugin };

struct PDef { const char* k; float def; };

// parameter tables: the position in the table is the index in FxSpec::v. Same names and defaults as the page (FX_DEFS).
inline const std::vector<PDef>& fxDefs (FxType t)
{
    static const std::vector<PDef> none, eq { { "lsF", 100 }, { "lsG", 0 }, { "m1F", 500 }, { "m1G", 0 }, { "m1Q", 1 }, { "m2F", 3000 }, { "m2G", 0 }, { "m2Q", 1 }, { "hsF", 8000 }, { "hsG", 0 } },
        comp { { "thr", -20 }, { "ratio", 3 }, { "knee", 8 }, { "range", 60 }, { "att", 10 }, { "rel", 150 }, { "hold", 0 }, { "sc", 20 }, { "gain", 0 }, { "mix", 1 }, { "style", 0 }, { "auto", 0 } },
        delay { { "time", 375 }, { "fb", 0.35f }, { "mix", 0.3f }, { "tone", 5000 } },
        lim { { "gain", 0 }, { "ceil", -1 }, { "rel", 80 } },
        filt { { "mode", 0 }, { "cut", 2000 }, { "res", 1 } },
        rev { { "size", 1.6f }, { "pre", 15 }, { "tone", 7000 }, { "mix", 0.25f } },
        cho { { "rate", 0.8f }, { "depth", 0.5f }, { "mix", 0.5f } },
        pha { { "rate", 0.4f }, { "depth", 0.7f }, { "mix", 0.6f } },
        tre { { "rate", 5 }, { "depth", 0.6f } },
        dis { { "drive", 12 }, { "tone", 5000 }, { "mix", 1 } },
        ott { { "depth", 0.7f }, { "time", 0.5f }, { "up", 1 }, { "down", 1 }, { "low", 0 }, { "mid", 0 }, { "high", 0 }, { "inG", 0 }, { "outG", 0 }, { "mix", 1 } },
        lad { { "mode", 0 }, { "cut", 800 }, { "res", 0.4f }, { "drive", 6 }, { "env", 0 }, { "lfoR", 1 }, { "lfoD", 0 }, { "mix", 1 } },
        hd { { "band", 1 }, { "freq", 2500 }, { "q", 0.8f }, { "mode", 0 }, { "drive", 18 }, { "bias", 0 }, { "h2", 0 }, { "h3", 0 }, { "h4", 0 }, { "h5", 0 }, { "h6", 0 }, { "h7", 0 }, { "h8", 0 }, { "h9", 0 },
             { "tone", 20000 }, { "auto", 0 }, { "mix", 1 }, { "out", 0 }, { "listen", 0 }, { "lsh", 0 }, { "lrate", 1 }, { "lsync", 0 }, { "ld", 0 }, { "lf", 0 }, { "lb", 0 }, { "lm", 0 },
             { "eat", 5 }, { "erl", 120 }, { "ed", 0 }, { "ef", 0 }, { "eb", 0 }, { "em", 0 }, { "bpm", 140 } },
        kh { { "key", 4 }, { "scale", 0 }, { "snap", 1 }, { "cut", 150 }, { "mix", 1 }, { "out", 0 }, { "N", 1024 }, { "nc", 0 } },
        clp { { "drive", 10 }, { "ceil", -1 }, { "soft", 0.25f }, { "mix", 1 }, { "mode", 0 }, { "sym", 0 }, { "os", 1 }, { "dc", 0 }, { "out", 0 } },
        img { { "w1", 0 }, { "w2", 0 }, { "w3", 0 }, { "w4", 0 }, { "x1", 120 }, { "x2", 1000 }, { "x3", 5000 }, { "st", 0 }, { "out", 0 } },
        rum { { "amount", 0.6f }, { "decay", 1.4f }, { "tune", 55 }, { "res", 6 }, { "tone", 170 }, { "lc", 30 }, { "drive", 9 }, { "thr", -30 }, { "rel", 150 } };
    switch (t)
    {
        case FxType::Eq: return eq; case FxType::Comp: return comp; case FxType::Delay: return delay; case FxType::Limiter: return lim;
        case FxType::Filter: return filt; case FxType::Reverb: return rev; case FxType::Chorus: return cho; case FxType::Phaser: return pha;
        case FxType::Trem: return tre; case FxType::Dist: return dis; case FxType::Ott: return ott; case FxType::Ladder: return lad; case FxType::HarmDist: return hd; case FxType::Clip: return clp; case FxType::Imager: return img; case FxType::Rumble: return rum; case FxType::KeyHarm: return kh; default: return none;   // ProEq has no named parameters: its bands are filled from the page's band list
    }
}

inline FxType fxTypeFromName (const std::string& n)
{
    static const struct { const char* n; FxType t; } m[] = { { "eq", FxType::Eq }, { "comp", FxType::Comp }, { "delay", FxType::Delay }, { "limiter", FxType::Limiter }, { "filter", FxType::Filter },
        { "reverb", FxType::Reverb }, { "chorus", FxType::Chorus }, { "phaser", FxType::Phaser }, { "trem", FxType::Trem }, { "dist", FxType::Dist }, { "ott", FxType::Ott }, { "ladder", FxType::Ladder }, { "hdist", FxType::HarmDist }, { "rumble", FxType::Rumble }, { "proq", FxType::ProEq }, { "keyharm", FxType::KeyHarm }, { "clip", FxType::Clip }, { "imager", FxType::Imager }, { "vst", FxType::Plugin } };
    for (auto& e : m) if (n == e.n) return e.t;
    return FxType::None;
}

// the effect names the engine can run (sent to the page in the hello message, so the page keeps tracks with other effects in its own audio)
inline const std::vector<std::string>& fxSupported()
{
    static const std::vector<std::string> v = { "eq", "comp", "delay", "limiter", "filter", "reverb", "chorus", "phaser", "trem", "dist", "ott", "ladder", "hdist", "rumble", "proq", "keyharm", "clip", "imager" };
    return v;
}

struct FxSpec
{
    FxType type = FxType::None; bool on = true;
    int keyTrack = 0;                 // external sidechain: id of the track whose signal the compressor listens to (0 = its own input)
    std::array<float, 64> v {};
    std::string plug, plugState, plugKey;   // a plug-in from another maker (type "vst"): its identifier from the scan and the state the page keeps for it (base64)
    void init (FxType t) { type = t; v.fill (0.0f); const auto& d = fxDefs (t); for (size_t i = 0; i < d.size() && i < v.size(); ++i) v[i] = d[i].def; }
    bool setNum (const std::string& key, double x) { const auto& d = fxDefs (type); for (size_t i = 0; i < d.size(); ++i) if (key == d[i].k) { v[i] = (float) x; return true; } return false; }
    // text options (same order as the page): filter mode, compressor style and auto gain
    bool setStr (const std::string& key, const std::string& s)
    {
        if (type == FxType::Filter && key == "mode") { v[0] = s == "highpass" ? 1.0f : s == "bandpass" ? 2.0f : 0.0f; return true; }
        if (type == FxType::Comp && key == "style") { static const char* o[] = { "clean", "classic", "opto", "vocal", "mastering", "bus", "punch", "pumping" }; for (int i = 0; i < 8; ++i) if (s == o[i]) { v[10] = (float) i; return true; } return false; }
        if (type == FxType::Ladder && key == "mode") { static const char* o[] = { "LP 24 (Moog)", "LP 18 (Acid)", "LP 12", "BP", "HP 24" }; for (int i = 0; i < 5; ++i) if (s == o[i]) { v[0] = (float) i; return true; } return false; }
        if (type == FxType::HarmDist)
        {
            static const std::vector<const char*> band { "Full range", "Band", "Low shelf", "High shelf" }, mode { "Soft", "Tube", "Hard clip", "Fold", "Diode", "Fuzz", "Rectify", "Bit" }, onOff { "On", "Off" }, listen { "Off", "Band only" },
                lsh { "Sine", "Triangle", "Saw", "Square", "Random" }, lsync { "Free (Hz)", "1 bar", "1/2", "1/4", "1/8", "1/16" };
            static const float beats[] = { 0, 4, 2, 1, 0.5f, 0.25f };
            const std::vector<const char*>* o = key == "band" ? &band : key == "mode" ? &mode : key == "auto" ? &onOff : key == "listen" ? &listen : key == "lsh" ? &lsh : key == "lsync" ? &lsync : nullptr;
            if (o == nullptr) return false;
            for (size_t i = 0; i < o->size(); ++i) if (s == (*o)[i]) return setNum (key, key == "lsync" ? (double) beats[i] : (double) i);
            return false;
        }
        if (type == FxType::KeyHarm)
        {   // key and scale as the page names them; Quality: "Fast (≈21 ms)" = 1024-point frames, "High (≈43 ms)" = 2048
            static const char* keys[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            static const char* scales[] = { "Minor pentatonic", "Major pentatonic", "Natural minor", "Major", "Phrygian", "Phrygian dominant", "Harmonic minor", "Dorian", "Blues", "Whole tone", "Root + fifth", "Chromatic", "Custom" };
            if (key == "key") { for (int i = 0; i < 12; ++i) if (s == keys[i]) { v[0] = (float) i; return true; } return false; }
            if (key == "scale") { for (int i = 0; i < 13; ++i) if (s == scales[i]) { v[1] = (float) i; return true; } return false; }
            if (key == "q") { v[6] = s.rfind ("High", 0) == 0 ? 2048.0f : 1024.0f; return true; }
            return false;
        }
        if (type == FxType::Clip)
        {
            static const char* mo[] = { "classic", "hard", "soft", "cubic" };
            if (key == "mode") { for (int i = 0; i < 4; ++i) if (s == mo[i]) { v[4] = (float) i; return true; } return false; }
            if (key == "os") { v[6] = s == "4x" ? 1.0f : 0.0f; return true; }
            if (key == "dc") { v[7] = s == "on" ? 1.0f : 0.0f; return true; }
            return false;
        }
        if (type == FxType::Plugin) { if (key == "plug") { plug = s; return true; } if (key == "state") { plugState = s; return true; } if (key == "key") { plugKey = s; return true; } return false; }
        if (type == FxType::Comp && key == "auto") { v[11] = s == "on" ? 1.0f : 0.0f; return true; }
        return false;
    }
};

inline double dbToLin (double d) { return std::pow (10.0, d / 20.0); }
// Web Audio low-pass / high-pass take Q in dB and use Q = 10^(dB/20) as the plain biquad Q (the spec's formula; checked sample by sample against Chromium's filters, negative values included)
inline double qLpWeb (double db) { return std::max (0.05, std::pow (10.0, db / 20.0)); }

struct Biquad
{
    enum Kind { LP, HP, BP, Peak, LowShelf, HighShelf, Notch, AP };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] { 0, 0 }, z2[2] { 0, 0 };
    void set (Kind k, double sr, double f, double q, double gdb = 0)
    {
        f = std::clamp (f, 10.0, sr * 0.49); q = std::max (0.05, q);
        const double w = 2.0 * kPiD * f / sr, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q), A = std::pow (10.0, gdb / 40.0);
        double B0 = 1, B1 = 0, B2 = 0, A0 = 1, A1 = 0, A2 = 0;
        switch (k)
        {
            case LP: B0 = (1 - c) / 2; B1 = 1 - c; B2 = B0; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;
            case HP: B0 = (1 + c) / 2; B1 = -(1 + c); B2 = B0; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;
            case BP: B0 = al; B1 = 0; B2 = -al; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;
            case Notch: B0 = 1; B1 = -2 * c; B2 = 1; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;
            case AP: B0 = 1 - al; B1 = -2 * c; B2 = 1 + al; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;
            case Peak: B0 = 1 + al * A; B1 = -2 * c; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * c; A2 = 1 - al / A; break;
            case LowShelf: { const double t = 2 * std::sqrt (A) * al;
                B0 = A * ((A + 1) - (A - 1) * c + t); B1 = 2 * A * ((A - 1) - (A + 1) * c); B2 = A * ((A + 1) - (A - 1) * c - t);
                A0 = (A + 1) + (A - 1) * c + t; A1 = -2 * ((A - 1) + (A + 1) * c); A2 = (A + 1) + (A - 1) * c - t; break; }
            case HighShelf: { const double t = 2 * std::sqrt (A) * al;
                B0 = A * ((A + 1) + (A - 1) * c + t); B1 = -2 * A * ((A - 1) + (A + 1) * c); B2 = A * ((A + 1) + (A - 1) * c - t);
                A0 = (A + 1) - (A - 1) * c + t; A1 = 2 * ((A - 1) - (A + 1) * c); A2 = (A + 1) - (A - 1) * c - t; break; }
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    inline double run (int ch, double x) { const double y = b0 * x + z1[ch]; z1[ch] = b1 * x - a1 * y + z2[ch]; z2[ch] = b2 * x - a2 * y; return y; }
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
};

// Live view of an effect for the page's windows (the Imager's vectorscope, the Clipper's level display): the last samples going in and coming out of one
// effect, kept only while the page has asked for them. Written by the audio thread, read by the host thread; a torn read only shows as a stray dot.
struct ProbeRing
{
    static constexpr int N = 2048, M = N - 1;
    std::atomic<bool> on { false }; std::atomic<int> w { 0 };
    std::vector<float> d, tin;
    ProbeRing() { d.assign ((size_t) N * 4, 0.0f); tin.assign (8192, 0.0f); }
    void begin (const float* l, const float* r, int n) { if ((int) tin.size() < n * 2) tin.assign ((size_t) n * 2, 0.0f); std::memcpy (tin.data(), l, sizeof (float) * (size_t) n); std::memcpy (tin.data() + n, r, sizeof (float) * (size_t) n); }
    void end (const float* l, const float* r, int n)
    {
        const int w0 = w.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { const size_t k = (size_t) ((w0 + i) & M); d[k] = tin[(size_t) i]; d[N + k] = tin[(size_t) (n + i)]; d[2 * N + k] = l[i]; d[3 * N + k] = r[i]; }
        w.store ((w0 + n) & M, std::memory_order_release);
    }
    // the last n samples (n <= N) as inL, inR, outL, outR one after the other; also the peaks of the input and of the output
    void read (std::vector<float>& out, int n, float& inPeak, float& outPeak) const
    {
        n = std::min (n, N); out.assign ((size_t) n * 4, 0.0f); const int w1 = w.load (std::memory_order_acquire); inPeak = outPeak = 0;
        for (int c = 0; c < 4; ++c) for (int i = 0; i < n; ++i)
        {
            const float v = d[(size_t) c * N + (size_t) ((w1 - n + i + N) & M)]; out[(size_t) c * n + (size_t) i] = v;
            if (c < 2) inPeak = std::max (inPeak, std::fabs (v)); else outPeak = std::max (outPeak, std::fabs (v));
        }
    }
};

class Fx
{
public:
    virtual ~Fx() = default;
    virtual ProbeRing* probe() { return nullptr; }          // effects the page can watch live return their ring
    virtual void prepare (double sampleRate) { sr = sampleRate; }
    virtual void process (float* L, float* R, int n, const FxSpec& p) = 0;
    // same as process(), with a key signal (another track's sound) for effects that can listen to one; the others ignore it
    virtual void processKey (float* L, float* R, const float* kL, const float* kR, int n, const FxSpec& p) { (void) kL; (void) kR; process (L, R, n, p); }
    virtual int latency() const { return 0; }
    // called on the control thread when the effect is created for a project, so anything heavy (an impulse response) is ready before the first block
    virtual void warm (const FxSpec& p) { (void) p; }
protected:
    double sr = 48000;
    // true when the parameters differ from the last call (so coefficients are recomputed only when needed)
    bool changed (const FxSpec& p) { if (haveLast && p.v == last) return false; last = p.v; haveLast = true; return true; }
private:
    std::array<float, 64> last {}; bool haveLast = false;
};

// ---- channel EQ: low shelf, two bells, high shelf --------------------------------------------------------------------
class EqFx : public Fx
{
public:
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        if (changed (p))
        {
            b[0].set (Biquad::LowShelf, sr, p.v[0], 0.7071, p.v[1]); b[1].set (Biquad::Peak, sr, p.v[2], p.v[4], p.v[3]);
            b[2].set (Biquad::Peak, sr, p.v[5], p.v[7], p.v[6]); b[3].set (Biquad::HighShelf, sr, p.v[8], 0.7071, p.v[9]);
        }
        for (int i = 0; i < n; ++i)
        {
            double l = L[i], r = R[i];
            for (auto& q : b) { l = q.run (0, l); r = q.run (1, r); }
            L[i] = (float) l; R[i] = (float) r;
        }
    }
private:
    Biquad b[4];
};

// ---- compressor: soft knee, attack / release / hold, range, side-chain low cut, parallel mix, auto gain ---------------
class CompFx : public Fx
{
public:
    void process (float* L, float* R, int n, const FxSpec& p) override { processKey (L, R, nullptr, nullptr, n, p); }
    void processKey (float* L, float* R, const float* kL, const float* kR, int n, const FxSpec& p) override
    {
        const double thr = p.v[0], ratio = std::max (1.0f, p.v[1]), knee = p.v[2], range = p.v[3], hold = p.v[6] * 0.001 * sr, mix = p.v[9];
        const double att = std::exp (-1.0 / std::max (1.0, p.v[4] * 0.001 * sr)), rel = std::exp (-1.0 / std::max (1.0, p.v[5] * 0.001 * sr));
        const double makeup = p.v[8] + (p.v[11] > 0.5f ? -thr * (1.0 - 1.0 / ratio) * 0.5 : 0.0);
        if (changed (p)) { hp.set (Biquad::HP, sr, p.v[7], 0.7071); }
        const double slope = 1.0 / ratio - 1.0;
        for (int i = 0; i < n; ++i)
        {
            const double dl = L[i], dr = R[i];
            const double sl = hp.run (0, kL ? kL[i] : dl), sr_ = hp.run (1, kR ? kR[i] : dr);
            const double lev = 20.0 * std::log10 (std::max (1e-9, std::max (std::fabs (sl), std::fabs (sr_))));
            const double over = lev - thr;
            double gr = 0;
            if (2.0 * over > knee) gr = slope * over;
            else if (2.0 * over > -knee && knee > 0) { const double x = over + knee / 2; gr = slope * x * x / (2.0 * knee); }
            gr = std::max (gr, -range);
            if (gr < env) { env = att * env + (1 - att) * gr; holdLeft = (int) hold; }
            else if (holdLeft > 0) --holdLeft;
            else env = rel * env + (1 - rel) * gr;
            const double g = dbToLin (env + makeup);
            L[i] = (float) (dl * (1 - mix) + dl * g * mix); R[i] = (float) (dr * (1 - mix) + dr * g * mix);
        }
        grDb = env;
    }
    double grDb = 0;
private:
    Biquad hp; double env = 0; int holdLeft = 0;
};

// ---- limiter: look-ahead peak limiter with a hard safety clip at the ceiling -------------------------------------------
class LimiterFx : public Fx
{
public:
    void prepare (double s) override { sr = s; la = std::max (16, (int) std::lround (sr * 0.0015)); dl.assign ((size_t) la, 0.0f); dr.assign ((size_t) la, 0.0f); gw.assign ((size_t) la, 1.0); gb.assign ((size_t) la, 1.0); wi = 0; sum = (double) la; rg = 1.0; }
    int latency() const override { return la; }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const double in = dbToLin (p.v[0]), ceil = dbToLin (p.v[1]), rc = std::exp (-1.0 / std::max (1.0, p.v[2] * 0.001 * sr));
        for (int i = 0; i < n; ++i)
        {
            const double l = L[i] * in, r = R[i] * in;
            const double pk = std::max (std::fabs (l), std::fabs (r));
            const double need = pk > ceil ? ceil / pk : 1.0;
            gw[(size_t) wi] = need;
            double mn = 1.0; for (int k = 0; k < la; ++k) mn = std::min (mn, gw[(size_t) k]);
            sum += mn - gb[(size_t) wi]; gb[(size_t) wi] = mn;
            const double boxed = sum / la;
            rg = boxed < rg ? boxed : rc * rg + (1 - rc) * boxed;
            const double g = std::min (rg, boxed);
            const double ol = dl[(size_t) wi] * g, orr = dr[(size_t) wi] * g;
            dl[(size_t) wi] = (float) l; dr[(size_t) wi] = (float) r;
            wi = (wi + 1) % la;
            L[i] = (float) std::clamp (ol, -ceil, ceil); R[i] = (float) std::clamp (orr, -ceil, ceil);
        }
    }
private:
    int la = 72, wi = 0; std::vector<float> dl, dr; std::vector<double> gw, gb; double sum = 72, rg = 1;
};

// ---- stereo echo with a tone filter in the feedback loop ----------------------------------------------------------------
class DelayFx : public Fx
{
public:
    void prepare (double s) override { sr = s; buf[0].assign ((size_t) (sr * 1.2) + 4, 0.0f); buf[1] = buf[0]; w = 0; }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const double fb = std::min (0.95f, p.v[1]), mix = p.v[2], a = 1.0 - std::exp (-2.0 * kPiD * std::clamp ((double) p.v[3], 100.0, 20000.0) / sr);
        const size_t sz = buf[0].size();
        for (int i = 0; i < n; ++i)
        {
            tCur += (p.v[0] * 0.001 * sr - tCur) * 0.0005;                  // time changes glide instead of clicking
            double rp = (double) w - tCur; while (rp < 0) rp += (double) sz;
            const size_t i0 = (size_t) rp % sz, i1 = (i0 + 1) % sz; const double fr = rp - std::floor (rp);
            const double dL = buf[0][i0] * (1 - fr) + buf[0][i1] * fr, dR = buf[1][i0] * (1 - fr) + buf[1][i1] * fr;
            lpL += (dL - lpL) * a; lpR += (dR - lpR) * a;
            buf[0][w] = (float) (L[i] + lpL * fb); buf[1][w] = (float) (R[i] + lpR * fb);
            w = (w + 1) % sz;
            L[i] = (float) (L[i] * (1 - mix * 0.5) + dL * mix); R[i] = (float) (R[i] * (1 - mix * 0.5) + dR * mix);
        }
    }
private:
    std::vector<float> buf[2]; size_t w = 0; double tCur = 18000, lpL = 0, lpR = 0;
};

// ---- filter: low-pass / high-pass / band-pass ----------------------------------------------------------------------------
class FilterFx : public Fx
{
public:
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        if (changed (p)) f.set (p.v[0] > 1.5f ? Biquad::BP : p.v[0] > 0.5f ? Biquad::HP : Biquad::LP, sr, p.v[1], p.v[2]);
        for (int i = 0; i < n; ++i) { L[i] = (float) f.run (0, L[i]); R[i] = (float) f.run (1, R[i]); }
    }
private:
    Biquad f;
};

// ---- reverb: pre-delay, two diffusers, four-line feedback delay network with damping ---------------------------------------
class ReverbFx : public Fx
{
public:
    void prepare (double s) override
    {
        sr = s; static const double ms[4] = { 29.7, 37.1, 41.1, 43.7 };
        for (int i = 0; i < 4; ++i) { len[i] = (size_t) std::lround (ms[i] * 0.001 * sr); line[i].assign (len[i] + 1, 0.0f); wp[i] = 0; lp[i] = 0; }
        static const double ap[2] = { 5.0, 1.7 };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 2; ++k) { const size_t m = (size_t) std::lround (ap[k] * 0.001 * sr * (c ? 1.13 : 1.0)); apBuf[c][k].assign (m + 1, 0.0f); apLen[c][k] = m; apW[c][k] = 0; }
        pre[0].assign ((size_t) (sr * 0.2) + 2, 0.0f); pre[1] = pre[0]; pw = 0;
    }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const double rt = std::max (0.2f, p.v[0]), mix = p.v[3], dmp = 1.0 - std::exp (-2.0 * kPiD * std::clamp ((double) p.v[2], 500.0, 20000.0) / sr);
        const size_t pd = std::min (pre[0].size() - 1, (size_t) std::lround (p.v[1] * 0.001 * sr));
        double g[4]; for (int i = 0; i < 4; ++i) g[i] = std::pow (10.0, -3.0 * (double) len[i] / (rt * sr));
        for (int i = 0; i < n; ++i)
        {
            pre[0][pw] = L[i]; pre[1][pw] = R[i];
            const size_t rp = (pw + pre[0].size() - pd) % pre[0].size();
            double in[2] = { pre[0][rp], pre[1][rp] };
            for (int c = 0; c < 2; ++c) for (int k = 0; k < 2; ++k)       // Schroeder all-pass diffusers
            {
                auto& b = apBuf[c][k]; const size_t w = apW[c][k]; const double d = b[w], y = -in[c] * 0.6 + d; b[w] = (float) (in[c] + d * 0.6); in[c] = y;
                apW[c][k] = (w + 1) % b.size();
            }
            pw = (pw + 1) % pre[0].size();
            double o[4]; for (int k = 0; k < 4; ++k) o[k] = line[k][wp[k]];
            double m[4] = { (o[0] + o[1] + o[2] + o[3]) * 0.5, (o[0] - o[1] + o[2] - o[3]) * 0.5, (o[0] + o[1] - o[2] - o[3]) * 0.5, (o[0] - o[1] - o[2] + o[3]) * 0.5 };
            for (int k = 0; k < 4; ++k)
            {
                lp[k] += (m[k] * g[k] - lp[k]) * dmp;
                line[k][wp[k]] = (float) (lp[k] + in[k < 2 ? 0 : 1] * 0.5);
                wp[k] = (wp[k] + 1) % line[k].size();
            }
            const double wl = (o[0] - o[1] + o[2] * 0.7 - o[3] * 0.7) * 0.6, wr = (o[1] - o[0] + o[3] * 0.7 - o[2] * 0.7) * 0.6;
            L[i] = (float) (L[i] * (1 - mix) + wl * mix); R[i] = (float) (R[i] * (1 - mix) + wr * mix);
        }
    }
private:
    size_t len[4] {}; std::vector<float> line[4]; size_t wp[4] {}; double lp[4] {};
    std::vector<float> apBuf[2][2]; size_t apLen[2][2] {}, apW[2][2] {}; std::vector<float> pre[2]; size_t pw = 0;
};

// ---- chorus and phaser and tremolo ---------------------------------------------------------------------------------------------
class ChorusFx : public Fx
{
public:
    void prepare (double s) override { sr = s; for (auto& b : buf) b.assign ((size_t) (sr * 0.06) + 4, 0.0f); w = 0; }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const double inc = 2.0 * kPiD * p.v[0] / sr, depth = p.v[1] * 0.006 * sr, base = 0.014 * sr, mix = p.v[2]; const size_t sz = buf[0].size();
        for (int i = 0; i < n; ++i)
        {
            buf[0][w] = L[i]; buf[1][w] = R[i];
            double wet[2];
            for (int c = 0; c < 2; ++c)
            {
                const double d = base + depth * std::sin (ph + c * 1.5708), rp = (double) w + (double) sz - d; const size_t i0 = (size_t) rp % sz, i1 = (i0 + 1) % sz; const double f = rp - std::floor (rp);
                wet[c] = buf[c][i0] * (1 - f) + buf[c][i1] * f;
            }
            w = (w + 1) % sz; ph += inc; if (ph > 2 * kPiD) ph -= 2 * kPiD;
            L[i] = (float) (L[i] * (1 - mix * 0.5) + wet[0] * mix); R[i] = (float) (R[i] * (1 - mix * 0.5) + wet[1] * mix);
        }
    }
private:
    std::vector<float> buf[2]; size_t w = 0; double ph = 0;
};

class PhaserFx : public Fx
{
public:
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const double inc = 2.0 * kPiD * p.v[0] / sr, depth = p.v[1], mix = p.v[2];
        for (int i = 0; i < n; ++i)
        {
            const double f = 300.0 * std::pow (2.0 / 0.3 * 8.0, 0.5 * (1.0 + std::sin (ph)) * depth) * 0.5 + 100.0, k = std::tan (kPiD * std::min (f, sr * 0.45) / sr), a = (1 - k) / (1 + k);
            ph += inc; if (ph > 2 * kPiD) ph -= 2 * kPiD;
            float* io[2] = { L, R };
            for (int c = 0; c < 2; ++c)
            {
                double x = io[c][i] + fbv[c] * 0.4, y = x;
                for (int s = 0; s < 4; ++s) { const double o = -a * y + z[c][s]; z[c][s] = a * o + y; y = o; }
                fbv[c] = y; io[c][i] = (float) (io[c][i] * (1 - mix * 0.5) + y * mix * 0.7);
            }
        }
    }
private:
    double ph = 0, z[2][4] {}, fbv[2] {};
};

class TremFx : public Fx
{
public:
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const double inc = 2.0 * kPiD * p.v[0] / sr, d = p.v[1];
        for (int i = 0; i < n; ++i) { const double g = 1.0 - d * 0.5 * (1.0 + std::sin (ph)); ph += inc; if (ph > 2 * kPiD) ph -= 2 * kPiD; L[i] = (float) (L[i] * g); R[i] = (float) (R[i] * g); }
    }
private:
    double ph = 0;
};

class DistFx : public Fx
{
public:
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        if (changed (p)) lp.set (Biquad::LP, sr, p.v[1], 0.7071);
        const double dr = dbToLin (p.v[0]), mix = p.v[2], comp = 1.0 / std::sqrt (std::max (1.0, dr));
        for (int i = 0; i < n; ++i)
        {
            const double l = lp.run (0, std::tanh (L[i] * dr) * comp), r = lp.run (1, std::tanh (R[i] * dr) * comp);
            L[i] = (float) (L[i] * (1 - mix) + l * mix); R[i] = (float) (R[i] * (1 - mix) + r * mix);
        }
    }
private:
    Biquad lp;
};


// ---- OTT: three-band upward and downward compressor (same maths as the page's ls-ott worklet) ----------------------------
// Splits at 88 Hz and 2.5 kHz (4th-order Linkwitz-Riley, the bands add up to the input), then in every band lifts what is quiet and pulls down what is loud.
class OttFx : public Fx
{
public:
    void prepare (double s) override { Fx::prepare (s); x1 = mk (88.0); x2 = mk (2500.0); std::memset (st, 0, sizeof st); env[0] = env[1] = env[2] = 0; }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        static const double TH[3][2] = { { -18, -36 }, { -20, -38 }, { -24, -42 } }, TF[3] = { 1.6, 1.0, 0.6 };
        const double depth = p.v[0], upA = depth * p.v[2], dnA = depth * p.v[3], sD = dnA * 0.85, sU = upA * 0.8, maxUp = upA * 24.0;
        const double ta = 0.0005 + p.v[1] * 0.03, tr = 0.03 + p.v[1] * 0.4;
        double ca[3], cr[3];
        for (int b = 0; b < 3; ++b) { ca[b] = std::exp (-1.0 / (ta * TF[b] * sr)); cr[b] = std::exp (-1.0 / (tr * TF[b] * sr)); }
        const double gn[3] = { dbToLin (p.v[4]), dbToLin (p.v[5]), dbToLin (p.v[6]) }, ig = dbToLin (p.v[7]), og = dbToLin (p.v[8]), mix = p.v[9];
        double bl[3], br[3];
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                const double x = (c ? R[i] : L[i]) * ig; double* s = st[c];
                const double lo = lp (x1, x, s, 0), rest = x - lo, mi = lp (x2, rest, s, 4), hi = rest - mi;
                double* o = c ? br : bl; o[0] = lo; o[1] = mi; o[2] = hi;
            }
            double g[3];
            for (int b = 0; b < 3; ++b)
            {
                const double pw = (bl[b] * bl[b] + br[b] * br[b]) * 0.5; double e = env[b];
                e = pw > e ? pw + (e - pw) * ca[b] : pw + (e - pw) * cr[b]; env[b] = e;
                const double lv = 10.0 * std::log10 (e + 1e-12); double gd = 0;
                if (lv > TH[b][0]) gd = -(lv - TH[b][0]) * sD;
                else if (lv < TH[b][1]) { gd = std::min (maxUp, (TH[b][1] - lv) * sU); gd *= std::max (0.0, std::min (1.0, (lv + 80.0) / 10.0)); }
                g[b] = std::exp (gd * 0.11512925464970229) * gn[b];
            }
            const double wl = (bl[0] * g[0] + bl[1] * g[1] + bl[2] * g[2]) * og, wr = (br[0] * g[0] + br[1] * g[1] + br[2] * g[2]) * og;
            L[i] = (float) std::clamp (L[i] * (1.0 - mix) + wl * mix, -4.0, 4.0);
            R[i] = (float) std::clamp (R[i] * (1.0 - mix) + wr * mix, -4.0, 4.0);
        }
    }
private:
    struct X { double b0, b1, b2, a1, a2; };
    X mk (double f) const { const double w = std::tan (kPiD * std::min (f, sr * 0.45) / sr), k = 1.41421356237309505, nn = 1.0 / (1.0 + k * w + w * w); return { w * w * nn, 2 * w * w * nn, w * w * nn, 2 * (w * w - 1) * nn, (1 - k * w + w * w) * nn }; }
    static double lp (const X& c, double x, double* s, int o)
    {
        const double y = c.b0 * x + s[o]; s[o] = c.b1 * x - c.a1 * y + s[o + 1]; s[o + 1] = c.b2 * x - c.a2 * y;
        const double y2 = c.b0 * y + s[o + 2]; s[o + 2] = c.b1 * y - c.a1 * y2 + s[o + 3]; s[o + 3] = c.b2 * y - c.a2 * y2; return y2;
    }
    X x1 {}, x2 {}; double st[2][8] {}; double env[3] {};
};

// ---- Moog ladder filter (same maths as the page's ls-ladder worklet): four one-pole stages with tanh-like saturation and global feedback, 2x oversampled ---
class LadderFx : public Fx
{
public:
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const double mode = p.v[0], cutHz = p.v[1], res = p.v[2], dr = dbToLin (p.v[3]), envAmt = p.v[4], lfoR = p.v[5], lfoD = p.v[6], mix = p.v[7];
        double e = env; const double ea = std::exp (-1.0 / (0.003 * sr)), er = std::exp (-1.0 / (0.12 * sr));
        for (int i = 0; i < n; ++i) { const double a = std::max (std::fabs ((double) L[i]), std::fabs ((double) R[i])); e = a > e ? a + (e - a) * ea : a + (e - a) * er; }
        env = e; ph += lfoR * n / sr; ph -= std::floor (ph);
        const double oct = envAmt * std::min (1.0, e * 2.5) * 4.0 + std::sin (2.0 * kPiD * ph) * lfoD * 2.0;
        const double cut = std::min (std::min (18000.0, 0.45 * sr), std::max (20.0, cutHz * std::pow (2.0, oct)));
        const double g1 = std::min (0.92, 1.0 - std::exp (-2.0 * kPiD * cut / (2.0 * sr)));
        if (g0 < 0) g0 = g1;
        const double ga = g0; g0 = g1;
        const int md = (int) mode;
        const double k = (md == 1 ? 3.7 : 4.1) * res, mk = md >= 3 ? 1.0 : 1.0 + res * (md == 1 ? 0.55 : 0.4), norm = 1.0 / std::max (1.0, dr * 0.6);
        for (int c = 0; c < 2; ++c)
        {
            float* x = c ? R : L; double* S = s[c];
            double s0 = S[0], s1 = S[1], s2 = S[2], s3 = S[3], xp = xpv[c];
            double t0 = sat (s0), t1 = sat (s1), t2 = sat (s2), t3 = sat (s3);
            for (int i = 0; i < n; ++i)
            {
                const double g = ga + (g1 - ga) * (i + 1) / n, xin = (double) x[i] * dr;
                for (int q = 0; q < 2; ++q)
                {
                    const double xi = q ? xin : (xin + xp) * 0.5, u = sat ((md == 1 ? xi * 1.1 : xi) - k * s3);
                    s0 += g * (u - t0); t0 = sat (s0); s1 += g * (t0 - t1); t1 = sat (s1); s2 += g * (t1 - t2); t2 = sat (s2); s3 += g * (t2 - t3); t3 = sat (s3);
                }
                xp = xin;
                double w;
                switch (md) { case 0: w = s3; break; case 1: w = s2 + (s3 - s2) * 0.4; break; case 2: w = s1; break; case 3: w = 1.2 * (s1 - s3); break; default: w = xin - 4 * s0 + 6 * s1 - 4 * s2 + s3; }
                x[i] = (float) (x[i] * (1.0 - mix) + w * mk * mix * norm);
            }
            S[0] = std::fabs (s0) < 1e-15 ? 0 : s0; S[1] = std::fabs (s1) < 1e-15 ? 0 : s1; S[2] = std::fabs (s2) < 1e-15 ? 0 : s2; S[3] = std::fabs (s3) < 1e-15 ? 0 : s3; xpv[c] = xp;
        }
    }
private:
    static double sat (double x) { x = x < -3 ? -3 : x > 3 ? 3 : x; return x * (27 + x * x) / (27 + 9 * x * x); }
    double s[2][4] {}; double xpv[2] {}; double env = 0, ph = 0, g0 = -1;
};

// ---- Harmonic Distortion (same maths as the page's ls-dist worklet) --------------------------------------------------------------------------
// The chosen band (or everything below / above a frequency) is split off, distorted with 4x oversampling and put back next to the untouched rest.
// Eight shaper characters, a Chebyshev harmonic section (H2..H9), an LFO and an envelope follower that move drive, frequency, bias and mix.
class HarmDistFx : public Fx
{
public:
    HarmDistFx() { initTables(); for (int c = 0; c < 2; ++c) reset (ch[c]); }
    int latency() const override { return kLat; }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const int band = (int) p.v[0], mode = (int) p.v[3], listen = (int) p.v[18], autoLv = (int) p.v[15];
        double H[8]; bool hAny = false; for (int i = 0; i < 8; ++i) { H[i] = p.v[6 + i]; hAny = hAny || H[i] > 0; }
        const double freqP = p.v[1], qP = p.v[2], driveP = p.v[4], biasP = p.v[5], toneP = p.v[14], mixP = p.v[16], outP = p.v[17], lrate = p.v[20], lsync = p.v[21];
        const double ld = p.v[22], lf = p.v[23], lb = p.v[24], lm = p.v[25], eat = p.v[26], erl = p.v[27], ed = p.v[28], ef = p.v[29], eb = p.v[30], em = p.v[31], bpm = p.v[32];
        constexpr int SUB = 32;
        for (int s0 = 0; s0 < n; s0 += SUB)
        {
            const int m = std::min (SUB, n - s0); const double dt = m / sr;
            // modulation sources
            double lv; const int ls = (int) p.v[19]; const double rate = lsync > 0 ? (bpm / 60.0) / lsync : lrate;
            if (lsync > 0) { lph = std::fmod (std::fmod (clock * rate, 1.0) + 1.0, 1.0); }
            else { lph += rate * dt; if (lph >= 1) { lph -= std::floor (lph); lh = rnd(); } }
            const double ph = lph;
            switch (ls) { case 0: lv = std::sin (6.283185307179586 * ph); break; case 1: lv = ph < .25 ? 4 * ph : ph < .75 ? 2 - 4 * ph : 4 * ph - 4; break; case 2: lv = 2 * ph - 1; break; case 3: lv = ph < .5 ? 1 : -1; break; default: lv = lh; }
            const double ev = clampd ((20 * std::log10 (env + 1e-6) + 50) / 50, 0, 1);
            const double dMod = lv * ld + ev * ed, fMod = lv * lf + ev * ef, bMod = lv * lb + ev * eb, mMod = lv * lm + ev * em;
            const double driveDb = clampd (driveP + dMod * 24, 0, 66), g1 = std::pow (10.0, driveDb / 20), bias = clampd (biasP + bMod, -1, 1), mix = clampd (mixP + mMod, 0, 1);
            const double g0 = curDrive < 0 ? g1 : curDrive, mx0 = curMix < -0.5 ? mix : curMix; curDrive = g1; curMix = mix;
            const double fr = clampd (freqP * std::pow (2.0, fMod * 3), 30, std::min (18000.0, .45 * sr));
            const double ww = std::tan (kPiD * fr / sr), kk = band == 1 ? 1 / clampd (qP, .2, 12) : 1.414, a1 = 1 / (1 + ww * (ww + kk)), a2 = ww * a1, a3 = ww * a2;
            const double og = std::pow (10.0, outP / 20), tOnF = toneP, tOn = tOnF < 19000, tco = 1 - std::exp (-6.283185307179586 * std::min (tOnF, .45 * sr) / sr), dcc = 6.283185307179586 * 3 / sr;
            const double eca = 1 - std::exp (-1 / (sr * std::max (.0001, eat / 1000))), ecr = 1 - std::exp (-1 / (sr * std::max (.001, erl / 1000))), ag = 1 - std::exp (-1 / (sr * .12));
            for (int c = 0; c < 2; ++c)
            {
                Chan& st = ch[c]; float* dst = c ? R : L; double A = st.a, B = st.b;
                for (int i = 0; i < m; ++i)
                {
                    const double x = dst[s0 + i], f = (double) i / m, g = g0 + (g1 - g0) * f, mx = mx0 + (mix - mx0) * f;
                    double b;
                    if (band == 0) b = x;
                    else { const double v3 = x - B, v1 = a1 * A + a2 * v3, v2 = B + a2 * A + a3 * v3; A = 2 * v1 - A; B = 2 * v2 - B; b = band == 1 ? kk * v1 : band == 2 ? v2 : x - kk * v1 - v2; }
                    const double u = b * g + bias; double y = 0;
                    st.u1.push (u);
                    for (int j = 0; j < 2; ++j)
                    {
                        st.u2.push (j ? st.u1.o1 : st.u1.o0);
                        for (int q = 0; q < 2; ++q)
                        {
                            const double z = q ? st.u2.o1 : st.u2.o0;
                            double w = shape (mode, z);
                            if (hAny)
                            {
                                const double sx = w < -1 ? -1 : w > 1 ? 1 : w; double t0 = 1, t1 = sx, acc = 0;
                                for (int nn = 2; nn <= 9; ++nn) { const double t2 = 2 * sx * t1 - t0; t0 = t1; t1 = t2; const double hh = H[nn - 2]; if (hh > 0) acc += hh * (t2 - (nn % 2 ? 0 : (nn % 4 == 0 ? 1 : -1))); }
                                w += .7 * acc;
                            }
                            double r; if (st.d2.push (w, r)) { double r2; if (st.d1.push (r, r2)) y = r2; }
                        }
                    }
                    st.dc += dcc * (y - st.dc); y -= st.dc;
                    if (tOn) { st.t1 += tco * (y - st.t1); st.t2 += tco * (st.t1 - st.t2); y = st.t2; }
                    if (autoLv == 0) { eIn += ag * (b * b - eIn); eOut += ag * (y * y - eOut); const double tg = eOut > 1e-10 ? std::sqrt (eIn / eOut) : 1.0; gA += .0015 * (clampd (tg, .03, 8) - gA); y *= gA; }
                    const int dp = st.dp; st.dx[dp] = x; st.db[dp] = b; st.dp = (dp + 1) % kDLen;
                    const double LAT = kLat; const int li = (int) std::floor (LAT); const double lf2 = LAT - li; const int ia = (dp - li + kDLen * 2) % kDLen, ib = (ia - 1 + kDLen) % kDLen;
                    const double dxv = st.dx[ia] * (1 - lf2) + st.dx[ib] * lf2, dbv = st.db[ia] * (1 - lf2) + st.db[ib] * lf2;
                    dst[s0 + i] = (float) ((listen ? y * mx : dxv + mx * (y - dbv)) * og);
                    const double ax = std::fabs (x); if (c == 0 || ax > env) env += (ax > env ? eca : ecr) * (ax - env);
                }
                st.a = std::fabs (A) < 1e-15 ? 0 : A; st.b = std::fabs (B) < 1e-15 ? 0 : B;
            }
            clock += dt;
        }
    }
private:
    static constexpr int K = 8, kDLen = 256, kLat = 23;
    static double clampd (double x, double a, double b) { return x < a ? a : x > b ? b : x; }
    static double& cu (int k) { static double t[K]; return t[k]; }
    static double& gd (int k) { static double t[K]; return t[k]; }
    static void initTables()
    {
        static bool done = false; if (done) return;
        double s = 0;
        for (int k = 0; k < K; ++k) { const double d = k + .5, w = .42 + .5 * std::cos (kPiD * d / K) + .08 * std::cos (2 * kPiD * d / K); cu (k) = (k % 2 ? -1 : 1) / (kPiD * d) * w; s += cu (k); }
        for (int k = 0; k < K; ++k) cu (k) *= .5 / s;
        s = 0;
        for (int k = 0; k < K; ++k) { const double mm = 2 * k + 1, w = .42 + .5 * std::cos (kPiD * mm / (2 * K)) + .08 * std::cos (2 * kPiD * mm / (2 * K)); gd (k) = (k % 2 ? -1 : 1) / (kPiD * mm) * w; s += gd (k); }
        for (int k = 0; k < K; ++k) gd (k) *= .25 / s;
        done = true;
    }
    struct Up
    {
        double b[4 * K] {}; int p = 0; double o0 = 0, o1 = 0;
        void push (double x) { p = p == 0 ? 2 * K - 1 : p - 1; b[p] = x; b[p + 2 * K] = x; double s = 0; for (int k = 0; k < K; ++k) s += cu (k) * (b[p + K + k] + b[p + K - 1 - k]); o0 = b[p + K]; o1 = s; }
    };
    struct Dn
    {
        double b[8 * K] {}; int p = 0; int odd = 0;
        bool push (double x, double& out)
        {
            const int N = 4 * K; p = p == 0 ? N - 1 : p - 1; b[p] = x; b[p + N] = x; odd ^= 1; if (odd) return false;
            double s = .5 * b[p + 2 * K - 1]; for (int k = 0; k < K; ++k) s += gd (k) * (b[p + 2 * K - 2 - 2 * k] + b[p + 2 * K + 2 * k]); out = s; return true;
        }
    };
    struct Chan { Up u1, u2; Dn d2, d1; double a = 0, b = 0, dc = 0, t1 = 0, t2 = 0, dx[kDLen] {}, db[kDLen] {}; int dp = 0; };
    static void reset (Chan& c) { c = Chan(); c.d1.odd = 1; }
    static double shape (int m, double u)
    {
        switch (m)
        {
            case 0: { const double x = u < -3 ? -3 : u > 3 ? 3 : u; return x * (27 + x * x) / (27 + 9 * x * x); }
            case 1: { if (u >= 0) { const double x = u > 3 ? 3 : u; return x * (27 + x * x) / (27 + 9 * x * x); } const double x = (u < -3 ? -3 : u) * .7; return 1.2 * x * (27 + x * x) / (27 + 9 * x * x); }
            case 2: return u < -1 ? -1 : u > 1 ? 1 : u;
            case 3: return std::sin (u * 1.5707963);
            case 4: return u >= 0 ? 1 - std::exp (u > 20 ? -20 : -u) : -.6 * (1 - std::exp (u < -20 ? -12 : .6 * u));
            case 5: { const double x = u < -6 ? -6 : u > 6 ? 6 : u, s = x * (27 + x * x) / (27 + 9 * x * x); return s >= 0 ? std::sqrt (s) : -std::sqrt (-s); }
            case 6: { const double x = u < -3 ? -3 : u > 3 ? 3 : u, s = x * (27 + x * x) / (27 + 9 * x * x); return .55 * s + .9 * (std::fabs (s) - .5); }
            default: { const double x = u < -3 ? -3 : u > 3 ? 3 : u, s = x * (27 + x * x) / (27 + 9 * x * x); return std::round (s * 12) / 12; }
        }
    }
    double rnd() { uint32_t x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; seed = x; return (double) seed / 2147483648.0 - 1; }
    Chan ch[2];
    double env = 0, lph = 0, lh = 0, eIn = 0, eOut = 0, gA = 1, curDrive = -1, curMix = -1, clock = 0; uint32_t seed = 1234567;
};


// ---- partitioned convolution (the engine's ConvolverNode): the first 256 taps run directly (no latency), the rest in 256-sample FFT partitions ------------
// A new impulse response is built a few partitions per call, so the audio thread never stalls, and then swapped in. The impulse response is normalised the way
// Chromium's ConvolverNode does it: by its RMS power and a calibration constant that depends on the sample rate. Two channels, each convolved with its own response.
class PartConv
{
public:
    static constexpr int kB = 256, FN = 512, kNB = 257, kCh = 512;
    using Gen = std::function<double (int ch, int i)>;      // impulse response sample i of channel ch; called in rising i for each channel
    void prepare (double s, double maxSec)
    {
        sr = s; fft.init (FN); fdlN = (int) std::ceil (maxSec * sr / kB) + 3;
        for (auto& c : ch) { c.fre.assign ((size_t) fdlN * kNB, 0.0f); c.fim.assign ((size_t) fdlN * kNB, 0.0f); c.hist.assign (kB, 0.0f); c.tail.assign (kB, 0.0f); c.ovl.assign (kB, 0.0f); c.inb.assign (kB, 0.0f); c.fill = 0; c.blk = 0; }
        cur.reset(); bld.reset(); curTag = 0; accRe.assign (kNB, 0.0f); accIm.assign (kNB, 0.0f); zr.assign (FN, 0.0f); zi.assign (FN, 0.0f); scr.assign ((size_t) kCh + kB, 0.0f);
    }
    bool has() const { return cur != nullptr; }
    bool building() const { return bld != nullptr; }
    double tag() const { return curTag; }          // the value given to start() for the response that is playing now
    double scale() const { return cur->scale; }
    void start (int n, double tg, Gen g)
    {
        bld = std::make_unique<Bld>(); bld->tag = tg; bld->n = std::max (1, n); bld->gen = std::move (g); bld->ir.K = (bld->n + kB - 1) / kB;
        for (int c = 0; c < 2; ++c) { bld->ir.hre[c].assign ((size_t) bld->ir.K * kNB, 0.0f); bld->ir.him[c].assign ((size_t) bld->ir.K * kNB, 0.0f); bld->ir.head[c].assign (kB, 0.0f); }
    }
    // builds up to maxParts partitions; swaps the finished response in
    void step (int maxParts) { if (bld) { stepBuild (maxParts); finish(); } }
    void buildNow (int n, double tg, Gen g) { start (n, tg, std::move (g)); while (bld) step (1 << 20); }
    // one channel: y = x convolved, for m <= kCh samples
    void conv (int c, const float* x, float* y, int m)
    {
        Chan& C = ch[c]; const IR& R = *cur; const float* h = R.head[c].data();
        std::copy (C.hist.begin(), C.hist.begin() + (kB - 1), scr.begin()); std::copy (x, x + m, scr.begin() + (kB - 1));
        for (int i = 0; i < m; ++i) { const float* sp = scr.data() + i; float a = 0; for (int j = 0; j < kB; ++j) a += h[j] * sp[j]; y[i] = a; }
        std::copy (scr.begin() + m, scr.begin() + m + (kB - 1), C.hist.begin());
        for (int i = 0; i < m; ++i)
        {
            y[i] += C.tail[(size_t) C.fill]; C.inb[(size_t) C.fill] = x[i];
            if (++C.fill == kB) { blockEnd (c); C.fill = 0; }
        }
    }
private:
    struct FftF
    {
        int n = 0, lg = 0; std::vector<float> c, s; std::vector<int> rev;
        void init (int N)
        {
            n = N; lg = 0; while ((1 << lg) < N) ++lg; c.assign ((size_t) N / 2, 0.0f); s.assign ((size_t) N / 2, 0.0f); rev.assign ((size_t) N, 0);
            for (int k = 0; k < N / 2; ++k) { c[(size_t) k] = (float) std::cos (2 * kPiD * k / N); s[(size_t) k] = (float) std::sin (2 * kPiD * k / N); }
            for (int i = 1; i < N; ++i) rev[(size_t) i] = (rev[(size_t) i >> 1] >> 1) | ((i & 1) << (lg - 1));
        }
        void run (float* re, float* im, bool inv) const
        {
            for (int i = 0; i < n; ++i) { const int j = rev[(size_t) i]; if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); } }
            const float sg = inv ? 1.0f : -1.0f;
            for (int len = 2; len <= n; len <<= 1)
            {
                const int h = len >> 1, st = n / len;
                for (int i = 0; i < n; i += len)
                    for (int k = 0; k < h; ++k)
                    {
                        const float wr = c[(size_t) (k * st)], wi = sg * s[(size_t) (k * st)]; const int a = i + k, b = a + h;
                        const float xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                        re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
                    }
            }
            if (inv) { const float g = 1.0f / (float) n; for (int i = 0; i < n; ++i) { re[i] *= g; im[i] *= g; } }
        }
    };
    struct IR { int K = 0; double scale = 1; std::vector<float> hre[2], him[2], head[2]; };      // head: the first kB taps reversed, for the direct part
    struct Bld { IR ir; int n = 0, part = 0; double sumSq = 0, tag = 0; Gen gen; bool done = false; };
    struct Chan { std::vector<float> fre, fim, hist, tail, ovl, inb; int fill = 0; int blk = 0; };

    void stepBuild (int maxParts)
    {
        Bld& b = *bld; std::vector<float> re (FN), im (FN);
        for (int done = 0; done < maxParts && b.part < b.ir.K; ++done, ++b.part)
            for (int c = 0; c < 2; ++c)
            {
                std::fill (re.begin(), re.end(), 0.0f); std::fill (im.begin(), im.end(), 0.0f);
                for (int j = 0; j < kB; ++j)
                {
                    const int i = b.part * kB + j; if (i >= b.n) break;
                    const double x = b.gen (c, i); b.sumSq += x * x; re[(size_t) j] = (float) x;
                }
                if (b.part == 0) { for (int j = 0; j < kB; ++j) b.ir.head[c][(size_t) (kB - 1 - j)] = re[(size_t) j]; continue; }
                fft.run (re.data(), im.data(), false);
                std::copy (re.begin(), re.begin() + kNB, b.ir.hre[c].begin() + (size_t) b.part * kNB); std::copy (im.begin(), im.begin() + kNB, b.ir.him[c].begin() + (size_t) b.part * kNB);
            }
        if (b.part >= b.ir.K)
        {   // Chromium's ConvolverNode normalises the impulse response by its RMS power and a calibration constant that depends on the sample rate
            double power = std::sqrt (b.sumSq / (2.0 * b.n)); if (! std::isfinite (power) || power < 0.000125) power = 0.000125;
            b.ir.scale = 0.00125 * (44100.0 / sr) / power; b.done = true;
        }
    }
    void finish() { if (bld && bld->done) { cur = std::make_shared<IR> (std::move (bld->ir)); curTag = bld->tag; bld.reset(); } }
    void blockEnd (int c)
    {
        Chan& C = ch[c]; const IR& R = *cur; float* re = zr.data(); float* im = zi.data();
        std::copy (C.inb.begin(), C.inb.end(), re); std::fill (re + kB, re + FN, 0.0f); std::fill (im, im + FN, 0.0f);
        fft.run (re, im, false);
        const int slot = C.blk % fdlN; std::copy (re, re + kNB, C.fre.begin() + (size_t) slot * kNB); std::copy (im, im + kNB, C.fim.begin() + (size_t) slot * kNB);
        std::fill (accRe.begin(), accRe.end(), 0.0f); std::fill (accIm.begin(), accIm.end(), 0.0f);
        float* ar = accRe.data(); float* ai = accIm.data();
        for (int k = 1; k < R.K; ++k)
        {
            const int s = ((C.blk - (k - 1)) % fdlN + fdlN) % fdlN;
            const float* xr = C.fre.data() + (size_t) s * kNB; const float* xi = C.fim.data() + (size_t) s * kNB;
            const float* hr = R.hre[c].data() + (size_t) k * kNB; const float* hi = R.him[c].data() + (size_t) k * kNB;
            for (int f = 0; f < kNB; ++f) { ar[f] += xr[f] * hr[f] - xi[f] * hi[f]; ai[f] += xr[f] * hi[f] + xi[f] * hr[f]; }
        }
        std::copy (ar, ar + kNB, re); std::copy (ai, ai + kNB, im);
        for (int f = 1; f < kB; ++f) { re[FN - f] = re[f]; im[FN - f] = -im[f]; }
        fft.run (re, im, true);
        for (int i = 0; i < kB; ++i) { C.tail[(size_t) i] = re[i] + C.ovl[(size_t) i]; C.ovl[(size_t) i] = re[kB + i]; }
        ++C.blk;
    }
    double sr = 48000, curTag = 0; int fdlN = 1;
    FftF fft; Chan ch[2]; std::shared_ptr<const IR> cur; std::unique_ptr<Bld> bld; std::vector<float> accRe, accIm, zr, zi, scr;
};

// ---- Rumble: the kick goes through a noise reverb, a low cut, a tuned resonance, a low-pass, saturation and a compressor keyed by the dry signal --------------
// The reverb is a convolution with a decaying noise impulse response (like the page's ConvolverNode), see PartConv.
// The saturation is not oversampled: it sits after a low-pass of 500 Hz or less and before another of 1.5 kHz or less, so aliasing is far below audibility.
class RumbleFx : public Fx
{
public:
    void prepare (double s) override
    {
        sr = s; cv.prepare (s, kMaxSec); comp = std::make_shared<CompFx>(); comp->prepare (s);
        dl.assign ((size_t) kCh, 0.0f); dr.assign ((size_t) kCh, 0.0f); wl.assign ((size_t) kCh, 0.0f); wr.assign ((size_t) kCh, 0.0f);
    }
    uint32_t seedAdd = 0;      // changes the noise of the impulse response (tests average over several)
    void warm (const FxSpec& p) override { if (! cv.has()) build (p.v[1], true); }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        if (! cv.has()) build (p.v[1], true);
        else
        {
            if (cv.building()) cv.step (16);
            else if (std::fabs (p.v[1] - cv.tag()) / cv.tag() > 0.04) build (p.v[1], false);
        }
        if (changed (p))
        {
            hp.set (Biquad::HP, sr, p.v[5], qLpWeb (0.7)); pk.set (Biquad::Peak, sr, p.v[2], 4.0, p.v[3]); lp.set (Biquad::LP, sr, p.v[4], qLpWeb (0.7)); lp2.set (Biquad::LP, sr, p.v[4] * 3.0, qLpWeb (0.5));
            pre = dbToLin (p.v[6]); post = dbToLin (-p.v[6] * 0.45); amount = p.v[0];
            cs.init (FxType::Comp); cs.v[0] = p.v[7]; cs.v[1] = 14; cs.v[2] = 2; cs.v[4] = 0.3f; cs.v[5] = p.v[8]; cs.v[8] = 8;
        }
        for (int off = 0; off < n; off += kCh)
        {
            const int m = std::min (kCh, n - off); float* l = L + off; float* r = R + off;
            std::copy (l, l + m, dl.begin()); std::copy (r, r + m, dr.begin());
            cv.conv (0, dl.data(), wl.data(), m); cv.conv (1, dr.data(), wr.data(), m);
            const double sc = cv.scale();
            for (int i = 0; i < m; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    float& w = c == 0 ? wl[(size_t) i] : wr[(size_t) i];
                    double x = hp.run (c, (double) w * sc); x = pk.run (c, x); x = lp.run (c, x);
                    x = std::tanh (2.0 * std::max (-1.0, std::min (1.0, x * pre))) * post;      // the page's curve: tanh(2x) on [-1, 1]
                    w = (float) lp2.run (c, x);
                }
            comp->processKey (wl.data(), wr.data(), dl.data(), dr.data(), m, cs);
            for (int i = 0; i < m; ++i) { l[i] = dl[(size_t) i] + wl[(size_t) i] * (float) amount; r[i] = dr[(size_t) i] + wr[(size_t) i] * (float) amount; }
        }
    }
private:
    static constexpr int kCh = PartConv::kCh; static constexpr double kMaxSec = 4.0;
    void build (double sec, bool now)
    {
        sec = std::max (0.3, std::min (kMaxSec, sec)); const int n = std::max (1, (int) std::floor (sr * sec));
        auto seed = std::make_shared<std::array<uint32_t, 2>> (std::array<uint32_t, 2> { 0x9E3779B1u ^ (seedAdd * 2654435761u), 0x85EBCA6Bu ^ (seedAdd * 40503u + seedAdd) });
        auto gen = [seed, n] (int c, int i) { uint32_t& s = (*seed)[(size_t) c]; s ^= s << 13; s ^= s >> 17; s ^= s << 5; const double e = 1.0 - (double) i / n; return ((double) s / 2147483648.0 - 1.0) * e * e * e; };
        if (now) cv.buildNow (n, sec, gen); else cv.start (n, sec, gen);
    }
    PartConv cv; std::vector<float> dl, dr, wl, wr;
    Biquad hp, pk, lp, lp2; double pre = 1, post = 1, amount = 0; std::shared_ptr<CompFx> comp; FxSpec cs;
};

// ---- Pro EQ: up to 8 bands (bell, shelves, notch, low/high cut at 12/24/48 dB per octave) ---------------------------------------------------------
// Spec layout: band b at v[6b..6b+5] = on, type, f, g, q, slope; v[48] = output gain in dB. Types: 0 bell, 1 low shelf, 2 high shelf, 3 low cut, 4 high cut, 5 notch.
// The cut filters use Web Audio's Q-in-dB mapping, exactly like the page's own filters.
class ProEqFx : public Fx
{
public:
    static constexpr int kBands = 8, kOut = 48;
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        if (changed (p)) rebuild (p);
        const float g = (float) outGain;
        for (int i = 0; i < n; ++i)
        {
            double l = L[i], r = R[i];
            for (auto& s : st) { l = s.run (0, l); r = s.run (1, r); }
            L[i] = (float) l * g; R[i] = (float) r * g;
        }
    }
private:
    void rebuild (const FxSpec& p)
    {
        static const double but12[] = { 0.70710678 }, but24[] = { 0.5412, 1.3066 }, but48[] = { 0.5098, 0.6013, 0.8999, 2.5629 };
        std::vector<int> sig; std::vector<Biquad> next; outGain = dbToLin (p.v[kOut]);
        for (int b = 0; b < kBands; ++b)
        {
            const float* v = &p.v[(size_t) b * 6]; if (v[0] < 0.5f) continue;
            const int ty = (int) v[1]; const double f = std::max (10.0, std::min (sr * 0.45, (double) v[2])), g = v[3], q = v[4] > 0 ? v[4] : 1.0; const int slope = (int) v[5];
            std::vector<double> qs; if (ty == 3 || ty == 4) { const double* t = slope == 48 ? but48 : slope == 24 ? but24 : but12; const int c = slope == 48 ? 4 : slope == 24 ? 2 : 1; qs.assign (t, t + c); } else qs.push_back (q);
            for (double qq : qs)
            {
                Biquad bq;
                switch (ty)
                {
                    case 1: bq.set (Biquad::LowShelf, sr, f, 0.70710678, g); break;
                    case 2: bq.set (Biquad::HighShelf, sr, f, 0.70710678, g); break;
                    case 3: bq.set (Biquad::HP, sr, f, qq); break;
                    case 4: bq.set (Biquad::LP, sr, f, qq); break;
                    case 5: bq.set (Biquad::Notch, sr, f, qq); break;
                    default: bq.set (Biquad::Peak, sr, f, qq, g); break;
                }
                next.push_back (bq); sig.push_back (ty * 8 + (int) next.size());
            }
        }
        if (sig == lastSig && next.size() == st.size()) { for (size_t i = 0; i < next.size(); ++i) { next[i].z1[0] = st[i].z1[0]; next[i].z1[1] = st[i].z1[1]; next[i].z2[0] = st[i].z2[0]; next[i].z2[1] = st[i].z2[1]; } }
        st = std::move (next); lastSig = std::move (sig);
    }
    std::vector<Biquad> st; std::vector<int> lastSig; double outGain = 1;
};

// ---- Key Harmonizer: phase-vocoder that moves every spectral peak onto the nearest note of a scale (port of the page's ls-key worklet) -----------------
// Frames of N points (1024 or 2048), hop N/4. Below "Low cut" the sound passes untouched. The wet and the dry path are both delayed by N samples, which the engine reports as latency.
class KeyHarmFx : public Fx
{
public:
    int latency() const override { return N; }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        const int wantN = p.v[6] > 1500 ? 2048 : 1024; if (wantN != N || ! ready) setup (wantN);
        prm (p);
        float* io[2] = { L, R };
        for (int c = 0; c < 2; ++c)
        {
            Ch& s = ch[c]; float* y = io[c];
            for (int i = 0; i < n; ++i)
            {
                const double xi = y[i]; s.inF[(size_t) s.rv] = xi;
                const double wet = s.outF[(size_t) (s.rv - lat)], dry = s.dry[(size_t) s.dp]; s.dry[(size_t) s.dp] = xi; s.dp = s.dp + 1 >= N ? 0 : s.dp + 1;
                y[i] = (float) ((dry * (1 - mix) + wet * mix) * gOut);
                if (++s.rv >= N) { s.rv = lat; frame (s); }
            }
        }
    }
private:
    struct Ch { std::vector<double> inF, outF, acc, lp, sp, dry; int dp = 0, rv = 0; };
    static double jsRound (double x) { return std::floor (x + 0.5); }
    void setup (int n)
    {
        ready = true; N = n; H = N >> 2; N2 = N >> 1; lat = N - H;
        win.assign ((size_t) N, 0.0); for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos (2 * kPiD * i / N);
        int bits = 0; while ((1 << bits) < N) ++bits; rev.assign ((size_t) N, 0);
        for (int i = 0; i < N; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
        cs.assign ((size_t) N2, 0.0); sn.assign ((size_t) N2, 0.0); for (int k = 0; k < N2; ++k) { cs[(size_t) k] = std::cos (2 * kPiD * k / N); sn[(size_t) k] = std::sin (2 * kPiD * k / N); }
        fr.assign ((size_t) N, 0.0); fi.assign ((size_t) N, 0.0);
        for (auto* v : { &mag, &fq, &ph, &rat, &sM, &sF, &sT }) v->assign ((size_t) N2 + 1, 0.0);
        pk.assign ((size_t) N2 + 1, 0);
        for (auto& c : ch) { c.inF.assign ((size_t) N, 0.0); c.outF.assign ((size_t) H, 0.0); c.acc.assign ((size_t) N, 0.0); c.lp.assign ((size_t) N2 + 1, 0.0); c.sp.assign ((size_t) N2 + 1, 0.0); c.dry.assign ((size_t) N, 0.0); c.dp = 0; c.rv = lat; }
        k0 = s0 = -1;
    }
    void prm (const FxSpec& p)
    {
        static const std::vector<std::vector<int>> scales = { { 0, 3, 5, 7, 10 }, { 0, 2, 4, 7, 9 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 1, 4, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 },
                                                               { 0, 2, 3, 5, 7, 9, 10 }, { 0, 3, 5, 6, 7, 10 }, { 0, 2, 4, 6, 8, 10 }, { 0, 7 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } };
        const int key = (int) jsRound (p.v[0]), sc = (int) jsRound (p.v[1]); int cu[12]; int nc = std::max (0, std::min (12, (int) p.v[7])); for (int i = 0; i < nc; ++i) cu[i] = (int) p.v[(size_t) 8 + i];
        const bool cust = sc >= (int) scales.size();
        const bool follow = p.v[20] > 0.5f && p.v[20] < 1.5f;   // "Follow track": the notes the source track plays decide, the runner passes them in v[22] (a bit per note, C = 1)
        if (follow)
        {
            const int fm = (int) p.v[22]; if (fm != 0) fmask = fm;   // nothing sounds: the last notes stay
            if (fmask != 0) { for (int i = 0; i < 12; ++i) mask[(size_t) i] = ((fmask >> i) & 1) != 0; wasFollow = true; str = p.v[2]; cut = p.v[3]; mix = p.v[4]; gOut = std::pow (10.0, p.v[5] / 20.0); return; }
        }
        if (wasFollow) { lastSig = -1; wasFollow = false; }
        int sig = key * 1000 + sc; for (int i = 0; i < nc && cust; ++i) sig = sig * 31 + cu[i] + 1;
        if (sig != lastSig)
        {
            lastSig = sig; for (auto& m : mask) m = false;
            if (cust && nc > 0) for (int i = 0; i < nc; ++i) mask[(size_t) (((cu[i] + key) % 12 + 12) % 12)] = true;
            else { const auto& iv = cust ? scales[0] : scales[(size_t) std::max (0, sc)]; for (int i : iv) mask[(size_t) ((i + key) % 12)] = true; }
        }
        str = p.v[2]; cut = p.v[3]; mix = p.v[4]; gOut = std::pow (10.0, p.v[5] / 20.0);
    }
    void fft (bool inv)
    {
        double* re = fr.data(); double* im = fi.data();
        for (int i = 0; i < N; ++i) { const int j = rev[(size_t) i]; if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); } }
        for (int size = 2; size <= N; size <<= 1)
        {
            const int half = size >> 1, step = N / size;
            for (int i = 0; i < N; i += size)
                for (int j = 0, k = 0; j < half; ++j, k += step)
                {
                    const double wr = cs[(size_t) k], wi = inv ? sn[(size_t) k] : -sn[(size_t) k]; const int a = i + j, b = a + half;
                    const double tr = wr * re[b] - wi * im[b], ti = wr * im[b] + wi * re[b];
                    re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
                }
        }
    }
    double snap (double f) const
    {
        const double midi = 69 + 12 * std::log2 (f / 440), m0 = jsRound (midi); double best = 1e9, tm = m0;
        for (int d = -6; d <= 6; ++d) { const double m = m0 + d; const int mi = (int) m; if (mask[(size_t) (((mi % 12) + 12) % 12)]) { const double dd = std::fabs (m - midi); if (dd < best) { best = dd; tm = m; } } }
        return std::pow (2.0, (tm - midi) * str / 12);
    }
    void frame (Ch& c)
    {
        const double fpb = sr / N, expct = 2 * kPiD * H / N, osamp = 4; const int cutBin = std::max (1, (int) jsRound (cut / fpb)), topBin = std::min (N2 - 1, (int) std::floor (sr * 0.45 / fpb));
        double* re = fr.data(); double* im = fi.data();
        for (int i = 0; i < N; ++i) { re[i] = c.inF[(size_t) i] * win[(size_t) i]; im[i] = 0; }
        fft (false);
        double mx = 0;
        for (int k = 0; k <= N2; ++k)
        {
            const double r = re[k], i2 = im[k], m = std::sqrt (r * r + i2 * i2), p = std::atan2 (i2, r);
            double t = p - c.lp[(size_t) k]; c.lp[(size_t) k] = p; t -= k * expct; t -= 2 * kPiD * jsRound (t / (2 * kPiD)); t = osamp * t / (2 * kPiD);
            mag[(size_t) k] = m; ph[(size_t) k] = p; fq[(size_t) k] = (k + t) * fpb; if (m > mx) mx = m;
        }
        int np = 0; const double thr = mx * 0.002 + 1e-9;
        for (int k = 2; k < N2 - 1; ++k) { const double m = mag[(size_t) k]; if (m > thr && m > mag[(size_t) k - 1] && m >= mag[(size_t) k + 1] && m > mag[(size_t) k - 2] && m >= mag[(size_t) k + 2]) pk[(size_t) np++] = k; }
        if (! np) std::fill (rat.begin(), rat.end(), 1.0);
        else
        {
            int start = 0;
            for (int i = 0; i < np; ++i)
            {
                int end = N2 + 1;
                if (i < np - 1) { double mn = 1e30; int mk = pk[(size_t) i]; for (int k = pk[(size_t) i]; k <= pk[(size_t) i + 1]; ++k) if (mag[(size_t) k] < mn) { mn = mag[(size_t) k]; mk = k; } end = mk + 1; }
                const double f = fq[(size_t) pk[(size_t) i]], r = (f < cut || f > sr * 0.45 || str <= 0) ? 1.0 : snap (f);
                for (int k = start; k < end; ++k) rat[(size_t) k] = r;
                start = end;
            }
        }
        std::fill (sM.begin(), sM.end(), 0.0); std::fill (sF.begin(), sF.end(), 0.0); std::fill (sT.begin(), sT.end(), 0.0);
        for (int k = cutBin; k <= topBin; ++k)
        {
            const int d = (int) jsRound (k * rat[(size_t) k]); if (d < cutBin || d > topBin) continue;
            sM[(size_t) d] += mag[(size_t) k]; if (mag[(size_t) k] >= sT[(size_t) d]) { sT[(size_t) d] = mag[(size_t) k]; sF[(size_t) d] = fq[(size_t) k] * rat[(size_t) k]; }
        }
        for (int k = 0; k <= N2; ++k)
        {
            if (k < cutBin || k > topBin) { c.sp[(size_t) k] = ph[(size_t) k]; continue; }
            if (sM[(size_t) k] > 0) { double t = (sF[(size_t) k] - k * fpb) / fpb; t = 2 * kPiD * t / osamp + k * expct; c.sp[(size_t) k] += t; const double a = c.sp[(size_t) k]; re[k] = sM[(size_t) k] * std::cos (a); im[k] = sM[(size_t) k] * std::sin (a); }
            else { c.sp[(size_t) k] += k * expct; re[k] = 0; im[k] = 0; }
        }
        for (int k = 0; k < cutBin; ++k) { const double m = mag[(size_t) k], a = ph[(size_t) k]; re[k] = m * std::cos (a); im[k] = m * std::sin (a); }
        for (int k = topBin + 1; k <= N2; ++k) { const double m = mag[(size_t) k], a = ph[(size_t) k]; re[k] = m * std::cos (a); im[k] = m * std::sin (a); }
        im[0] = 0; im[N2] = 0;
        for (int k = 1; k < N2; ++k) { re[N - k] = re[k]; im[N - k] = -im[k]; }
        fft (true);
        const double sc = 1.0 / (N * 1.5);
        for (int i = 0; i < N; ++i) c.acc[(size_t) i] += re[i] * win[(size_t) i] * sc;
        for (int i = 0; i < H; ++i) c.outF[(size_t) i] = c.acc[(size_t) i];
        std::copy (c.acc.begin() + H, c.acc.end(), c.acc.begin()); std::fill (c.acc.begin() + (N - H), c.acc.end(), 0.0);
        std::copy (c.inF.begin() + H, c.inF.end(), c.inF.begin());
    }
    bool ready = false; int N = 1024, H = 256, N2 = 512, lat = 768, lastSig = -1, k0 = -1, s0 = -1; bool mask[12] {}; int fmask = 0; bool wasFollow = false; double str = 1, cut = 150, mix = 1, gOut = 1;
    std::vector<double> win, cs, sn, fr, fi, mag, fq, ph, rat, sM, sF, sT; std::vector<int> rev, pk; Ch ch[2];
};

// ---- waveshaper with 4x oversampling (the shared "drive and clip" stage of the hard dance instruments) --------------------------------
class Shaper
{
public:
    Shaper() { design(); }
    void setCurve (float drive, float clip, int mode)
    {
        if (curveOk && drive == cd && clip == cc && mode == cm) return;
        cd = drive; cc = clip; cm = mode; curveOk = true; cn = kN;
        passthrough = drive < 0.01f && clip < 0.01f;
        const float k = mode == 2 ? 1 + drive * 7 : 1 + drive * drive * 60, lim = 1 - clip * 0.5f, pre = 1 + clip * 1.5f;
        for (int i = 0; i < kN; ++i)
        {
            const float x = (float) i / (kN - 1) * 2 - 1; float y;
            if (passthrough) y = x;
            else
            {
                if (mode == 1) y = std::max (-1.0f, std::min (1.0f, x * k)); else if (mode == 2) y = std::sin (x * k * 1.5708f);
                else if (mode == 3) y = x >= 0 ? std::tanh (x * k) : std::tanh (x * k * 0.5f) * 0.85f;                                  // tube: asymmetric
                else if (mode == 4) y = (x < 0 ? -1.0f : 1.0f) * (1 - std::exp (-std::fabs (x) * k * 0.7f));                           // fuzz
                else if (mode == 5) { const float L = std::max (2.0f, std::round (std::pow (2.0f, 6 - drive * 5))); y = std::round (std::tanh (x * (1 + drive * 3)) * L) / L; }   // bit crush
                else if (mode == 6) y = std::tanh (k * 0.6f * (std::fabs (x) * 0.65f + x * 0.35f));                                     // rectify: octave up
                else y = std::tanh (x * k);
                y = std::max (-lim, std::min (lim, y * pre)) / lim;
            }
            curve[i] = y;
        }
    }
    // a curve given as points over [-1, 1] (like a WaveShaperNode's), n <= kN; id tells equal curves apart so they are not copied again
    void setRaw (const float* c, int n, int id)
    {
        if (curveOk && cm == -100 - id && cn == n) return;
        cm = -100 - id; cn = n; curveOk = true; passthrough = false; cd = cc = -1; for (int i = 0; i < n; ++i) curve[i] = c[i];
    }
    void process (float* x, int n, int ch)
    {
        if (passthrough) return;
        for (int i = 0; i < n; ++i)
        {
            auto& u = up[ch]; u.push ((double) x[i]);
            double acc = 0;
            for (int ph = 0; ph < 4; ++ph)
            {
                double s = 0; for (int k = 0; k < kTaps / 4; ++k) s += u.at (k) * poly[ph][k];
                const float y = shape ((float) s);
                down[ch].push ((double) y);
                if (ph == 3) { for (int k = 0; k < kTaps; ++k) acc += down[ch].at (k) * h[k]; }
            }
            x[i] = (float) acc;
        }
    }
    void reset() { for (int c = 0; c < 2; ++c) { up[c].clear(); down[c].clear(); } }
private:
    static constexpr int kN = 4096, kTaps = 64;
    struct Ring
    {
        double d[kTaps] {}; int w = 0;
        void push (double v) { w = (w + 1) % kTaps; d[w] = v; }
        double at (int k) const { return d[(w - k + kTaps * 4) % kTaps]; }
        void clear() { for (auto& x : d) x = 0; w = 0; }
    };
    static double bessel0 (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
    void design()
    {
        const double fc = 0.115, beta = 7.5, M = (kTaps - 1) / 2.0;     // fc in cycles per sample at the 4x rate; passband ends near 0.46 of the original Nyquist
        double sum = 0;
        for (int i = 0; i < kTaps; ++i)
        {
            const double x = i - M, s = x == 0 ? 2 * fc : std::sin (2 * kPiD * fc * x) / (kPiD * x), r = 2.0 * i / (kTaps - 1) - 1, w = bessel0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / bessel0 (beta);
            h[i] = s * w; sum += h[i];
        }
        for (int i = 0; i < kTaps; ++i) h[i] /= sum;
        for (int ph = 0; ph < 4; ++ph) for (int k = 0; k < kTaps / 4; ++k) poly[ph][k] = h[ph + 4 * k] * 4.0;     // interpolation gain 4
    }
    float shape (float x) const
    {
        const float p = (std::max (-1.0f, std::min (1.0f, x)) + 1.0f) * 0.5f * (cn - 1); const int i = (int) p; const float f = p - (float) i;
        return i >= cn - 1 ? curve[cn - 1] : curve[i] * (1 - f) + curve[i + 1] * f;
    }
    double h[kTaps] {}, poly[4][kTaps / 4] {}; float curve[kN] {}; Ring up[2], down[2];
    float cd = -1, cc = -1; int cm = -1, cn = kN; bool curveOk = false, passthrough = true;
};


// ---- Clipper: drive -> shaped curve (4x oversampled like Web Audio's WaveShaper) -> ceiling -> DC filter -> output, dry/wet mix ------------
// The curve is built by clipCurveAt() and the page builds the very same table (clipCurve in index.html), so both engines agree.
inline float clipRange (int mode) { return mode == 0 ? 1.0f : 4.0f; }     // the table covers an input of +-range (Classic keeps its old +-1, so older projects sound the same)
inline float clipShape (int mode, float u, float s)      // u = |input| in full-scale units, s = softness / knee 0..1; result 0..1
{
    if (mode == 1)                                        // hard with a quadratic knee centred on the ceiling, width s
    {
        if (s < 1e-6f) return std::min (u, 1.0f);
        if (u <= 1.0f - s) return u;
        if (u >= 1.0f + s) return 1.0f;
        const float d = u - (1.0f - s); return u - d * d / (4.0f * s);
    }
    if (mode == 2) return (1.0f - s) * std::min (u, 1.0f) + s * std::tanh (u);
    if (mode == 3) return (1.0f - s) * std::min (u, 1.0f) + s * (u >= 1.5f ? 1.0f : u - 4.0f * u * u * u / 27.0f);
    return (1.0f - s) * u + s * std::tanh (2.5f * u) / std::tanh (2.5f);
}
inline void clipCurveAt (float* c, int n, int mode, float soft, float sym)
{
    const float cp = 1.0f - 0.5f * std::max (0.0f, sym), cn = 1.0f - 0.5f * std::max (0.0f, -sym), R = clipRange (mode);
    for (int i = 0; i < n; ++i)
    {
        const float x = (float) i / (float) (n - 1) * 2.0f - 1.0f, y = clipShape (mode, std::fabs (x) * R, soft);
        c[i] = x < 0 ? -cn * y : cp * y;
    }
}

class ClipFx : public Fx
{
public:
    void prepare (double s) override { Fx::prepare (s); bl.assign (8192, 0.0f); br.assign (8192, 0.0f); hp.reset(); }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        if ((int) bl.size() < n) { bl.assign ((size_t) n, 0.0f); br.assign ((size_t) n, 0.0f); }
        const bool watch = pr.on.load (std::memory_order_relaxed); if (watch) pr.begin (L, R, n);
        const float mode = std::floor (p.v[4] + 0.5f), soft = p.v[2], sym = p.v[5];
        if (! haveCurve || mode != cMode || soft != cSoft || sym != cSym)
        {
            haveCurve = true; cMode = mode; cSoft = soft; cSym = sym;
            clipCurveAt (curve, kN, (int) mode, std::clamp (soft, 0.0f, 1.0f), std::clamp (sym, -1.0f, 1.0f));
            sh.setRaw (curve, kN, ++ver);
        }
        if (changed (p)) hp.set (Biquad::HP, sr, 8.0, 0.70710678);
        const double tg = 1.0 - std::exp (-1.0 / (0.015 * sr * 0.9999999));    // setTargetAtTime(…, 0.015): one-pole smoothing of the gains
        const double mx = std::clamp ((double) p.v[3], 0.0, 1.0);
        const double tPre = dbToLin (p.v[0]) / clipRange ((int) mode), tPost = dbToLin (p.v[1]) * dbToLin (p.v[8]), tDry = std::cos (mx * kPiD / 2), tWet = std::sin (mx * kPiD / 2);
        if (first) { gPre = tPre; gPost = tPost; gDry = tDry; gWet = tWet; first = false; }
        const bool os = p.v[6] >= 0.5f, dc = p.v[7] >= 0.5f;
        if ((int) pre.size() < n) pre.assign ((size_t) n, 1.0);                  // per-sample smoothed pre gain, shared by both channels
        for (int i = 0; i < n; ++i) { gPre += (tPre - gPre) * tg; pre[(size_t) i] = gPre; }
        for (int i = 0; i < n; ++i) { bl[(size_t) i] = (float) (L[i] * pre[(size_t) i]); br[(size_t) i] = (float) (R[i] * pre[(size_t) i]); }
        if (os)
        {   // Chromium's 4x WaveShaper delays the sound by 193 samples, this shaper by 16: add the difference so the wet path lines up with the page (matters when Mix is below 100 %)
            sh.process (bl.data(), n, 0); sh.process (br.data(), n, 1);
            for (int i = 0; i < n; ++i) { dl[0][(size_t) dw] = bl[(size_t) i]; dl[1][(size_t) dw] = br[(size_t) i]; dw = (dw + 1) % kDly; const int rp = dw; bl[(size_t) i] = dl[0][(size_t) rp]; br[(size_t) i] = dl[1][(size_t) rp]; }
        }
        else for (int i = 0; i < n; ++i) { bl[(size_t) i] = look (bl[(size_t) i]); br[(size_t) i] = look (br[(size_t) i]); }
        for (int i = 0; i < n; ++i)
        {
            gPost += (tPost - gPost) * tg; gDry += (tDry - gDry) * tg; gWet += (tWet - gWet) * tg;
            double wl = bl[(size_t) i] * gPost, wr = br[(size_t) i] * gPost;
            if (dc) { wl = hp.run (0, wl); wr = hp.run (1, wr); } else { hp.run (0, wl); hp.run (1, wr); }
            L[i] = (float) (L[i] * gDry + wl * gWet); R[i] = (float) (R[i] * gDry + wr * gWet);
        }
        if (watch) pr.end (L, R, n);
    }
    ProbeRing* probe() override { return &pr; }
private:
    static constexpr int kN = 4096, kDly = 178;      // 177 samples of extra delay
    float look (float x) const
    {
        const float q = (std::max (-1.0f, std::min (1.0f, x)) + 1.0f) * 0.5f * (kN - 1); const int i = (int) q; const float f = q - (float) i;
        return i >= kN - 1 ? curve[kN - 1] : curve[i] * (1 - f) + curve[i + 1] * f;
    }
    ProbeRing pr; Shaper sh; Biquad hp; float curve[kN] {}; std::vector<float> bl, br; std::vector<double> pre; float dl[2][kDly] {}; int dw = 0;
    float cMode = -1, cSoft = -1, cSym = -9; bool haveCurve = false, first = true; int ver = 0; double gPre = 1, gPost = 1, gDry = 1, gWet = 0;
};


// ---- Imager: four-band stereo width (Linkwitz-Riley 4 crossovers) and a mono-safe Stereoize ---------------------------------------------
// Width w runs from -1 (mono) through 0 (unchanged) to +1 (side signal doubled). Every band mixes L and R as  L' = a*L + b*R,  R' = b*L + a*R  with
// a = (1+g)/2, b = (1-g)/2, g = 1+w. Stereoize adds a decorrelated copy of the mono signal to the left and subtracts it from the right, so the sum of both
// channels (the mono signal) does not change. The page builds the same graph from Web Audio nodes.
class ImagerFx : public Fx
{
public:
    void prepare (double s) override { Fx::prepare (s); dlyLen = std::max (1, (int) std::lround (0.0065 * s)); dly.assign ((size_t) dlyLen + 1, 0.0f); dw = 0; for (auto& b : bq) b.reset(); for (auto& b : ap) b.reset(); }
    void process (float* L, float* R, int n, const FxSpec& p) override
    {
        if (changed (p)) design (p);
        const bool watch = pr.on.load (std::memory_order_relaxed); if (watch) pr.begin (L, R, n);
        const double tg = 1.0 - std::exp (-1.0 / (0.015 * sr)), st = std::clamp ((double) p.v[7], 0.0, 1.0), outT = dbToLin (p.v[8]);
        double gT[4]; for (int b = 0; b < 4; ++b) gT[b] = 1.0 + std::clamp ((double) p.v[(size_t) b], -1.0, 1.0);
        if (first) { for (int b = 0; b < 4; ++b) g[b] = gT[b]; sg = st * 0.8; og = outT; first = false; }
        for (int i = 0; i < n; ++i)
        {
            double band[4][2];
            for (int c = 0; c < 2; ++c)
            {
                const double x = c == 0 ? L[i] : R[i];
                const double lo1 = bq[1].run (c, bq[0].run (c, x)), hi1 = bq[3].run (c, bq[2].run (c, x));
                band[0][c] = ap[1].run (c, ap[0].run (c, lo1));
                const double lo2 = bq[5].run (c, bq[4].run (c, hi1)), hi2 = bq[7].run (c, bq[6].run (c, hi1));
                band[1][c] = ap[2].run (c, lo2);
                band[2][c] = bq[9].run (c, bq[8].run (c, hi2)); band[3][c] = bq[11].run (c, bq[10].run (c, hi2));
            }
            double l = 0, r = 0;
            for (int b = 0; b < 4; ++b)
            {
                g[b] += (gT[b] - g[b]) * tg;
                const double a = (1 + g[b]) * 0.5, bb = (1 - g[b]) * 0.5;
                l += a * band[b][0] + bb * band[b][1]; r += bb * band[b][0] + a * band[b][1];
            }
            sg += (st * 0.8 - sg) * tg; og += (outT - og) * tg;
            double d = (l + r) * 0.5;                               // mono signal through five all-passes and a short delay
            for (int k = 0; k < 5; ++k) d = dap[k].run (0, d);
            dly[(size_t) dw] = (float) d; const int rp = (dw + 1) % (dlyLen + 1); d = dly[(size_t) rp]; dw = rp;
            l += sg * d; r -= sg * d;
            L[i] = (float) (l * og); R[i] = (float) (r * og);
        }
        if (watch) pr.end (L, R, n);
    }
    ProbeRing* probe() override { return &pr; }
private:
    ProbeRing pr;
    void design (const FxSpec& p)
    {
        const double f1 = p.v[4], f2 = std::max (f1 * 1.05, (double) p.v[5]), f3 = std::max (f2 * 1.05, (double) p.v[6]), q = 0.70710678;
        const double fs[3] = { f1, f2, f3 };
        for (int s = 0; s < 3; ++s) { bq[(size_t) s * 4 + 0].set (Biquad::LP, sr, fs[s], q); bq[(size_t) s * 4 + 1].set (Biquad::LP, sr, fs[s], q); bq[(size_t) s * 4 + 2].set (Biquad::HP, sr, fs[s], q); bq[(size_t) s * 4 + 3].set (Biquad::HP, sr, fs[s], q); }
        ap[0].set (Biquad::AP, sr, f2, q); ap[1].set (Biquad::AP, sr, f3, q); ap[2].set (Biquad::AP, sr, f3, q);
        static const double df[5] = { 130, 420, 1300, 4000, 9000 };
        for (int k = 0; k < 5; ++k) dap[k].set (Biquad::AP, sr, df[k], 0.8);
    }
    Biquad bq[12], ap[3], dap[5]; std::vector<float> dly; int dlyLen = 312, dw = 0; double g[4] { 1, 1, 1, 1 }, sg = 0, og = 1; bool first = true;
};

inline std::shared_ptr<Fx> makeFx (FxType t, double sr, const FxSpec* spec = nullptr)
{
    std::shared_ptr<Fx> f;
    switch (t)
    {
        case FxType::Eq: f = std::make_shared<EqFx>(); break; case FxType::Comp: f = std::make_shared<CompFx>(); break; case FxType::Delay: f = std::make_shared<DelayFx>(); break;
        case FxType::Limiter: f = std::make_shared<LimiterFx>(); break; case FxType::Filter: f = std::make_shared<FilterFx>(); break; case FxType::Reverb: f = std::make_shared<ReverbFx>(); break;
        case FxType::Chorus: f = std::make_shared<ChorusFx>(); break; case FxType::Phaser: f = std::make_shared<PhaserFx>(); break; case FxType::Trem: f = std::make_shared<TremFx>(); break;
        case FxType::Dist: f = std::make_shared<DistFx>(); break; case FxType::Ott: f = std::make_shared<OttFx>(); break; case FxType::Ladder: f = std::make_shared<LadderFx>(); break; case FxType::HarmDist: f = std::make_shared<HarmDistFx>(); break; case FxType::Rumble: f = std::make_shared<RumbleFx>(); break; case FxType::ProEq: f = std::make_shared<ProEqFx>(); break; case FxType::Clip: f = std::make_shared<ClipFx>(); break; case FxType::Imager: f = std::make_shared<ImagerFx>(); break; case FxType::KeyHarm: f = std::make_shared<KeyHarmFx>(); break; default: return nullptr;
    }
    f->prepare (sr); if (spec != nullptr) f->warm (*spec);
    return f;
}
}
