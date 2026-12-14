// Loop Engine core: transport, sample-accurate note sequencing, instrument tracks, mixer.
// Plain C++17, no JUCE: the same code runs inside the LoopEngine program, in tests and (later) inside plugins.
// Everything that runs on the audio thread (Renderer::process) takes no locks and allocates nothing.
#pragma once
#include "../../synth/Source/Dsp.h"
#include "Fx.h"
#include "Inst.h"
#include "Plug.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
 #include <intrin.h>
#endif

namespace le
{
inline void cpuRelax()
{
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    _mm_pause();
#elif defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ __volatile__ ("yield");
#else
    std::this_thread::yield();
#endif
}

// A small pool of worker threads for the audio thread. run (count, f) calls f (0) .. f (count - 1) spread over the workers AND the calling thread,
// and returns when all of them are done. Tasks are claimed one by one, so a worker that wakes up late simply gets fewer tasks; the caller never waits
// for a worker that has not started. Nothing is locked or allocated on the audio thread, except waking workers that went to sleep after a pause.
class WorkPool
{
public:
    ~WorkPool() { stop(); }
    static inline void (*workerInit)() = nullptr;      // optional: called on every worker thread when it starts (priority, name)
    void start (int n)
    {
        stop();
        if (n <= 0) return;
        quit.store (false);
        for (int i = 0; i < n; ++i) th.emplace_back ([this, i] { if (workerInit) workerInit(); loop (i); });
    }
    void stop()
    {
        if (th.empty()) return;
        { std::lock_guard<std::mutex> lk (m); quit.store (true); }
        ticket.fetch_add (1ull << 32);
        cv.notify_all();
        for (auto& t : th) t.join();
        th.clear();
    }
    int size() const { return (int) th.size(); }
    // nanoseconds a thread spent inside tasks since the last call (slot 0..size()-1 = the workers, size() = the thread that calls run)
    int64_t takeBusy (int slot) { return slot >= 0 && slot < 17 ? busy[slot].exchange (0) : 0; }

    template <class F> void run (int count, F& f)
    {
        if (count <= 0) return;
        auto tramp = [] (void* c, int i) { (*static_cast<F*> (c)) (i); };
        const unsigned g = ++genCtr;
        ticket.store (((uint64_t) g << 32) | kClosed, std::memory_order_release);          // closed while the job is being set up
        cnt.store (count, std::memory_order_relaxed); fn.store (+tramp, std::memory_order_relaxed); ctx.store (&f, std::memory_order_relaxed);
        remaining.store (count, std::memory_order_relaxed);
        ticket.store ((uint64_t) g << 32, std::memory_order_release);                       // open: tasks 0, 1, 2 ... can be claimed
        if (sleepers.load() > 0) { { std::lock_guard<std::mutex> lk (m); } cv.notify_all(); }
        work (g, (int) th.size());
        for (int spin = 0; remaining.load (std::memory_order_acquire) > 0; ++spin) { if (spin < 2000) cpuRelax(); else std::this_thread::yield(); }
    }

private:
    static constexpr uint32_t kClosed = 0xFFFFFFFFu;
    void work (unsigned g, int slot)
    {
        for (;;)
        {
            uint64_t t = ticket.load (std::memory_order_acquire);
            if ((unsigned) (t >> 32) != g) return;
            const uint32_t idx = (uint32_t) t;
            if (idx == kClosed) { cpuRelax(); continue; }
            if ((int) idx >= cnt.load (std::memory_order_relaxed)) return;
            auto f = fn.load (std::memory_order_relaxed); void* c = ctx.load (std::memory_order_relaxed);
            if (ticket.compare_exchange_weak (t, t + 1, std::memory_order_acq_rel, std::memory_order_acquire))
            {
                const auto t0 = std::chrono::steady_clock::now(); f (c, (int) idx);
                busy[slot].fetch_add (std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now() - t0).count(), std::memory_order_relaxed);
                remaining.fetch_sub (1, std::memory_order_acq_rel);
            }
        }
    }
    void loop (int slot)
    {
        unsigned seen = (unsigned) (ticket.load() >> 32);
        for (;;)
        {
            unsigned g; int spins = 0;
            for (;;)
            {
                if (quit.load()) return;
                g = (unsigned) (ticket.load (std::memory_order_acquire) >> 32);
                if (g != seen) break;
                if (++spins < 400) cpuRelax();
                else if (spins < 700) std::this_thread::yield();
                else
                {
                    std::unique_lock<std::mutex> lk (m);
                    sleepers.fetch_add (1);
                    cv.wait (lk, [&] { return quit.load() || (unsigned) (ticket.load() >> 32) != seen; });
                    sleepers.fetch_sub (1);
                    spins = 0;
                }
            }
            seen = g; work (g, slot);
        }
    }
    std::vector<std::thread> th;
    std::atomic<uint64_t> ticket { 0 };                 // high 32 bits: job number, low 32 bits: next task (kClosed while being set up)
    std::atomic<int> cnt { 0 }, remaining { 0 }, sleepers { 0 };
    std::atomic<void (*) (void*, int)> fn { nullptr }; std::atomic<void*> ctx { nullptr };
    std::atomic<bool> quit { false }; std::atomic<int64_t> busy[17] {};
    std::mutex m; std::condition_variable cv;
    unsigned genCtr = 0;
};

struct Note { double start = 0, len = 1; int pitch = 60; float vel = 0.8f; };   // beats, start relative to the clip
struct Clip { double start = 0, len = 4; std::vector<Note> notes; };            // beats
// an automation lane: the page sends the curve in the parameter's own units (fader gain, pan, a plug-in knob); between points it ramps linearly, or holds for a stepped parameter
struct AutoLane
{
    int kind = 0;                     // 0 fader, 1 pan, 2 insert parameter
    int fx = -1, param = 0;           // kind 2: which insert (index in the list) and which parameter
    bool step = false;
    std::vector<std::pair<double, float>> pts;   // (beat, value), sorted
};
inline float laneAt (const AutoLane& a, double b)
{
    const auto& p = a.pts; if (p.empty()) return 0.0f;
    if (b <= p.front().first) return p.front().second;
    if (b >= p.back().first) return p.back().second;
    size_t i = 1; while (p[i].first < b) ++i;
    if (a.step) return b >= p[i].first ? p[i].second : p[i - 1].second;
    const double d = p[i].first - p[i - 1].first; return (float) (p[i - 1].second + (p[i].second - p[i - 1].second) * (b - p[i - 1].first) / (d != 0.0 ? d : 1.0));
}
struct Track
{
    int id = 0;
    std::string name;
    ls::P synth;                 // Cosmix parameters of this track's instrument
    InstSpec inst;               // when inst.type is not None the track plays this built-in instrument instead of Cosmix
    float gain = 1.0f;           // linear fader value
    float pan = 0.0f;            // -1 .. 1
    bool mute = false, solo = false;
    std::vector<Clip> clips;
    std::vector<FxSpec> fx;                          // inserts, before the fader
    std::vector<std::pair<int, float>> sends;        // (bus id, level), after the fader
    std::vector<AutoLane> lanes;                     // automation, played while the transport runs
};
struct Bus { int id = 0; std::string name; float gain = 1.0f, pan = 0.0f; bool mute = false; std::vector<FxSpec> fx; std::vector<AutoLane> lanes; };
struct Project
{
    double bpm = 140.0;
    bool loop = false;
    double loopStart = 0.0, loopEnd = 16.0;   // beats
    double pdc = 0.0;                          // seconds of insert latency the page's own tracks have: the engine lines its tracks up with it
    float master = 1.0f;
    std::vector<Track> tracks;
    std::vector<Bus> buses;
    std::vector<FxSpec> masterFx;                    // after the master fader
    std::vector<AutoLane> masterLanes;               // master fader and master insert automation
};

