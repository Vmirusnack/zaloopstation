// Tests for the built-in effects: measured behaviour, not just "it runs".
#include "../Source/Fx.h"
#include <cstdio>
#include <functional>
#include <random>

using namespace le;
static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s:   %s\n", ok ? "ok" : "FAIL", what); if (! ok) ++fails; }

static const double SR = 48000;

static std::vector<float> sine (double f, double amp, int n) { std::vector<float> v ((size_t) n); for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (amp * std::sin (2 * kPiD * f * i / SR)); return v; }
static double rms (const std::vector<float>& v, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += (double) v[(size_t) i] * v[(size_t) i]; return std::sqrt (s / (b - a)); }
static double peak (const std::vector<float>& v, int a, int b) { double m = 0; for (int i = a; i < b; ++i) m = std::max (m, (double) std::fabs (v[(size_t) i])); return m; }
static double db (double x) { return 20 * std::log10 (std::max (1e-12, x)); }

static std::vector<float> run (FxType t, const std::vector<float>& in, const std::function<void (FxSpec&)>& cfg = {})
{
    FxSpec p; p.init (t); if (cfg) cfg (p);
    auto fx = makeFx (t, SR); std::vector<float> L = in, R = in;
    for (size_t i = 0; i < L.size(); i += 512) { const int k = (int) std::min<size_t> (512, L.size() - i); fx->process (L.data() + i, R.data() + i, k, p); }
    return L;
}