// Cosmix parameter by its plugin parameter id (same names as in the VST3), e.g. "a_table", "cut", "l1_rate", "m1_amt"
inline bool setSynthParam (ls::P& p, const std::string& id, float v)
{
    auto osc = [&] (ls::OscP& o, const std::string& k) -> bool
    {
        if (k == "table") o.table = (int) v; else if (k == "pos") o.pos = v; else if (k == "oct") o.oct = (int) v; else if (k == "fine") o.fine = v;
        else if (k == "level") o.level = v; else if (k == "uni") o.uni = (int) v; else if (k == "det") o.det = v; else if (k == "spread") o.spread = v;
        else if (k == "warpm") o.warpMode = (int) v; else if (k == "warp") o.warp = v; else return false;
        return true;
    };
    if (id.size() > 2 && id[1] == '_' && id[0] == 'a') return osc (p.a, id.substr (2));
    if (id.size() > 2 && id[1] == '_' && id[0] == 'b') return osc (p.b, id.substr (2));
    if (id.size() > 2 && id[1] == '_' && id[0] == 'c') return osc (p.c, id.substr (2));
    if (id.size() >= 6 && id.compare (0, 2, "fx") == 0 && id[2] >= '1' && id[2] <= '4' && id[3] == '_')
    {
        auto& r = p.rack[id[2] - '1']; const std::string k = id.substr (4);
        if (k == "type") r.type = (int) v; else if (k.size() == 2 && k[0] == 'p' && k[1] >= '1' && k[1] <= '4') r.p[k[1] - '1'] = v; else return false;
        return true;
    }
    if (id == "fm") p.fm = v; else if (id == "f2type") p.f2type = (int) v; else if (id == "f2cut") p.f2cut = v; else if (id == "f2res") p.f2res = v;
    else if (id == "e3a") p.e3a = v; else if (id == "e3d") p.e3d = v; else if (id == "e3s") p.e3s = v; else if (id == "e3r") p.e3r = v;
    else if (id.size() == 4 && id.compare (0, 3, "mac") == 0 && id[3] >= '1' && id[3] <= '4') p.macro[id[3] - '1'] = v;
    else if (id == "subshape") p.subShape = (int) v; else if (id == "suboct") p.subOct = (int) v;
    else if (id == "noise") p.noise = v; else if (id == "ntype") p.noiseType = (int) v; else if (id == "ntone") p.noiseTone = v; else if (id == "nwidth") p.noiseWidth = v;
    else if (id == "sub") p.sub = v; else if (id == "rnd") p.rndPhase = v; else if (id == "ftype") p.ftype = (int) v; else if (id == "cut") p.cut = v;
    else if (id == "res") p.res = v; else if (id == "fdrive") p.fdrive = v; else if (id == "fenv") p.fenv = v; else if (id == "fkey") p.fkey = v;
    else if (id == "fa") p.fa = v; else if (id == "fd") p.fd = v; else if (id == "fs") p.fs = v; else if (id == "fr") p.fr = v;
    else if (id == "aa") p.aa = v; else if (id == "ad") p.ad = v; else if (id == "as") p.as = v; else if (id == "ar") p.ar = v;
    else if (id == "poslenv") p.posEnv = v; else if (id == "mono") p.mono = v > 0.5f; else if (id == "glide") p.glide = v; else if (id == "bend") p.bend = v;
    else if (id == "vel") p.velSens = v; else if (id == "dtype") p.dtype = (int) v; else if (id == "dist") p.dist = v; else if (id == "master") p.master = v;
    else if (id.size() >= 4 && id[0] == 'l' && id[2] == '_' && id[1] >= '1' && id[1] <= '3')
    {
        auto& l = p.lfo[id[1] - '1']; const std::string k = id.substr (3);
        if (k == "shape") l.shape = (int) v; else if (k == "rate") l.rate = v; else if (k == "sync") l.sync = v > 0.5f; else if (k == "div") l.div = (int) v;
        else if (k.size() >= 2 && k[0] == 's' && k[1] >= '0' && k[1] <= '9') { const int n = std::atoi (k.c_str() + 1); if (n < 1 || n > ls::kLfoPts) return false; l.pts[n - 1] = v; }
        else return false;
    }
    else if (id.size() >= 5 && id[0] == 'm' && id[1] >= '1' && id[1] <= '8' && id[2] == '_')
    {
        auto& m = p.mod[id[1] - '1']; const std::string k = id.substr (3);
        if (k == "src") m.src = (int) v; else if (k == "dst") m.dst = (int) v; else if (k == "amt") m.amt = v; else return false;
    }
    else return false;
    return true;
}

// K-weighting of ITU-R BS.1770 (a high shelf and a high pass) for the loudness readout of the master
struct KWeight
{
    double b[2][3] {}, a[2][2] {}, z[2][2][2] {};
    void prepare (double fs)
    {
        double K = std::tan (3.14159265358979323846 * 1681.974450955533 / fs), Q = 0.7071752369554196;
        const double Vh = std::pow (10.0, 3.999843853973347 / 20.0), Vb = std::pow (Vh, 0.4996667741545416); double a0 = 1 + K / Q + K * K;
        b[0][0] = (Vh + Vb * K / Q + K * K) / a0; b[0][1] = 2 * (K * K - Vh) / a0; b[0][2] = (Vh - Vb * K / Q + K * K) / a0; a[0][0] = 2 * (K * K - 1) / a0; a[0][1] = (1 - K / Q + K * K) / a0;
        K = std::tan (3.14159265358979323846 * 38.13547087602444 / fs); Q = 0.5003270373238773; a0 = 1 + K / Q + K * K;
        b[1][0] = 1; b[1][1] = -2; b[1][2] = 1; a[1][0] = 2 * (K * K - 1) / a0; a[1][1] = (1 - K / Q + K * K) / a0;
        std::memset (z, 0, sizeof (z));
    }
    inline double run (int ch, double x)   // transposed direct form II
    {
        for (int s = 0; s < 2; ++s)
        {
            const double y = b[s][0] * x + z[s][ch][0];
            z[s][ch][0] = b[s][1] * x - a[s][0] * y + z[s][ch][1]; z[s][ch][1] = b[s][2] * x - a[s][1] * y; x = y;
        }
        return x;
    }
};

class Renderer
{
public:
    static constexpr int kMaxTracks = 256, kMaxBuses = 32;

    Renderer() : tables (std::make_shared<ls::Tables>()) { for (int i = 0; i < kMaxTracks; ++i) order[i] = i; }

    // Worker threads that help the audio thread render the tracks in parallel (0 = everything on the audio thread, as before).
    // Call before the audio starts. Each track keeps its own state, so the sound is bit-for-bit the same with any number of threads.
    void setThreads (int n) { workers.start (std::max (0, std::min (n, 16))); }
    int threads() const { return workers.size(); }

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate; blockMax = std::max (1, maxBlock);
        accL.assign ((size_t) blockMax, 0.0); accR.assign ((size_t) blockMax, 0.0);
        pdcL.assign ((size_t) kMaxTracks * (size_t) blockMax, 0.0f); pdcR.assign ((size_t) kMaxTracks * (size_t) blockMax, 0.0f);
        smoothCoef = 1.0 - std::exp (-1.0 / (0.004 * sr)); kw.prepare (sr);
        std::lock_guard<std::mutex> lk (mtx);
        pool.clear(); busPool.clear(); fxPool.clear(); plan.store (nullptr); plans.clear(); cur = nullptr;
    }

    // ---- message thread ------------------------------------------------------------------------------------------
    // Build and publish a new project. Running notes keep ringing on tracks that keep their id.
    void setProject (Project p)
    {
        std::lock_guard<std::mutex> lk (mtx);
        lastProj = p; haveLast = true;
        buildPlan (std::move (p));
    }
    // a Wavetable synth table (slot 0 or 1) for a track; the tables arrive after the project, so the plan is rebuilt with them
    void setWtTable (int trackId, int slot, std::shared_ptr<const WtTable> tbl)
    {
        if (slot < 0 || slot > 1) return;
        std::lock_guard<std::mutex> lk (mtx);
        wtTabs[trackId][(size_t) slot] = std::move (tbl);
        if (haveLast) buildPlan (Project (lastProj));
    }
    // a decoded sample (the kick pack) the page sends once; tracks that name it get it attached, so the plan is rebuilt
    void setSample (int id, std::shared_ptr<const Sample> smp)
    {
        std::lock_guard<std::mutex> lk (mtx);
        samples[id] = std::move (smp);
        if (haveLast) buildPlan (Project (lastProj));
    }
    void buildPlan (Project p)       // mtx is held
    {
        auto pl = std::make_unique<Plan>();
        pl->proj = std::move (p);
        pl->spb = 60.0 / std::max (20.0, pl->proj.bpm) * sr;
        const int nt = std::min ((int) pl->proj.tracks.size(), kMaxTracks);
        pl->proj.tracks.resize ((size_t) nt);
        pl->ev.resize ((size_t) nt);
        pl->rt.resize ((size_t) nt);
        pl->tfx.resize ((size_t) nt);
        pl->inst.resize ((size_t) nt);
        InstMap nextInst;
        pl->sends.resize ((size_t) nt);
        FxMap nextFx;
        const int nb = std::min ((int) pl->proj.buses.size(), kMaxBuses);
        pl->proj.buses.resize ((size_t) nb);
        pl->brt.resize ((size_t) nb); pl->bfx.resize ((size_t) nb);
        for (int b = 0; b < nb; ++b)
        {
            const auto& bs = pl->proj.buses[(size_t) b];
            auto& br = busPool[bs.id];
            if (! br) { br = std::make_unique<BusRt>(); br->l.assign ((size_t) blockMax, 0.0); br->r.assign ((size_t) blockMax, 0.0); br->fl.assign ((size_t) blockMax, 0.0f); br->fr.assign ((size_t) blockMax, 0.0f); }
            pl->brt[(size_t) b] = br.get();
            pl->bfx[(size_t) b] = fxChain (bs.fx, 2, bs.id, nextFx);
        }
        pl->mfx = fxChain (pl->proj.masterFx, 3, 0, nextFx);
        for (int i = 0; i < nt; ++i)
        {
            const auto& t = pl->proj.tracks[(size_t) i];
            auto& rt = pool[t.id];
            if (! rt) { rt = std::make_unique<TrackRt>(); rt->synth = std::make_unique<ls::Synth> (tables); rt->synth->prepare (sr); rt->sl.assign ((size_t) blockMax, 0.0f); rt->sr_.assign ((size_t) blockMax, 0.0f); rt->kl.assign ((size_t) blockMax, 0.0f); rt->kr.assign ((size_t) blockMax, 0.0f); }
            pl->rt[(size_t) i] = rt.get();
            if (t.inst.type == InstType::Kb) for (int pc = 0; pc < 12; ++pc) { auto sm = samples.find ((int) t.inst.v[0] + pc); if (sm != samples.end()) pl->proj.tracks[(size_t) i].inst.kbs[(size_t) pc] = sm->second; }
            if (t.inst.type == InstType::KickPk) { auto sm = samples.find ((int) t.inst.v[0]); if (sm != samples.end()) pl->proj.tracks[(size_t) i].inst.smp = sm->second; }
            if (t.inst.type == InstType::Wt) { auto wt = wtTabs.find (t.id); if (wt != wtTabs.end()) { pl->proj.tracks[(size_t) i].inst.tab[0] = wt->second[0]; pl->proj.tracks[(size_t) i].inst.tab[1] = wt->second[1]; } }
            pl->tfx[(size_t) i] = fxChain (t.fx, 1, t.id, nextFx);
            { int lat = 0; for (size_t k = 0; k < pl->tfx[(size_t) i].size() && k < t.fx.size(); ++k) if (pl->tfx[(size_t) i][k] && t.fx[k].on) lat += pl->tfx[(size_t) i][k]->latency(); pl->pdc.push_back (lat); }
            if (t.inst.type != InstType::None)
            {
                std::shared_ptr<Inst> in; auto it = instPool.find (t.id);
                if (t.inst.type == InstType::Plugin)   // a plug-in instrument: the platform layer keeps its instance
                { if (auto* ph = pluginHost(); ph != nullptr && ! t.inst.plug.empty()) in = ph->instrument (t.inst.plug, "i" + std::to_string (t.id), t.inst.plugState, sr, blockMax); if (! in) in = std::make_shared<SilentInst>(); }
                else if (it != instPool.end() && it->second.first == t.inst.type) in = it->second.second; else { in = makeInst (t.inst.type, sr); in->warm (pl->proj.tracks[(size_t) i].inst); }
                nextInst[t.id] = { t.inst.type, in }; pl->inst[(size_t) i] = in;
            }
            for (const auto& sd : t.sends)
                for (int b = 0; b < nb; ++b)
                    if (pl->proj.buses[(size_t) b].id == sd.first && sd.second > 0.0f) pl->sends[(size_t) i].push_back ({ b, sd.second });
            auto& ev = pl->ev[(size_t) i];
            for (const auto& c : t.clips)
                for (const auto& n : c.notes)
                {
                    if (n.start < 0 || n.start >= c.len) continue;
                    const double on = c.start + n.start, off = c.start + std::min (n.start + std::max (0.001, n.len), c.len);
                    const int64_t sOn = (int64_t) std::ceil (on * pl->spb - 1e-6), sOff = (int64_t) std::ceil (off * pl->spb - 1e-6);
                    ev.push_back ({ sOn, n.pitch, n.vel, true, sOff - sOn });
                    ev.push_back ({ sOff, n.pitch, 0.0f, false });
                }
            std::stable_sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.sample != b.sample ? a.sample < b.sample : (a.on < b.on); });   // note-off before note-on
        }
        // Key Harmonizer "Follow track": the notes of the tracks that are followed
        {
            pl->followIdx.assign ((size_t) nt, -1); pl->spans.clear();
            std::vector<int> want;
            for (int i = 0; i < nt; ++i) for (const auto& f : pl->proj.tracks[(size_t) i].fx) if (f.type == FxType::KeyHarm && f.v[20] > 0.5f && f.v[20] < 1.5f) want.push_back ((int) f.v[21]);
            for (int i = 0; i < nt; ++i)
            {
                const auto& t = pl->proj.tracks[(size_t) i];
                if (std::find (want.begin(), want.end(), t.id) == want.end()) continue;
                pl->followIdx[(size_t) i] = (int) pl->spans.size(); pl->spans.emplace_back();
                auto& sp = pl->spans.back();
                for (const auto& c : t.clips) for (const auto& n : c.notes)
                {
                    if (n.start < 0 || n.start >= c.len) continue;
                    sp.push_back ({ c.start + n.start, c.start + std::min (n.start + std::max (0.001, n.len), c.len), ((n.pitch % 12) + 12) % 12 });
                }
            }
        }
        // plug-in delay compensation: every track is delayed so that all of them come out as late as the slowest one (inserts such as the Key Harmonizer add latency)
        {
            const int maxPdc = (int) (sr * 0.25); int mx = std::min (maxPdc, (int) std::lround (std::max (0.0, pl->proj.pdc) * sr)); for (int l : pl->pdc) mx = std::max (mx, l);
            for (int i = 0; i < nt; ++i)
            {
                auto& d = pl->pdc[(size_t) i]; d = std::max (0, std::min (maxPdc, mx - d));
                TrackRt& rt = *pl->rt[(size_t) i]; if (d > 0 && (int) rt.dl.size() != maxPdc + 1) { rt.dl.assign ((size_t) maxPdc + 1, 0.0f); rt.dr.assign ((size_t) maxPdc + 1, 0.0f); rt.dw = 0; }
            }
        }
        // sidechain keys: which track keys which insert, and in which order the tracks have to be rendered
        {
            auto idx = [&] (int id) { for (int j = 0; j < nt; ++j) if (pl->proj.tracks[(size_t) j].id == id) return j; return -1; };
            auto keysOf = [&] (const std::vector<FxSpec>& fx, int self) { std::vector<int> k (fx.size(), -1); for (size_t i = 0; i < fx.size(); ++i) if (fx[i].type == FxType::Comp && fx[i].keyTrack > 0) { const int j = idx (fx[i].keyTrack); if (j != self) k[i] = j; } return k; };
            pl->tkey.resize ((size_t) nt); pl->bkey.resize ((size_t) nb); pl->level.assign ((size_t) nt, 0); pl->keep.assign ((size_t) nt, 0); pl->maxLevel = 0;
            for (int i = 0; i < nt; ++i) pl->tkey[(size_t) i] = keysOf (pl->proj.tracks[(size_t) i].fx, i);
            bool again = true;
            for (int round = 0; again && round <= nt; ++round)
            {
                again = false;
                for (int i = 0; i < nt; ++i) for (int j : pl->tkey[(size_t) i]) if (j >= 0 && pl->level[(size_t) j] + 1 > pl->level[(size_t) i]) { pl->level[(size_t) i] = pl->level[(size_t) j] + 1; again = true; }
            }
            if (again) { for (auto& k : pl->tkey) std::fill (k.begin(), k.end(), -1); std::fill (pl->level.begin(), pl->level.end(), 0); }   // tracks that listen to each other in a circle: no sidechain
            for (int l : pl->level) pl->maxLevel = std::max (pl->maxLevel, l);
            for (int b = 0; b < nb; ++b) { pl->bkey[(size_t) b] = keysOf (pl->proj.buses[(size_t) b].fx, -1); for (int j : pl->bkey[(size_t) b]) if (j >= 0) pl->keep[(size_t) j] = 1; }
            pl->mkey = keysOf (pl->proj.masterFx, -1); for (int j : pl->mkey) if (j >= 0) pl->keep[(size_t) j] = 1;
        }
        pl->loopStart = (int64_t) std::llround (pl->proj.loopStart * pl->spb);
        pl->loopEnd = std::max (pl->loopStart + 1, (int64_t) std::llround (pl->proj.loopEnd * pl->spb));
        fxPool = std::move (nextFx); instPool = std::move (nextInst);
        resolveProbe();
        const Plan* raw = pl.get();
        plans.push_back (std::move (pl));
        plan.store (raw, std::memory_order_release);
        while (plans.size() > 8) plans.erase (plans.begin());      // old plans stay alive long enough for a running block
    }
    void play (int delaySamples = 0) { playDelay.store (std::max (0, delaySamples)); playReq.store (1); }   // delay: lets the UI line the start up with its own audio latency
    void stop() { playReq.store (2); }
    void seekBeats (double beats) { seekReqBeats.store (beats); seekFlag.store (true); }
    // live notes from a MIDI keyboard or the on-screen keys (one producer thread)
    void liveNote (int trackId, int pitch, float vel, bool on)
    {
        const unsigned w = liveW.load (std::memory_order_relaxed);
        if (w - liveR.load (std::memory_order_acquire) >= kLive) return;
        live[w % kLive] = { trackId, pitch, vel, on };
        liveW.store (w + 1, std::memory_order_release);
    }
    void panic() { panicReq.store (true); }
    ls::Tables& tableBank() { return *tables; }       // user wavetables are shared by all synth tracks
    double sampleRateNow() const { return sr; }

    double positionBeats() const { return posBeats.load(); }
    bool playing() const { return isPlaying.load(); }
    // peak since the last call (0..), per track index of the current project; index -1 = master (L/R in a, b)
    void readMaster (float& l, float& r) { l = mPeakL.exchange (0.0f); r = mPeakR.exchange (0.0f); }
    // the K-weighted mean square (left plus right) of the master since the last call: the page turns it into momentary and short-term LUFS
    double readKms() { const double s = kSum.exchange (0.0); const int64_t c = kCnt.exchange (0); return c > 0 ? s / (double) c : 0.0; }
    float readBusPeak (int idx) { return idx >= 0 && idx < kMaxBuses ? bPeak[idx].exchange (0.0f) : 0.0f; }
    int busCount() const { return nBus.load(); }
    // the load of the engine since the last call: dsp = the worst callback time as a share of the time the buffer lasts; cores[0] = the audio thread (the whole callback),
    // cores[1..] = the worker threads (time inside track tasks), each as a share of the time that passed. Returns the number of entries.
    int readLoad (float& dsp, float* cores, int maxCores)
    {
        const auto now = std::chrono::steady_clock::now(); const double wall = std::max (1.0, (double) std::chrono::duration_cast<std::chrono::nanoseconds> (now - loadAt).count()); loadAt = now;
        dsp = dspPeak.exchange (0.0f); int k = 0;
        if (k < maxCores) cores[k++] = (float) std::min (1.0, (double) procNs.exchange (0) / wall);
        for (int i = 0; i < workers.size() && k < maxCores; ++i) cores[k++] = (float) std::min (1.0, (double) workers.takeBusy (i) / wall);
        workers.takeBusy (workers.size());
        return k;
    }
    // live view of one effect for the page: kind 1 = track, 2 = bus, 3 = master, id = its id, fx = the index of the insert; kind 0 switches it off
    void setProbe (int kind, int id, int fx)
    {
        std::lock_guard<std::mutex> lk (mtx);
        { std::lock_guard<std::mutex> pl (probeMtx); if (probeFx) if (auto* r = probeFx->probe()) r->on.store (false); probeFx.reset(); }
        pKind = kind; pId = id; pIdx = fx; resolveProbe();
    }
    bool readProbe (std::vector<float>& out, int n, float& inPeak, float& outPeak)
    {
        std::lock_guard<std::mutex> pl (probeMtx);
        if (! probeFx) return false;
        auto* r = probeFx->probe(); if (r == nullptr) return false;
        r->read (out, n, inPeak, outPeak); return true;
    }
    float readTrackPeak (int idx) { return idx >= 0 && idx < kMaxTracks ? tPeak[idx].exchange (0.0f) : 0.0f; }

    // ---- audio thread --------------------------------------------------------------------------------------------
    void process (float* L, float* R, int n)
    {
        struct Timer { Renderer& r; std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now(); int n;
            ~Timer() { const double ns = (double) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now() - t0).count();
                       r.procNs.store (r.procNs.load (std::memory_order_relaxed) + (int64_t) ns, std::memory_order_relaxed);
                       const float share = (float) (ns / (1.0e9 * (double) n / std::max (1.0, r.sr))); if (share > r.dspPeak.load (std::memory_order_relaxed)) r.dspPeak.store (share, std::memory_order_relaxed); } } timer { *this, std::chrono::steady_clock::now(), std::max (1, n) };
        n = std::min (n, blockMax);
        std::fill (accL.begin(), accL.begin() + n, 0.0); std::fill (accR.begin(), accR.begin() + n, 0.0);
        const Plan* pl = plan.load (std::memory_order_acquire);
        if (pl != cur)
        {
            if (cur != nullptr && pl != nullptr && cur->spb != pl->spb) pos = (int64_t) std::llround ((double) pos / cur->spb * pl->spb);
            cur = pl; nBus.store ((int) pl->brt.size()); for (auto& s : sm) s = {}; for (auto* b : pl->brt) b->sm = {};
            for (int i = 0; i < kMaxTracks; ++i) { order[i] = i; cost[i] = 0.0f; }
        }
        if (cur == nullptr) { std::memset (L, 0, sizeof (float) * (size_t) n); std::memset (R, 0, sizeof (float) * (size_t) n); return; }
        const Plan& P = *cur;

        if (panicReq.exchange (false)) allOffAll (P);
        const int pr = playReq.exchange (0);
        if (pr == 1 && ! playingA) { playingA = true; delayLeft = playDelay.load(); }
        else if (pr == 2 && playingA) { playingA = false; delayLeft = 0; allOffAll (P); }
        if (seekFlag.exchange (false)) { pos = (int64_t) std::llround (std::max (0.0, seekReqBeats.load()) * P.spb); allOffAll (P); }
        isPlaying.store (playingA);

        // live notes arrive at the start of the block
        for (unsigned r = liveR.load (std::memory_order_relaxed), w = liveW.load (std::memory_order_acquire); r != w; ++r)
        {
            const LiveEv& e = live[r % kLive];
            for (size_t i = 0; i < P.rt.size(); ++i)
                if (P.proj.tracks[i].id == e.track) { if (e.on) trkOn (P, i, e.pitch, e.vel); else trkOff (P, i, e.pitch); }
            liveR.store (r + 1, std::memory_order_release);
        }

        for (auto* b : P.brt) { std::fill (b->l.begin(), b->l.begin() + n, 0.0); std::fill (b->r.begin(), b->r.begin() + n, 0.0); }
        bool anySolo = false; for (const auto& t : P.proj.tracks) anySolo = anySolo || t.solo;

        const double blockBeat = (double) (pos + n / 2) / P.spb;   // buses and the master follow their automation once per block
        int done = 0;
        while (done < n)
        {
            int seg = n - done;
            const bool adv = playingA && delayLeft == 0;
            if (playingA && delayLeft > 0) seg = std::min (seg, delayLeft);
            else if (adv && P.proj.loop && pos < P.loopEnd) seg = (int) std::min<int64_t> (seg, P.loopEnd - pos);
            renderSegment (P, anySolo, done, seg, adv);
            if (adv) pos += seg; else if (playingA) delayLeft -= seg;
            done += seg;
            if (adv && P.proj.loop && pos >= P.loopEnd) { pos = P.loopStart; allOffAll (P); }
        }

        // buses: inserts, fader and pan, then into the master mix
        for (size_t bi = 0; bi < P.brt.size(); ++bi)
        {
            BusRt& b = *P.brt[bi]; const Bus& bs = P.proj.buses[bi]; float bpk = 0;
            for (int i = 0; i < n; ++i) { b.fl[(size_t) i] = (float) b.l[(size_t) i]; b.fr[(size_t) i] = (float) b.r[(size_t) i]; }
            float bg = bs.gain, bp = bs.pan;
            if (playingA) for (const auto& ln : bs.lanes) { if (ln.pts.empty()) continue; const float x = laneAt (ln, blockBeat); if (ln.kind == 0) bg = x; else if (ln.kind == 1) bp = x; }
            runChain (P.bfx[bi], bs.fx, b.fl.data(), b.fr.data(), n, &P, &P.bkey[bi], true, playingA ? &bs.lanes : nullptr, blockBeat);
            const double a = (std::clamp ((double) bp, -1.0, 1.0) + 1.0) * ls::kPi * 0.25, tgl = bs.mute ? 0.0 : bg * std::cos (a) * 1.41421356237, tgr = bs.mute ? 0.0 : bg * std::sin (a) * 1.41421356237;
            if (! b.sm.init) { b.sm.gl = tgl; b.sm.gr = tgr; b.sm.init = true; }
            for (int i = 0; i < n; ++i)
            {
                b.sm.gl += (tgl - b.sm.gl) * smoothCoef; b.sm.gr += (tgr - b.sm.gr) * smoothCoef;
                accL[(size_t) i] += b.fl[(size_t) i] * b.sm.gl; accR[(size_t) i] += b.fr[(size_t) i] * b.sm.gr;
                bpk = std::max (bpk, (float) std::max (std::fabs (b.fl[(size_t) i] * b.sm.gl), std::fabs (b.fr[(size_t) i] * b.sm.gr)));
            }
            if (bi < (size_t) kMaxBuses) maxStore (bPeak[bi], bpk);
        }

        // master fader, then the master inserts (the limiter normally sits last)
        double mt = P.proj.master; float pl_ = 0, pr_ = 0;
        if (playingA) for (const auto& ln : P.proj.masterLanes) if (ln.kind == 0 && ! ln.pts.empty()) mt = laneAt (ln, blockBeat);
        for (int i = 0; i < n; ++i)
        {
            mGain += (mt - mGain) * smoothCoef;
            L[i] = (float) (accL[(size_t) i] * mGain); R[i] = (float) (accR[(size_t) i] * mGain);
        }
        runChain (P.mfx, P.proj.masterFx, L, R, n, &P, &P.mkey, true, playingA ? &P.proj.masterLanes : nullptr, blockBeat);
        for (int i = 0; i < n; ++i) { pl_ = std::max (pl_, std::fabs (L[i])); pr_ = std::max (pr_, std::fabs (R[i])); }
        maxStore (mPeakL, pl_); maxStore (mPeakR, pr_);
        { double ks = 0; for (int i = 0; i < n; ++i) { const double kl = kw.run (0, L[i]), kr = kw.run (1, R[i]); ks += kl * kl + kr * kr; } kSum.store (kSum.load (std::memory_order_relaxed) + ks, std::memory_order_relaxed); kCnt.store (kCnt.load (std::memory_order_relaxed) + n, std::memory_order_relaxed); }
        posBeats.store ((double) pos / P.spb);
    }