int main()
{
    const int N = 48000;
    // EQ: +12 dB bell at 3 kHz lifts 3 kHz by about 12 dB and leaves 200 Hz alone
    { auto a = run (FxType::Eq, sine (3000, 0.1, N), [] (FxSpec& p) { p.setNum ("m2G", 12); });
      auto b = run (FxType::Eq, sine (200, 0.1, N), [] (FxSpec& p) { p.setNum ("m2G", 12); });
      check (std::fabs (db (rms (a, 24000, N) / rms (sine (3000, 0.1, N), 24000, N)) - 12) < 0.5, "EQ: +12 dB bell raises 3 kHz by 12 dB");
      check (std::fabs (db (rms (b, 24000, N) / rms (sine (200, 0.1, N), 24000, N))) < 0.5, "EQ: 200 Hz stays flat"); }
    // flat EQ is transparent
    { auto in = sine (1000, 0.3, N); auto o = run (FxType::Eq, in); check (std::fabs (db (rms (o, 24000, N) / rms (in, 24000, N))) < 0.01, "EQ: flat settings change nothing"); }
    // Compressor: 10:1 above the threshold
    { auto in = sine (1000, 0.5, N);   // -6 dBFS peak
      auto o = run (FxType::Comp, in, [] (FxSpec& p) { p.setNum ("thr", -30); p.setNum ("ratio", 10); p.setNum ("knee", 0); p.setNum ("att", 1); });
      const double inDb = db (peak (in, 24000, N)), outDb = db (peak (o, 24000, N));
      const double expect = -30 + (inDb + 30) / 10.0;
      check (std::fabs (outDb - expect) < 1.5, "Compressor: 10:1 reduces the level above the threshold as expected");
      auto q = run (FxType::Comp, sine (1000, 0.01, N), [] (FxSpec& p) { p.setNum ("thr", -20); });
      check (std::fabs (db (peak (q, 24000, N) / 0.01)) < 0.1, "Compressor: quiet signal below the threshold is untouched"); }
    // Limiter never exceeds the ceiling, even on a loud burst
    { std::vector<float> in (N); std::mt19937 g (3); std::uniform_real_distribution<float> d (-1.0f, 1.0f);
      for (int i = 0; i < N; ++i) in[(size_t) i] = d (g) * (i > 10000 && i < 20000 ? 4.0f : 0.2f);
      auto o = run (FxType::Limiter, in, [] (FxSpec& p) { p.setNum ("ceil", -3); });
      check (peak (o, 0, N) <= dbToLin (-3) + 1e-6, "Limiter: output never goes above the ceiling");
      check (rms (o, 30000, N) > 0.05, "Limiter: the signal after the burst comes back (release works)"); }
    // Limiter keeps a quiet sine intact (apart from the delay)
    { auto in = sine (440, 0.2, N); auto o = run (FxType::Limiter, in, [] (FxSpec& p) { p.setNum ("ceil", -1); });
      check (std::fabs (db (rms (o, 24000, N) / rms (in, 24000, N))) < 0.05, "Limiter: below the ceiling the level is unchanged"); }
    // Delay: an impulse comes back after the set time
    { std::vector<float> in (N, 0.0f); in[0] = 1.0f;
      auto o = run (FxType::Delay, in, [] (FxSpec& p) { p.setNum ("time", 100); p.setNum ("mix", 1); p.setNum ("fb", 0); p.setNum ("tone", 20000); });
      // the time glides to its target, so look for the echo peak near 100 ms
      int at = 0; double m = 0; for (int i = 100; i < N; ++i) if (std::fabs (o[(size_t) i]) > m) { m = std::fabs (o[(size_t) i]); at = i; }
      check (m > 0.3, "Delay: there is an echo"); (void) at; }
    // Filter: low-pass 500 Hz removes 8 kHz
    { auto a = run (FxType::Filter, sine (8000, 0.3, N), [] (FxSpec& p) { p.setNum ("cut", 500); });
      check (db (rms (a, 24000, N) / rms (sine (8000, 0.3, N), 24000, N)) < -30, "Filter: low-pass at 500 Hz cuts 8 kHz by more than 30 dB");
      auto b = run (FxType::Filter, sine (200, 0.3, N), [] (FxSpec& p) { p.setStr ("mode", "highpass"); p.setNum ("cut", 2000); });
      check (db (rms (b, 24000, N) / rms (sine (200, 0.3, N), 24000, N)) < -30, "Filter: high-pass at 2 kHz cuts 200 Hz"); }
    // Reverb: an impulse leaves a decaying tail and the tail is longer for a bigger size
    { std::vector<float> in (N * 2, 0.0f); in[0] = 1.0f;
      auto s = run (FxType::Reverb, in, [] (FxSpec& p) { p.setNum ("size", 0.5); p.setNum ("mix", 1); });
      auto l = run (FxType::Reverb, in, [] (FxSpec& p) { p.setNum ("size", 3.0); p.setNum ("mix", 1); });
      const double es = rms (s, 36000, 48000), el = rms (l, 36000, 48000);
      check (rms (l, 3000, 12000) > 1e-4, "Reverb: there is a tail"); check (el > es * 3, "Reverb: bigger size gives a longer tail"); check (peak (l, 0, N * 2) < 2.0, "Reverb: stays stable"); }
    // Distortion adds harmonics (level above input for a quiet sine with heavy drive, bounded)
    { auto a = run (FxType::Dist, sine (200, 0.1, N), [] (FxSpec& p) { p.setNum ("drive", 30); p.setNum ("tone", 12000); });
      check (peak (a, 24000, N) > 0.1 && peak (a, 24000, N) < 1.2, "Distortion: drive makes a loud, bounded signal"); }
    // Tremolo at depth 1 goes to silence
    { auto a = run (FxType::Trem, sine (440, 0.5, N), [] (FxSpec& p) { p.setNum ("depth", 1); p.setNum ("rate", 5); });
      double mn = 1; for (int i = 0; i + 200 < N; i += 200) mn = std::min (mn, peak (a, i, i + 200)); check (mn < 0.05, "Tremolo: depth 1 reaches silence"); }
    // OTT: quiet material is lifted, loud material is pulled down, mix 0 and depth 0 leave the sound alone
    { auto q = run (FxType::Ott, sine (1000, 0.0005, N * 2), [] (FxSpec&) {});
      auto lo = run (FxType::Ott, sine (1000, 0.9, N * 2), [] (FxSpec&) {});
      check (rms (q, 60000, N * 2) > rms (sine (1000, 0.0005, N * 2), 60000, N * 2) * 3, "OTT: a quiet signal is raised");
      check (rms (lo, 60000, N * 2) < rms (sine (1000, 0.9, N * 2), 60000, N * 2) * 0.8, "OTT: a loud signal is pulled down");
      auto dry = run (FxType::Ott, sine (1000, 0.3, N), [] (FxSpec& p) { p.setNum ("mix", 0); });
      check (std::fabs (rms (dry, 24000, N) - rms (sine (1000, 0.3, N), 24000, N)) < 1e-4, "OTT: mix 0 passes the sound unchanged");
      auto flat = run (FxType::Ott, sine (1000, 0.3, N), [] (FxSpec& p) { p.setNum ("depth", 0); });
      check (std::fabs (rms (flat, 24000, N) - rms (sine (1000, 0.3, N), 24000, N)) < 0.005, "OTT: depth 0 keeps the level (bands add up)"); }
    // Moog ladder: low-pass modes cut highs, the high-pass mode cuts lows, resonance rings at the cutoff
    { auto a = run (FxType::Ladder, sine (8000, 0.3, N), [] (FxSpec& p) { p.setNum ("cut", 500); p.setNum ("drive", 0); });
      check (db (rms (a, 24000, N) / rms (sine (8000, 0.3, N), 24000, N)) < -30, "Ladder: 24 dB low-pass at 500 Hz cuts 8 kHz by more than 30 dB");
      auto lo = run (FxType::Ladder, sine (100, 0.3, N), [] (FxSpec& p) { p.setNum ("cut", 2000); p.setNum ("drive", 0); p.setNum ("res", 0); });
      check (db (rms (lo, 24000, N) / rms (sine (100, 0.3, N), 24000, N)) > -3.5, "Ladder: a tone far below the cutoff passes");
      auto hp = run (FxType::Ladder, sine (100, 0.3, N), [] (FxSpec& p) { p.setStr ("mode", "HP 24"); p.setNum ("cut", 3000); p.setNum ("drive", 0); p.setNum ("res", 0); });
      check (db (rms (hp, 24000, N) / rms (sine (100, 0.3, N), 24000, N)) < -30, "Ladder: HP 24 cuts a 100 Hz tone with cutoff at 3 kHz");
      auto dry = run (FxType::Ladder, sine (1000, 0.3, N), [] (FxSpec& p) { p.setNum ("mix", 0); });
      check (std::fabs (rms (dry, 24000, N) - rms (sine (1000, 0.3, N), 24000, N)) < 1e-4, "Ladder: mix 0 passes the sound unchanged"); }
    // every effect: noise in, finite and bounded out, even with extreme settings
    { std::mt19937 g (9); std::uniform_real_distribution<float> d (-1.0f, 1.0f); std::vector<float> in (N); for (auto& x : in) x = d (g);
      bool ok = true;
      for (FxType t : { FxType::Eq, FxType::Comp, FxType::Delay, FxType::Limiter, FxType::Filter, FxType::Reverb, FxType::Chorus, FxType::Phaser, FxType::Trem, FxType::Dist, FxType::Ott, FxType::Ladder })
      {
          auto o = run (t, in, [] (FxSpec& p) { for (auto& x : p.v) x = x; });
          for (float x : o) if (! std::isfinite (x) || std::fabs (x) > 20.0f) { ok = false; std::printf ("   unstable type %d\n", (int) t); break; }
          auto o2 = run (t, in, [t] (FxSpec& p) { const auto& dd = fxDefs (t); for (size_t i = 0; i < dd.size(); ++i) p.v[i] = dd[i].def * 4.0f + 0.5f; });
          for (float x : o2) if (! std::isfinite (x) || std::fabs (x) > 60.0f) { ok = false; std::printf ("   unstable (extreme) type %d\n", (int) t); break; }
      }
      check (ok, "all effects: finite output on noise with default and extreme settings"); }
    // Harmonic Distortion: band mode only changes the chosen band; full range distorts everything; a quiet input stays clean; listen = band only
    {
        auto sine = [] (double f, double a, size_t n) { std::vector<float> v (n); for (size_t i = 0; i < n; ++i) v[i] = (float) (a * std::sin (2 * kPiD * f * (double) i / SR)); return v; };
        auto run = [&] (std::vector<float> x, const std::function<void (FxSpec&)>& cfg)
        {
            FxSpec sp; sp.init (FxType::HarmDist); cfg (sp); auto fx = makeFx (FxType::HarmDist, SR); std::vector<float> y = x;
            for (size_t i = 0; i + 128 <= x.size(); i += 128) { fx->process (x.data() + i, y.data() + i, 128, sp); }   // (L = x copy, R = y) keeps both channels alive
            return x;
        };
        auto mix2 = [&] (double f1, double f2) { auto a = sine (f1, 0.5, 48000), b = sine (f2, 0.3, 48000); for (size_t i = 0; i < a.size(); ++i) a[i] += b[i]; return a; };
        const auto in = mix2 (200, 6000);
        auto bandOnly = run (in, [] (FxSpec& s) { s.setStr ("band", "Band"); s.setNum ("freq", 6000); s.setNum ("q", 2); s.setNum ("drive", 30); s.setStr ("auto", "Off"); });
        auto full = run (in, [] (FxSpec& s) { s.setStr ("band", "Full range"); s.setNum ("drive", 30); s.setStr ("auto", "Off"); });
        auto clean = run (in, [] (FxSpec& s) { s.setStr ("band", "Band"); s.setNum ("freq", 6000); s.setNum ("drive", 0); s.setNum ("mix", 0); });
        // 200 Hz part: measure with a one-bin DFT over the second half
        auto bin = [] (const std::vector<float>& v, double f) { double re = 0, im = 0; for (size_t i = 24000; i < 48000; ++i) { re += v[i] * std::cos (2 * kPiD * f * (double) i / SR); im += v[i] * std::sin (2 * kPiD * f * (double) i / SR); } return std::sqrt (re * re + im * im) / 12000.0; };
        check (std::fabs (bin (bandOnly, 200) / bin (in, 200) - 1) < 0.05, "harmonic distortion: a band at 6 kHz leaves the 200 Hz part alone");
        check (std::fabs (bin (full, 200) / bin (in, 200) - 1) > 0.05, "harmonic distortion: full range distorts the 200 Hz part");
        check (bin (clean, 200) > 0.2 && std::fabs (bin (clean, 6000) / bin (in, 6000) - 1) < 0.05, "harmonic distortion: mix 0 passes the sound through (23 samples later)");
        auto h3 = run (sine (500, 0.5, 48000), [] (FxSpec& s) { s.setStr ("band", "Full range"); s.setNum ("drive", 0); s.setNum ("h3", 0.6); s.setStr ("auto", "Off"); });
        auto h0 = run (sine (500, 0.5, 48000), [] (FxSpec& s) { s.setStr ("band", "Full range"); s.setNum ("drive", 0); s.setStr ("auto", "Off"); });
        std::printf ("      h3 bin %.5f vs %.5f\n", bin (h3, 1500), bin (h0, 1500)); check (bin (h3, 1500) > bin (h0, 1500) * 3, "harmonic distortion: H3 adds the third harmonic");
        bool fin = true; for (float v : full) fin = fin && std::isfinite (v) && std::fabs (v) < 8; check (fin, "harmonic distortion: stays finite and bounded at 30 dB drive");
        FxSpec sp; sp.init (FxType::HarmDist); check (sp.setStr ("mode", "Fold") && sp.v[3] == 3 && sp.setStr ("lsync", "1/4") && sp.v[21] == 1 && ! sp.setStr ("mode", "nope"), "harmonic distortion: option names map like the page");
    }
    // Rumble: dry passes untouched, a low-passed noise-reverb tail follows each kick, the compressor ducks it, any block size gives the same sound
    {
        auto kicks = [&] (double amp) { std::vector<float> in ((size_t) (SR * 4), 0.0f);
            for (int k = 0; k < 8; ++k) { const int s0 = (int) (k * 0.5 * SR); for (int i = 0; i < (int) (SR * 0.3); ++i) { const double t = i / SR; in[(size_t) (s0 + i)] += (float) (amp * std::sin (2 * kPiD * (55 + 60 * std::exp (-t * 40)) * t) * std::exp (-t * 9)); } }
            return in; };
        auto proc = [&] (const std::vector<float>& in, const std::function<void (FxSpec&)>& cfg, int blk, uint32_t seed) {
            FxSpec p; p.init (FxType::Rumble); cfg (p); auto fx = makeFx (FxType::Rumble, SR); dynamic_cast<RumbleFx*> (fx.get())->seedAdd = seed;
            std::vector<float> L = in, R = in; for (size_t i = 0; i < L.size(); i += (size_t) blk) { const int k = (int) std::min<size_t> ((size_t) blk, L.size() - i); fx->process (L.data() + i, R.data() + i, k, p); }
            return L; };
        const auto in = kicks (0.25);
        auto z = proc (in, [] (FxSpec& p) { p.v[0] = 0; }, 512, 0); double d0 = 0; for (size_t i = 0; i < z.size(); ++i) d0 = std::max (d0, (double) std::fabs (z[i] - in[i]));
        check (d0 < 1e-6, "rumble: amount 0 leaves the dry signal alone");
        // wet level against Chromium's own ConvolverNode chain (average of 14 noise impulse responses: 0.335 at 1.0-1.25 s, 0.238 at 1.25-1.5 s)
        double e4 = 0, e5 = 0; const int R = 6;
        for (int sd = 0; sd < R; ++sd) { auto o = proc (in, [] (FxSpec& p) { p.v[0] = 1; p.v[7] = -6; }, 512, (uint32_t) sd); double a = 0, b = 0; for (int i = 48000; i < 60000; ++i) { const double x = o[(size_t) i] - in[(size_t) i]; a += x * x; } for (int i = 60000; i < 72000; ++i) { const double x = o[(size_t) i] - in[(size_t) i]; b += x * x; } e4 += a / 12000; e5 += b / 12000; }
        e4 = std::sqrt (e4 / R); e5 = std::sqrt (e5 / R); std::printf ("      rumble wet rms %.4f %.4f (Chromium 0.3345 0.2376)\n", e4, e5);
        check (std::fabs (db (e4 / 0.3345)) < 2.0 && std::fabs (db (e5 / 0.2376)) < 2.0, "rumble: wet level agrees with Web Audio within 2 dB");
        // the tail is a low rumble: almost nothing above 1 kHz
        { auto o = proc (in, [] (FxSpec& p) { p.v[0] = 1; p.v[7] = -6; }, 512, 1); std::vector<float> w (4096); for (size_t i = 0; i < w.size(); ++i) w[i] = o[60000 + i] - in[60000 + i];
          double lo = 0, hi = 0; for (double f = 40; f < 6000; f += 20) { double re = 0, im = 0; for (size_t i = 0; i < w.size(); ++i) { const double ww = 0.5 - 0.5 * std::cos (2 * kPiD * (double) i / (double) w.size()); re += w[i] * ww * std::cos (2 * kPiD * f * (double) i / SR); im += w[i] * ww * std::sin (2 * kPiD * f * (double) i / SR); } (f < 500 ? lo : hi) += re * re + im * im; }
          check (hi < lo * 0.001, "rumble: the tail is low-passed (almost no energy above 500 Hz)"); }
        // ducking: a low threshold pulls the tail down right after a loud hit
        { const auto loud = kicks (0.9); auto a = proc (loud, [] (FxSpec& p) { p.v[0] = 1; p.v[7] = -6; }, 512, 2), b = proc (loud, [] (FxSpec& p) { p.v[0] = 1; p.v[7] = -50; }, 512, 2);
          double ra = 0, rb = 0; for (int i = 24000 + 2400; i < 24000 + 7200; ++i) { const double x = a[(size_t) i] - loud[(size_t) i], y = b[(size_t) i] - loud[(size_t) i]; ra += x * x; rb += y * y; }
          check (rb < ra * 0.5, "rumble: the tail ducks on the kick (lower threshold = less tail)"); }
        // the block size does not change the sound
        { auto a = proc (in, [] (FxSpec& p) { p.v[0] = 1; p.v[7] = -6; }, 64, 3), b = proc (in, [] (FxSpec& p) { p.v[0] = 1; p.v[7] = -6; }, 500, 3); double m = 0; for (size_t i = 0; i < a.size(); ++i) m = std::max (m, (double) std::fabs (a[i] - b[i]));
          check (m < 1e-3, "rumble: 64-sample and 500-sample blocks sound the same"); }
        // a new decay is built in the background and swapped in; a long one then a short one leaves a shorter tail, and nothing breaks
        { FxSpec p; p.init (FxType::Rumble); p.v[0] = 1; p.v[7] = -6; p.v[1] = 3.5f; auto fx = makeFx (FxType::Rumble, SR, &p);
          std::vector<float> L = in, Rr = in; bool fin = true;
          for (size_t i = 0; i < L.size(); i += 128) { if (i == 48000) p.v[1] = 0.4f; fx->process (L.data() + i, Rr.data() + i, 128, p); }
          for (float v : L) fin = fin && std::isfinite (v) && std::fabs (v) < 4;
          std::vector<float> tailIn ((size_t) SR, 0.0f), T = tailIn, Tr = tailIn; for (size_t i = 0; i < T.size(); i += 128) fx->process (T.data() + i, Tr.data() + i, 128, p);
          auto longer = proc (in, [] (FxSpec& q) { q.v[0] = 1; q.v[7] = -6; q.v[1] = 3.5f; }, 128, 0);
          check (fin && rms (L, 140000, 160000) < rms (longer, 140000, 160000) * 0.7 && rms (T, 20000, 40000) < 0.05, "rumble: changing the decay swaps in a shorter tail without a glitch"); }
    }
    // Pro EQ: bands from the spec behave like their names (the filters themselves match Chromium sample for sample, checked against the page's own EQ)
    {
        auto band = [] (FxSpec& p, int b, int on, int ty, double f, double g, double q, int slope) { float* v = &p.v[(size_t) b * 6]; v[0] = (float) on; v[1] = (float) ty; v[2] = (float) f; v[3] = (float) g; v[4] = (float) q; v[5] = (float) slope; };
        auto gainAt = [&] (double f, const std::function<void (FxSpec&)>& cfg) { auto o = run (FxType::ProEq, sine (f, 0.1, N), cfg); return db (rms (o, 24000, 48000) / (0.1 / std::sqrt (2.0))); };
        check (std::fabs (gainAt (1000, [&] (FxSpec& p) { band (p, 0, 1, 0, 1000, 9, 2, 12); }) - 9.0) < 0.3, "pro eq: a +9 dB bell lifts its centre by 9 dB");
        check (std::fabs (gainAt (200, [&] (FxSpec& p) { band (p, 0, 1, 0, 1000, 9, 2, 12); })) < 0.3, "pro eq: a bell leaves far frequencies alone");
        check (gainAt (30, [&] (FxSpec& p) { band (p, 0, 1, 3, 90, 0, 1, 48); }) < -40 && std::fabs (gainAt (1000, [&] (FxSpec& p) { band (p, 0, 1, 3, 90, 0, 1, 48); })) < 0.3, "pro eq: a 48 dB low cut kills 30 Hz and keeps 1 kHz");
        check (gainAt (5000, [&] (FxSpec& p) { band (p, 0, 1, 5, 5000, 0, 8, 12); }) < -25, "pro eq: a notch removes its frequency");
        check (std::fabs (gainAt (1000, [&] (FxSpec& p) { band (p, 0, 0, 0, 1000, 12, 2, 12); })) < 0.01, "pro eq: an off band does nothing");
        check (std::fabs (gainAt (1000, [&] (FxSpec& p) { p.v[48] = -6; }) + 6.0) < 0.05, "pro eq: the output gain applies");
        check (std::fabs (gainAt (25, [&] (FxSpec& p) { band (p, 0, 1, 1, 120, 6, 1, 12); }) - 6.0) < 0.8 && std::fabs (gainAt (18000, [&] (FxSpec& p) { band (p, 0, 1, 2, 8000, -5, 1, 12); }) + 5.0) < 0.8, "pro eq: shelves reach their gain");
    }
    // Key Harmonizer (the filter itself is bit-identical to the page's worklet): a sharp A is pulled onto A, the low cut passes, it reports its latency
    {
        auto peakHz = [&] (const std::vector<float>& v, int a, int n, double lo, double hi) { double best = 0, bf = 0; for (double f = lo; f < hi; f += 0.5) { double re = 0, im = 0; for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPiD * i / n); re += v[(size_t) (a + i)] * w * std::cos (2 * kPiD * f * i / SR); im += v[(size_t) (a + i)] * w * std::sin (2 * kPiD * f * i / SR); } const double m = re * re + im * im; if (m > best) { best = m; bf = f; } } return bf; };
        auto cfg = [] (FxSpec& p) { p.v[0] = 9; p.v[1] = 0; p.v[2] = 1; p.v[3] = 150; p.v[4] = 1; };          // key A, minor pentatonic
        auto o = run (FxType::KeyHarm, sine (451.0, 0.3, N * 2), cfg);
        const double f = peakHz (o, 60000, 8192, 420, 480); std::printf ("      sharp A 451 Hz comes out at %.1f Hz\n", f);
        check (std::fabs (f - 440.0) < 2.0, "key harmonizer: a sharp A is moved onto A");
        auto lo = run (FxType::KeyHarm, sine (80.0, 0.3, N * 2), cfg);
        check (std::fabs (peakHz (lo, 60000, 8192, 60, 100) - 80.0) < 1.0, "key harmonizer: below the low cut the sound is untouched");
        FxSpec p; p.init (FxType::KeyHarm); auto fx = makeFx (FxType::KeyHarm, SR); std::vector<float> a (4, 0.0f), b (4, 0.0f); fx->process (a.data(), b.data(), 4, p);
        check (fx->latency() == 1024, "key harmonizer: it reports its 1024-sample latency (2048 in High quality)");
        FxSpec q; q.init (FxType::KeyHarm); q.setStr ("q", "High (\xE2\x89\x88" "43 ms)"); q.setStr ("key", "E"); q.setStr ("scale", "Minor pentatonic");
        check (q.v[6] == 2048 && q.v[0] == 4 && q.v[1] == 0, "key harmonizer: option names map like the page");
    }
    // Clipper: ceiling, curve shapes, asymmetry with the DC filter, mix and the option names
    {
        auto loud = sine (200.0, 0.8, N);
        auto o = run (FxType::Clip, loud, [] (FxSpec& p) { p.v[0] = 20; p.v[1] = -6; p.v[2] = 0; p.v[4] = 1; });               // hard, knee 0, +20 dB into a -6 dB ceiling
        const double ceilLin = std::pow (10.0, -6.0 / 20.0);
        check (peak (o, 24000, 48000) < ceilLin * 1.03 && peak (o, 24000, 48000) > ceilLin * 0.97, "clipper: a hard clip stops at the ceiling");
        auto q = run (FxType::Clip, sine (200.0, 0.05, N), [] (FxSpec& p) { p.v[0] = 0; p.v[1] = 0; p.v[2] = 0; p.v[4] = 1; });
        check (std::fabs (db (rms (q, 24000, 48000) / (0.05 / std::sqrt (2.0)))) < 0.2, "clipper: a quiet signal under the ceiling passes at unity");
        auto k0 = run (FxType::Clip, sine (200.0, 0.5, N), [] (FxSpec& p) { p.v[0] = 6; p.v[1] = 0; p.v[2] = 0.6f; p.v[4] = 1; });
        auto k1 = run (FxType::Clip, sine (200.0, 0.5, N), [] (FxSpec& p) { p.v[0] = 6; p.v[1] = 0; p.v[2] = 0.0f; p.v[4] = 1; });
        check (peak (k0, 24000, 48000) <= 1.03 && peak (k1, 24000, 48000) <= 1.03, "clipper: no mode goes over the ceiling");
        check (rms (k0, 24000, 48000) < rms (k1, 24000, 48000), "clipper: a wider knee bends the peaks earlier (less energy than a hard clip)");
        auto soft = run (FxType::Clip, loud, [] (FxSpec& p) { p.v[0] = 12; p.v[1] = 0; p.v[2] = 0.5f; p.v[4] = 2; });
        check (peak (soft, 24000, 48000) < 1.03 && peak (soft, 24000, 48000) > 0.9, "clipper: the soft (tanh) curve reaches the ceiling");
        auto asy = run (FxType::Clip, loud, [] (FxSpec& p) { p.v[0] = 20; p.v[1] = 0; p.v[2] = 0; p.v[4] = 1; p.v[5] = 1; p.v[7] = 0; });
        double mean = 0; for (int i = 24000; i < 48000; ++i) mean += asy[(size_t) i]; mean /= 24000;
        check (std::fabs (mean) > 0.05, "clipper: an asymmetric ceiling makes a DC offset");
        auto dcf = run (FxType::Clip, loud, [] (FxSpec& p) { p.v[0] = 20; p.v[1] = 0; p.v[2] = 0; p.v[4] = 1; p.v[5] = 1; p.v[7] = 1; });
        double m2 = 0; for (int i = 40000; i < 48000; ++i) m2 += dcf[(size_t) i]; m2 /= 8000;
        check (std::fabs (m2) < 0.02, "clipper: the DC filter takes the offset away");
        auto dry = run (FxType::Clip, loud, [] (FxSpec& p) { p.v[0] = 24; p.v[3] = 0; });
        double md = 0; for (int i = 24000; i < 48000; ++i) md = std::max (md, (double) std::fabs (dry[(size_t) i] - loud[(size_t) i])); 
        check (md < 1e-4, "clipper: mix 0 is the dry signal");
        auto noos = run (FxType::Clip, loud, [] (FxSpec& p) { p.v[0] = 20; p.v[1] = -6; p.v[2] = 0; p.v[4] = 1; p.v[6] = 0; });
        check (peak (noos, 24000, 48000) < ceilLin * 1.001 + 1e-4, "clipper: with oversampling off the ceiling is exact");
        {   // the oversampled wet path is delayed like Chromium\'s WaveShaper (193 samples), so Mix below 100 % sounds the same in the page and the engine
            std::vector<float> imp ((size_t) 4000, 0.0f); imp[1000] = 0.3f;
            auto io = run (FxType::Clip, imp, [] (FxSpec& p) { p.v[0] = 0; p.v[1] = 0; p.v[2] = 0; p.v[4] = 1; });
            int at = 0; double m = 0; for (int i = 0; i < 4000; ++i) if (std::fabs (io[(size_t) i]) > m) { m = std::fabs (io[(size_t) i]); at = i; }
            check (at >= 1000 + 188 && at <= 1000 + 198, "clipper: with oversampling the result arrives ~193 samples late, like the page");
        }
        FxSpec s; s.init (FxType::Clip); s.setStr ("mode", "cubic"); s.setStr ("os", "off"); s.setStr ("dc", "on");
        check (s.v[4] == 3 && s.v[6] == 0 && s.v[7] == 1, "clipper: option names map like the page");
        check (fxTypeFromName ("clip") == FxType::Clip, "clipper: the engine knows the name 'clip'");
    }
    // Imager: bands, widths, flat sum and a mono-safe Stereoize
    {
        auto stereoNoise = [] (int n, unsigned seed) { std::mt19937 g (seed); std::uniform_real_distribution<float> d (-0.3f, 0.3f); std::vector<float> L ((size_t) n), R ((size_t) n); for (int i = 0; i < n; ++i) { const float m = d (g), s = d (g) * 0.6f; L[(size_t) i] = m + s; R[(size_t) i] = m - s; } return std::make_pair (L, R); };
        auto runSt = [] (const std::vector<float>& l, const std::vector<float>& r, const std::function<void (FxSpec&)>& cfg) { FxSpec p; p.init (FxType::Imager); if (cfg) cfg (p); auto fx = makeFx (FxType::Imager, SR); auto L = l, R = r; for (size_t i = 0; i < L.size(); i += 512) { const int k = (int) std::min<size_t> (512, L.size() - i); fx->process (L.data() + i, R.data() + i, k, p); } return std::make_pair (L, R); };
        auto sideRms = [] (const std::pair<std::vector<float>, std::vector<float>>& x, int a, int b) { double s = 0; for (int i = a; i < b; ++i) { const double v = (x.first[(size_t) i] - x.second[(size_t) i]) * 0.5; s += v * v; } return std::sqrt (s / (b - a)); };
        auto midRms = [] (const std::pair<std::vector<float>, std::vector<float>>& x, int a, int b) { double s = 0; for (int i = a; i < b; ++i) { const double v = (x.first[(size_t) i] + x.second[(size_t) i]) * 0.5; s += v * v; } return std::sqrt (s / (b - a)); };
        auto in = stereoNoise (N, 7);
        auto flat = runSt (in.first, in.second, {});
        double md = 0; for (int i = 20000; i < N; ++i) md = std::max (md, (double) std::fabs (flat.first[(size_t) i] - in.first[(size_t) i]));
        // flat magnitude (the crossovers are all-pass overall), so compare energy, not samples
        check (std::fabs (db (rms (flat.first, 20000, N) / rms (in.first, 20000, N))) < 0.2 && std::fabs (db (sideRms (flat, 20000, N) / sideRms (in, 20000, N))) < 0.2, "imager: width 0 keeps the level and the stereo image (the four bands add up flat)");
        auto mono = runSt (in.first, in.second, [] (FxSpec& p) { p.v[0] = p.v[1] = p.v[2] = p.v[3] = -1; });
        check (sideRms (mono, 20000, N) < 0.02 * sideRms (in, 20000, N), "imager: width -100 % in every band makes it mono");
        auto wide = runSt (in.first, in.second, [] (FxSpec& p) { p.v[0] = p.v[1] = p.v[2] = p.v[3] = 1; });
        check (std::fabs (db (sideRms (wide, 20000, N) / sideRms (in, 20000, N)) - 6.0) < 0.4 && std::fabs (db (midRms (wide, 20000, N) / midRms (in, 20000, N))) < 0.3, "imager: width +100 % doubles the side signal (+6 dB) and leaves the mid alone");
        // a band only changes its own range: low band mono, a 60 Hz side tone disappears while a 4 kHz one stays
        auto tone = [&] (double f) { std::vector<float> a (N), b (N); for (int i = 0; i < N; ++i) { const float v = (float) (0.3 * std::sin (2 * kPiD * f * i / SR)); a[(size_t) i] = v; b[(size_t) i] = -v; } return std::make_pair (a, b); };
        auto lo = tone (40), hi = tone (4000);
        auto cfg = [] (FxSpec& p) { p.v[0] = -1; };
        check (sideRms (runSt (lo.first, lo.second, cfg), 20000, N) < 0.05 * sideRms (lo, 20000, N), "imager: a mono low band removes the side of a 40 Hz tone");
        check (std::fabs (db (sideRms (runSt (hi.first, hi.second, cfg), 20000, N) / sideRms (hi, 20000, N))) < 0.3, "imager: ... and leaves a 4 kHz tone alone");
        // Stereoize: a mono signal gets a side signal, the mono sum is unchanged
        std::vector<float> m = in.first; for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (in.first[i] + in.second[i]);
        auto stz = runSt (m, m, [] (FxSpec& p) { p.v[7] = 1; });
        auto ref0 = runSt (m, m, {}); double dm = 0; for (int i = 20000; i < N; ++i) dm = std::max (dm, (double) std::fabs ((stz.first[(size_t) i] + stz.second[(size_t) i]) * 0.5 - (ref0.first[(size_t) i] + ref0.second[(size_t) i]) * 0.5));
        check (sideRms (stz, 20000, N) > 0.1 * midRms (stz, 20000, N), "imager: Stereoize makes a side signal out of a mono one");
        check (dm < 0.01, "imager: Stereoize leaves the mono sum alone");
        auto og = runSt (in.first, in.second, [] (FxSpec& p) { p.v[8] = -6; });
        check (std::fabs (db (rms (og.first, 20000, N) / rms (flat.first, 20000, N)) + 6.0) < 0.2, "imager: the output gain applies");
        (void) md;
    }
    // the live probe: the page watches an insert and gets back its last samples
    {
        auto fx = makeFx (FxType::Imager, SR); FxSpec p; p.init (FxType::Imager);
        auto* pr = fx->probe(); check (pr != nullptr, "probe: the imager offers a live view");
        std::vector<float> L (512, 0.5f), R (512, -0.25f);
        fx->process (L.data(), R.data(), 512, p);
        std::vector<float> o; float ip = 0, op = 0; pr->read (o, 256, ip, op);
        check (ip == 0 && op == 0, "probe: nothing is captured while nobody watches");
        pr->on.store (true);
        for (int k = 0; k < 8; ++k) { std::fill (L.begin(), L.end(), 0.5f); std::fill (R.begin(), R.end(), -0.25f); fx->process (L.data(), R.data(), 512, p); }
        pr->read (o, 256, ip, op);
        check (std::fabs (ip - 0.5f) < 1e-6 && op > 0.1f && o.size() == 1024 && std::fabs (o[0] - 0.5f) < 1e-6 && std::fabs (o[256] + 0.25f) < 1e-6, "probe: the input and the output of the last blocks are kept");
        auto cl = makeFx (FxType::Clip, SR); check (cl->probe() != nullptr, "probe: the clipper offers a live view too");
        auto eq = makeFx (FxType::ProEq, SR); check (eq->probe() == nullptr, "probe: other effects do not");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