private:
    struct Ev { int64_t sample; int pitch; float vel; bool on; int64_t len = 0; };   // len: samples until the note-off (on events), for instruments that plan ahead
    struct TrackRt { std::unique_ptr<ls::Synth> synth; std::vector<float> sl, sr_, kl, kr; std::vector<float> dl, dr; int dw = 0; };      // dl/dr/dw: the delay line that lines tracks up when their inserts add latency   // kl/kr: the whole block's sound after the inserts, kept for buses and master that listen to this track
    struct Smooth { double gl = 0, gr = 0; bool init = false; };
    struct BusRt { std::vector<double> l, r; std::vector<float> fl, fr; Smooth sm; };
    using FxChain = std::vector<std::shared_ptr<Fx>>;
    struct Plan
    {
        Project proj; double spb = 1; int64_t loopStart = 0, loopEnd = 1;
        std::vector<std::vector<Ev>> ev; std::vector<TrackRt*> rt;
        std::vector<FxChain> tfx, bfx; FxChain mfx; std::vector<std::shared_ptr<Inst>> inst; std::vector<BusRt*> brt; std::vector<std::vector<std::pair<int, float>>> sends;
        // external sidechain: for every insert of a track / bus / master, the index of the track that keys it (-1 = none), the order tracks must be rendered in, which tracks buses listen to
        std::vector<std::vector<int>> tkey, bkey; std::vector<int> mkey; std::vector<int> pdc; std::vector<int> level; int maxLevel = 0; std::vector<char> keep;
        // Key Harmonizer "Follow track": for the tracks that others follow, their notes as [on, off, pitch class] in beats, and where each track is in the list (-1 = not followed)
        struct Span { double on, off; int pc; };
        std::vector<std::vector<Span>> spans; std::vector<int> followIdx;
    };
    using FxMap = std::unordered_map<int64_t, std::pair<FxType, std::shared_ptr<Fx>>>;
    using InstMap = std::unordered_map<int, std::pair<InstType, std::shared_ptr<Inst>>>;
    // effect instances keep their state across project updates when the type in the same slot stays the same
    FxChain fxChain (const std::vector<FxSpec>& specs, int kind, int id, FxMap& next)
    {
        FxChain out;
        for (size_t i = 0; i < specs.size(); ++i)
        {
            const int64_t key = ((int64_t) kind << 56) ^ ((int64_t) id << 16) ^ (int64_t) i;
            std::shared_ptr<Fx> f;
            auto it = fxPool.find (key);
            if (specs[i].type == FxType::Plugin)   // a plug-in from another maker: the platform layer keeps the instance of this slot and hands it out again
            {
                if (auto* ph = pluginHost(); ph != nullptr && ! specs[i].plug.empty())
                    f = ph->effect (specs[i].plug, ! specs[i].plugKey.empty() ? "f" + specs[i].plugKey : "f" + std::to_string (kind) + "_" + std::to_string (id) + "_" + std::to_string (i), specs[i].plugState, sr, blockMax);
            }
            else if (it != fxPool.end() && it->second.first == specs[i].type) f = it->second.second; else f = makeFx (specs[i].type, sr, &specs[i]);
            if (f) next[key] = { specs[i].type, f };
            out.push_back (f);
        }
        return out;
    }
    // note and render dispatch: a track plays its built-in instrument when it has one, otherwise Cosmix
    static void trkOn (const Plan& P, size_t i, int pitch, float vel, int64_t len = 0) { if (P.inst[i]) P.inst[i]->noteOnLen (pitch, vel, P.proj.tracks[i].inst, len); else P.rt[i]->synth->noteOn (pitch, vel, P.proj.tracks[i].synth); }
    static void trkOff (const Plan& P, size_t i, int pitch) { if (P.inst[i]) P.inst[i]->noteOff (pitch); else P.rt[i]->synth->noteOff (pitch); }
    static void trkAllOff (const Plan& P, size_t i) { if (P.inst[i]) P.inst[i]->allOff(); else P.rt[i]->synth->allOff(); }
    static void allOffAll (const Plan& P) { for (size_t i = 0; i < P.rt.size(); ++i) trkAllOff (P, i); }
    static void trkRender (const Plan& P, size_t i, float* l, float* r, int n) { if (P.inst[i]) P.inst[i]->render (l, r, n, P.proj.tracks[i].inst); else P.rt[i]->synth->render (l, r, n, P.proj.tracks[i].synth); }
    // runs the inserts; keys (optional) holds, per insert, the track that keys it. Tracks are read from the segment buffers, buses and master from the kept block copy.
    // the pitch classes (bit 0 = C) that the track with this id sounds at this beat; 0 = none (or the track is not followed)
    static int followMask (const Plan& P, int srcId, double beat)
    {
        for (size_t j = 0; j < P.proj.tracks.size(); ++j)
            if (P.proj.tracks[j].id == srcId)
            {
                const int si = j < P.followIdx.size() ? P.followIdx[j] : -1; if (si < 0) return 0;
                int m = 0; for (const auto& s : P.spans[(size_t) si]) if (s.on <= beat + 1e-6 && beat < s.off - 1e-6) m |= 1 << s.pc;
                return m;
            }
        return 0;
    }
    static void runChain (const FxChain& c, const std::vector<FxSpec>& specs, float* l, float* r, int n, const Plan* P = nullptr, const std::vector<int>* keys = nullptr, bool block = false, const std::vector<AutoLane>* lanes = nullptr, double beat = 0.0)
    {
        for (size_t k = 0; k < c.size() && k < specs.size(); ++k)
        {
            if (! c[k] || ! specs[k].on) continue;
            const FxSpec* sp = &specs[k]; FxSpec au;
            if (lanes != nullptr) for (const auto& ln : *lanes) if (ln.kind == 2 && ln.fx == (int) k && ! ln.pts.empty()) { if (sp != &au) { au = specs[k]; sp = &au; } au.v[(size_t) ln.param] = laneAt (ln, beat); }
            if (P != nullptr && ! block && specs[k].type == FxType::KeyHarm && specs[k].v[20] > 0.5f && specs[k].v[20] < 1.5f)
            {   // Follow track: the notes of the source track in the middle of the frame being analysed (half a frame ago)
                if (sp != &au) { au = specs[k]; sp = &au; }
                const double back = (specs[k].v[6] > 1500 ? 1024.0 : 512.0) / std::max (1.0, P->spb);
                au.v[22] = (float) followMask (*P, (int) specs[k].v[21], std::max (0.0, beat - back));
            }
            const int kj = (P != nullptr && keys != nullptr && k < keys->size()) ? (*keys)[k] : -1;
            if (kj >= 0) { const TrackRt& kt = *P->rt[(size_t) kj]; c[k]->processKey (l, r, block ? kt.kl.data() : kt.sl.data(), block ? kt.kr.data() : kt.sr_.data(), n, *sp); }
            else c[k]->process (l, r, n, *sp);
        }
    }
    struct LiveEv { int track; int pitch; float vel; bool on; };
    static constexpr unsigned kLive = 256;

    static void maxStore (std::atomic<float>& a, float v) { float o = a.load (std::memory_order_relaxed); if (v > o) a.store (v, std::memory_order_relaxed); }

    void renderSegment (const Plan& P, bool anySolo, int off, int seg, bool adv)
    {
        const int64_t p0 = pos, p1 = pos + seg;
        const int nt = (int) P.rt.size();
        // 1. every track makes its own sound: notes, instrument, inserts. Tracks do not touch each other here, so they can run on several cores.
        auto renderTrack = [&] (int ti)
        {
            const Track& t = P.proj.tracks[(size_t) ti];
            TrackRt& rt = *P.rt[(size_t) ti];
            float* tl = rt.sl.data(); float* tr = rt.sr_.data();
            int c = 0;
            if (adv)
            {
                const auto& ev = P.ev[(size_t) ti];
                auto it = std::lower_bound (ev.begin(), ev.end(), p0, [] (const Ev& e, int64_t s) { return e.sample < s; });
                for (; it != ev.end() && it->sample < p1; ++it)
                {
                    const int at = (int) (it->sample - p0);
                    if (at > c) { trkRender (P, (size_t) ti, tl + c, tr + c, at - c); c = at; }
                    if (it->on) trkOn (P, (size_t) ti, it->pitch, it->vel, it->len); else trkOff (P, (size_t) ti, it->pitch);
                }
            }
            if (seg > c) trkRender (P, (size_t) ti, tl + c, tr + c, seg - c);
            runChain (P.tfx[(size_t) ti], t.fx, tl, tr, seg, &P, &P.tkey[(size_t) ti], false, playingA ? &t.lanes : nullptr, (double) (p0 + seg / 2) / P.spb);
        };
        // tracks that listen to another track (sidechain) wait for it: level 0 first, then 1, ...; the common case is one level
        auto runSet = [&] (const int* ids, int cnt)
        {
            if (workers.size() > 0 && cnt >= 3)
            {
                // heaviest tracks first (measured last time), so no core is left holding one big track at the end
                auto task = [&] (int k)
                {
                    const int ti = ids[k];
                    const auto t0 = std::chrono::steady_clock::now();
                    renderTrack (ti);
                    const float us = (float) std::chrono::duration_cast<std::chrono::microseconds> (std::chrono::steady_clock::now() - t0).count();
                    cost[ti] += (us - cost[ti]) * 0.1f;
                };
                workers.run (cnt, task);
            }
            else for (int k = 0; k < cnt; ++k) renderTrack (ids[k]);
        };
        if (P.maxLevel == 0) runSet (order, nt);
        else
            for (int lvl = 0; lvl <= P.maxLevel; ++lvl)
            {
                int ids[kMaxTracks]; int cnt = 0;
                for (int k = 0; k < nt; ++k) if (P.level[(size_t) order[k]] == lvl) ids[cnt++] = order[k];
                runSet (ids, cnt);
            }
        if (workers.size() > 0 && nt >= 3 && (++segCount & 63u) == 0) std::sort (order, order + nt, [this] (int a, int b) { return cost[a] > cost[b]; });

        // 2. fader, pan, sends and meters, in track order (the sum is always added up in the same order)
        for (int ti = 0; ti < nt; ++ti)
        {
            const Track& t = P.proj.tracks[(size_t) ti];
            TrackRt& rt = *P.rt[(size_t) ti];
            const float* tl = rt.sl.data(); const float* tr = rt.sr_.data();
            if (P.keep[(size_t) ti]) for (int i = 0; i < seg; ++i) { rt.kl[(size_t) (off + i)] = tl[i]; rt.kr[(size_t) (off + i)] = tr[i]; }   // keys are taken before the delay: they follow the sound as it is made
            if (const int d = P.pdc[(size_t) ti]; d > 0)
            {   // delay compensation: the sound goes through a delay line of d samples (the line is kept even for a track that has no delay now, so a change is click-free)
                const int sz = (int) rt.dl.size(); int w = rt.dw; float* ol = pdcL.data() + (size_t) ti * blockMax; float* orr = pdcR.data() + (size_t) ti * blockMax;
                for (int i = 0; i < seg; ++i) { rt.dl[(size_t) w] = tl[i]; rt.dr[(size_t) w] = tr[i]; int rp = w - d; if (rp < 0) rp += sz; ol[i] = rt.dl[(size_t) rp]; orr[i] = rt.dr[(size_t) rp]; if (++w >= sz) w = 0; }
                rt.dw = w; tl = ol; tr = orr;
            }
            // fader and pan (constant power, -3 dB at the centre like Logic), smoothed per sample
            const bool audible = ! t.mute && (! anySolo || t.solo);
            float gNow = t.gain, pNow = t.pan;
            if (playingA) for (const auto& ln : t.lanes) { if (ln.pts.empty()) continue; const float x = laneAt (ln, (double) (p0 + seg / 2) / P.spb); if (ln.kind == 0) gNow = x; else if (ln.kind == 1) pNow = x; }
            const double a = (std::clamp ((double) pNow, -1.0, 1.0) + 1.0) * ls::kPi * 0.25;
            const double tgl = audible ? gNow * std::cos (a) * 1.41421356237 * 0.70710678118 : 0.0, tgr = audible ? gNow * std::sin (a) * 1.41421356237 * 0.70710678118 : 0.0;
            auto& s = sm[ti];
            if (! s.init) { s.gl = tgl; s.gr = tgr; s.init = true; }
            float pk = 0;
            for (int i = 0; i < seg; ++i)
            {
                s.gl += (tgl - s.gl) * smoothCoef; s.gr += (tgr - s.gr) * smoothCoef;
                const double l = tl[i] * s.gl, r = tr[i] * s.gr;
                accL[(size_t) (off + i)] += l; accR[(size_t) (off + i)] += r;
                for (const auto& sd : P.sends[(size_t) ti]) { auto* b = P.brt[(size_t) sd.first]; b->l[(size_t) (off + i)] += l * sd.second; b->r[(size_t) (off + i)] += r * sd.second; }
                pk = std::max (pk, (float) std::max (std::fabs (l), std::fabs (r)));
            }
            maxStore (tPeak[ti], pk);
        }
    }

    double sr = 48000; int blockMax = 512; double smoothCoef = 0.005;
    std::shared_ptr<ls::Tables> tables;
    std::mutex mtx;
    std::unordered_map<int, std::unique_ptr<TrackRt>> pool;
    std::unordered_map<int, std::unique_ptr<BusRt>> busPool;
    FxMap fxPool; InstMap instPool;
    std::mutex probeMtx; std::shared_ptr<Fx> probeFx; int pKind = 0, pId = 0, pIdx = 0;
    void resolveProbe()       // mtx is held; the effect instance may be new after a project update
    {
        if (pKind <= 0) return;
        const int64_t key = ((int64_t) pKind << 56) ^ ((int64_t) pId << 16) ^ (int64_t) pIdx;
        auto it = fxPool.find (key); std::lock_guard<std::mutex> pl (probeMtx);
        if (it == fxPool.end() || ! it->second.second || it->second.second->probe() == nullptr) { probeFx.reset(); return; }
        if (probeFx != it->second.second) { if (probeFx) if (auto* o = probeFx->probe()) o->on.store (false); probeFx = it->second.second; }
        probeFx->probe()->on.store (true);
    }
    Project lastProj; bool haveLast = false; std::unordered_map<int, std::array<std::shared_ptr<const WtTable>, 2>> wtTabs; std::unordered_map<int, std::shared_ptr<const Sample>> samples;
    std::vector<std::unique_ptr<Plan>> plans;
    std::atomic<const Plan*> plan { nullptr };
    const Plan* cur = nullptr;
    std::vector<double> accL, accR; std::vector<float> pdcL, pdcR;
    Smooth sm[kMaxTracks];
    double mGain = 1.0;
    // transport
    std::atomic<int> playReq { 0 }, playDelay { 0 }; int delayLeft = 0; std::atomic<bool> seekFlag { false }, panicReq { false }; std::atomic<double> seekReqBeats { 0 };
    std::atomic<bool> isPlaying { false }; std::atomic<double> posBeats { 0 };
    bool playingA = false; int64_t pos = 0;
    // meters
    std::atomic<float> tPeak[kMaxTracks] {}; std::atomic<float> mPeakL { 0 }, mPeakR { 0 };
    std::atomic<float> bPeak[kMaxBuses] {}; std::atomic<int> nBus { 0 }; std::atomic<double> kSum { 0 }; std::atomic<int64_t> procNs { 0 }; std::atomic<float> dspPeak { 0 }; std::chrono::steady_clock::time_point loadAt = std::chrono::steady_clock::now(); std::atomic<int64_t> kCnt { 0 }; KWeight kw;
    // live notes
    LiveEv live[kLive]; std::atomic<unsigned> liveW { 0 }, liveR { 0 };
    // parallel rendering
    int order[kMaxTracks]; float cost[kMaxTracks] {}; unsigned segCount = 0;
    WorkPool workers;  // last member: its threads are stopped first when the renderer is destroyed
};

// Render a project offline (no real-time constraints), e.g. for export or tests.
inline void renderOffline (Project p, double sampleRate, int blockSize, double seconds, std::vector<float>& outL, std::vector<float>& outR, int threads = 0)
{
    Renderer r; r.setThreads (threads); r.prepare (sampleRate, blockSize); r.setProject (std::move (p)); r.play();
    const int total = (int) std::llround (seconds * sampleRate);
    outL.assign ((size_t) total, 0.0f); outR.assign ((size_t) total, 0.0f);
    for (int i = 0; i < total; i += blockSize) { const int k = std::min (blockSize, total - i); r.process (outL.data() + i, outR.data() + i, k); }
}
}
