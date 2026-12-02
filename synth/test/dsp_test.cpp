// Standalone checks for the Cosmix engine (no JUCE).  g++ -O2 -std=c++17 dsp_test.cpp -o dsp_test && ./dsp_test [wavetable.wav ...]
#include "../Source/Dsp.h"
#include <cstdio>
#include <fstream>
#include <iterator>

static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); ++fails; } else std::printf("ok:   %s\n", msg); } while (0)

static double rms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) (b - a)); }
static bool finite (const std::vector<float>& v, float lim = 8.0f) { for (float x : v) if (! std::isfinite (x) || std::fabs (x) > lim) return false; return true; }

static std::vector<float> renderNote (ls::Synth& s, ls::P& p, int note, double secs, int block = 256)
{
    const int n = (int) (secs * 48000);
    std::vector<float> L ((size_t) n), R ((size_t) n);
    s.noteOn (note, 1.0f, p);
    for (int i = 0; i < n; i += block) { const int k = std::min (block, n - i); s.render (L.data() + i, R.data() + i, k, p); }
    s.noteOff (note);
    return L;
}

// brightness proxy: mean absolute sample-to-sample difference relative to level
static double bright (const std::vector<float>& v, size_t a, size_t b) { double d = 0, e = 0; for (size_t i = a + 1; i < b; ++i) { d += std::fabs (v[i] - v[i - 1]); e += std::fabs (v[i]); } return d / std::max (1e-9, e); }

int main (int argc, char** argv)
{
    // 1. built-in sound still works
    { ls::Synth s; s.prepare (48000); ls::P p; auto o = renderNote (s, p, 48, 0.5);
      CHECK (finite (o) && rms (o, 4800, 20000) > 0.05, "built-in saw table renders audio"); }

    // 2. synthetic 40-frame table with Serum "clm " chunk through the WAV reader
    {
        const int nf = 40, fs = 2048;
        std::vector<float> pcm; for (int f = 0; f < nf; ++f) for (int i = 0; i < fs; ++i) { const double ph = (double) i / fs, t = f / (double) (nf - 1); pcm.push_back ((float) (std::sin (2 * ls::kPi * ph) * (1 - t) + std::sin (2 * ls::kPi * 9 * ph) * t * 0.7)); }
        std::vector<uint8_t> w; auto put32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) w.push_back ((uint8_t) (v >> (8 * i))); }; auto put16 = [&] (uint16_t v) { w.push_back ((uint8_t) v); w.push_back ((uint8_t) (v >> 8)); };
        const char* clm = "<!>2048 00000000 wav"; const uint32_t clmLen = 20, dl = (uint32_t) pcm.size() * 4;
        w.insert (w.end(), { 'R','I','F','F' }); put32 (4 + 8 + 16 + 8 + clmLen + 8 + dl); w.insert (w.end(), { 'W','A','V','E' });
        w.insert (w.end(), { 'f','m','t',' ' }); put32 (16); put16 (3); put16 (1); put32 (44100); put32 (44100 * 4); put16 (4); put16 (32);
        w.insert (w.end(), { 'c','l','m',' ' }); put32 (clmLen); for (uint32_t i = 0; i < clmLen; ++i) w.push_back ((uint8_t) clm[i]);
        w.insert (w.end(), { 'd','a','t','a' }); put32 (dl); for (float f : pcm) { uint32_t u; std::memcpy (&u, &f, 4); put32 (u); }
        ls::WavData wd; CHECK (ls::parseWav (w.data(), w.size(), wd), "float32 wav with clm chunk parses");
        CHECK (wd.frameSize == 2048 && wd.mono.size() == pcm.size(), "frame size and length read");
        int got = 0; auto fr = ls::framesFromAudio (wd.mono, wd.frameSize, got); CHECK (got == nf, "40 frames kept");
        ls::Synth s; s.prepare (48000);
        s.bank().setCustom (0, ls::buildTableSet (fr.data(), got, "synthetic"));
        CHECK (s.bank().get (4)->frames == 40, "custom slot published with 40 frames");
        ls::P p; p.a.table = 4; p.a.pos = 0.0f; auto lo = renderNote (s, p, 48, 0.4);
        p.a.pos = 1.0f; auto hi = renderNote (s, p, 48, 0.4);
        CHECK (finite (lo) && finite (hi), "custom table output is finite");
        CHECK (bright (hi, 9600, 19000) > bright (lo, 9600, 19000) * 2.5, "position morphs to the bright frame");
    }

    // 3. LFO -> cutoff modulation changes the sound over time
    {
        ls::Synth s; s.prepare (48000); ls::P p; p.cut = 900; p.res = 0.3f; p.as = 1.0f;
        p.lfo[0].shape = 0; p.lfo[0].rate = 3.0f; p.mod[0].src = 1; p.mod[0].dst = 6; p.mod[0].amt = 0.8f;
        auto o = renderNote (s, p, 36, 1.5);
        double mn = 1e9, mx = 0; for (size_t a = 4800; a + 2400 < o.size(); a += 2400) { const double b = bright (o, a, a + 2400); mn = std::min (mn, b); mx = std::max (mx, b); }
        CHECK (finite (o), "LFO render finite");
        std::printf ("      modulated swing %.2f\n", mx / mn);
        ls::Synth s2; s2.prepare (48000); ls::P q = p; q.mod[0].amt = 0; auto o2 = renderNote (s2, q, 36, 1.5);
        double mn2 = 1e9, mx2 = 0; for (size_t a = 4800; a + 2400 < o2.size(); a += 2400) { const double b = bright (o2, a, a + 2400); mn2 = std::min (mn2, b); mx2 = std::max (mx2, b); }
        std::printf ("      unmodulated swing %.2f\n", mx2 / mn2);
        CHECK (mx / mn > 1.5 * (mx2 / mn2) && mx / mn > 1.5, "LFO modulates the filter far more than the unmodulated sound moves");
    }

    // 4. position and pitch destinations, sync LFO, S&H
    {
        ls::Synth s; s.prepare (44100); ls::P p; p.a.table = 0; p.bpm = 140; p.lfo[1].shape = 4; p.lfo[1].sync = true; p.lfo[1].div = 6;
        p.mod[0].src = 2; p.mod[0].dst = 1; p.mod[0].amt = 1.0f; p.mod[1].src = 9; p.mod[1].dst = 3; p.mod[1].amt = 0.1f; p.mod[2].src = 7; p.mod[2].dst = 10; p.mod[2].amt = 0.5f;
        auto o = renderNote (s, p, 60, 1.0); CHECK (finite (o) && rms (o, 4800, 40000) > 0.02, "S&H, key and random sources render");
    }

    // 5. many voices + stress block sizes, no NaN
    {
        ls::Synth s; s.prepare (48000); ls::P p; p.a.uni = 7; p.b.level = 1; p.b.uni = 7; p.b.table = 3; p.dist = 0.6f;
        for (int i = 0; i < 20; ++i) s.noteOn (36 + i * 2, 1.0f, p);
        std::vector<float> L (4096), R (4096); bool ok = true;
        for (int b : { 1, 7, 64, 333, 4096 }) { s.render (L.data(), R.data(), b, p); for (int i = 0; i < b; ++i) if (! std::isfinite (L[(size_t) i]) || std::fabs (L[(size_t) i]) > 4.01f) ok = false; }
        CHECK (ok, "20 notes, odd block sizes: finite and bounded");
    }

    // 5b. new sound-shaping: warp modes, FM, second filter, macros, envelope 3
    {
        auto diff = [] (const std::vector<float>& a, const std::vector<float>& b) { double d = 0; for (size_t i = 4800; i < a.size() && i < b.size(); ++i) d += std::fabs ((double) a[i] - b[i]); return d; };
        ls::P base; base.a.table = 0; base.a.pos = 0.0f; base.b.level = 0; base.cut = 20000.f;
        ls::Synth s0; s0.prepare (48000); auto ref = renderNote (s0, base, 48, 0.6);
        for (int m = 1; m <= 5; ++m)
        {
            ls::Synth s; s.prepare (48000); ls::P p = base; p.a.warpMode = m; p.a.warp = 0.7f; auto o = renderNote (s, p, 48, 0.6);
            char msg[64]; std::snprintf (msg, sizeof msg, "warp mode %d changes the sound and stays finite", m);
            CHECK (finite (o) && diff (o, ref) > 20.0 && rms (o, 4800, 20000) > 0.02, msg);
        }
        { ls::Synth s; s.prepare (48000); ls::P p = base; p.b.level = 0; p.b.oct = 1; p.fm = 0.8f; auto o = renderNote (s, p, 48, 0.6);
          CHECK (finite (o) && diff (o, ref) > 20.0, "FM from oscillator B changes oscillator A"); }
        { ls::Synth s; s.prepare (48000); ls::P p = base; p.f2type = 1; p.f2cut = 300.f; p.f2res = 0.3f; auto o = renderNote (s, p, 60, 0.6);
          ls::Synth sr; sr.prepare (48000); auto r2 = renderNote (sr, base, 60, 0.6);
          CHECK (finite (o) && bright (o, 4800, 20000) < bright (r2, 4800, 20000) * 0.8, "second filter darkens the sound"); }
        { ls::Synth s; s.prepare (48000); ls::P p = base; p.macro[0] = 1.0f; p.mod[0].src = 10; p.mod[0].dst = 6; p.mod[0].amt = -0.9f; auto o = renderNote (s, p, 60, 0.6);
          ls::Synth sr; sr.prepare (48000); auto r2 = renderNote (sr, base, 60, 0.6);
          CHECK (finite (o) && bright (o, 4800, 20000) < bright (r2, 4800, 20000) * 0.8, "macro 1 routed to cutoff closes the filter"); }
        { ls::Synth s; s.prepare (48000); ls::P p = base; p.e3a = 0.001f; p.e3d = 0.15f; p.e3s = 0.f; p.mod[0].src = 14; p.mod[0].dst = 6; p.mod[0].amt = -1.0f; auto o = renderNote (s, p, 48, 0.8);
          const double early = bright (o, 1000, 3000), late = bright (o, 24000, 36000);
          CHECK (finite (o) && late > early * 1.3, "envelope 3 sweeps the cutoff down then lets it recover"); }
    }

    // 5c. oscillator C
    {
        ls::P base; base.a.level = 0; base.b.level = 0; base.c.table = 0; base.c.pos = 0.f;
        ls::Synth s0; s0.prepare (48000); auto silent = renderNote (s0, base, 48, 0.4);
        CHECK (rms (silent, 4800, 15000) < 1e-4, "oscillator C is off by default and silent when A and B are off");
        ls::Synth s1; s1.prepare (48000); ls::P p = base; p.c.level = 1.f; auto o = renderNote (s1, p, 48, 0.4);
        CHECK (finite (o) && rms (o, 4800, 15000) > 0.05, "oscillator C alone makes sound");
        ls::Synth s2; s2.prepare (48000); ls::P q = base; q.c.level = 0.f; q.mod[0].src = 10; q.mod[0].dst = 17; q.mod[0].amt = 1.f; q.macro[0] = 1.f;
        auto o2 = renderNote (s2, q, 48, 0.4); CHECK (finite (o2) && rms (o2, 4800, 15000) > 0.05, "macro to C level opens oscillator C");
        ls::Synth s3; s3.prepare (48000); ls::P w = p; w.c.warpMode = 1; w.c.warp = 0.8f; auto o3 = renderNote (s3, w, 48, 0.4);
        double d = 0; for (size_t i = 4800; i < o.size(); ++i) d += std::fabs ((double) o[i] - o3[i]);
        CHECK (finite (o3) && d > 20.0, "oscillator C warp changes the sound");
    }

    // 5d. effect rack
    {
        ls::P base; base.a.table = 0; base.a.pos = 0.f;
        auto tail = [] (ls::Synth& s, ls::P& p) { std::vector<float> L (48000), R (48000); s.noteOn (60, 1.0f, p); for (int i = 0; i < 4800; i += 256) s.render (L.data() + i, R.data() + i, 256, p); s.noteOff (60);
            for (int i = 4864; i < 48000 - 256; i += 256) s.render (L.data() + i, R.data() + i, 256, p); return L; };
        ls::Synth s0; s0.prepare (48000); auto dry = tail (s0, base);
        double dryTail = rms (dry, 30000, 46000);
        ls::Synth s1; s1.prepare (48000); ls::P r = base; r.rack[0].type = 5; r.rack[0].p[0] = 0.8f; r.rack[0].p[3] = 0.7f; auto wet = tail (s1, r);
        CHECK (finite (wet) && rms (wet, 30000, 46000) > dryTail * 5 + 1e-4, "reverb slot keeps a tail after the note has ended");
        ls::Synth s2; s2.prepare (48000); ls::P d = base; d.rack[1].type = 4; d.rack[1].p[0] = 0.2f; d.rack[1].p[1] = 0.6f; d.rack[1].p[2] = 0.6f; auto dl = tail (s2, d);
        CHECK (finite (dl) && rms (dl, 30000, 46000) > dryTail * 5 + 1e-4, "delay slot repeats the sound");
        bool ok = true; for (int t = 0; t < ls::kRackTypes; ++t) { ls::Synth s; s.prepare (48000); ls::P q = base; q.rack[2].type = t; q.rack[3].type = (t + 3) % ls::kRackTypes; for (float& x : q.rack[2].p) x = 0.9f; auto o = renderNote (s, q, 48, 0.4); if (! finite (o, 6.0f)) ok = false; }
        CHECK (ok, "every effect type renders finite sound");
        ls::Synth s3; s3.prepare (48000); ls::P sw = base; std::vector<float> L (4800), R (4800); s3.noteOn (60, 1.0f, sw); bool fin = true;
        for (int t = 0; t < 40; ++t) { sw.rack[0].type = t % ls::kRackTypes; s3.render (L.data(), R.data(), 256, sw); for (int i = 0; i < 256; ++i) if (! std::isfinite (L[(size_t) i])) fin = false; }
        CHECK (fin, "switching effect types while playing stays finite");
    }

    // 5e. drawn LFO shape
    {
        ls::P p; p.a.table = 0; p.a.pos = 0.f; p.cut = 20000.f; p.lfo[0].shape = 5; p.lfo[0].rate = 4.f;
        for (int k = 0; k < ls::kLfoPts; ++k) p.lfo[0].pts[k] = k < 8 ? 1.f : -1.f;
        p.mod[0].src = 1; p.mod[0].dst = 6; p.mod[0].amt = -1.f;
        ls::Synth s; s.prepare (48000); auto o = renderNote (s, p, 48, 1.0);
        double mn = 1e9, mx = 0; for (size_t a = 4800; a + 1200 < o.size(); a += 1200) { const double b = bright (o, a, a + 1200); mn = std::min (mn, b); mx = std::max (mx, b); }
        CHECK (finite (o) && mx / mn > 1.25, "a drawn square-like LFO shape modulates the cutoff in two clear steps");
        ls::P q = p; for (float& x : q.lfo[0].pts) x = 0.f; ls::Synth s2; s2.prepare (48000); auto o2 = renderNote (s2, q, 48, 1.0);
        double mn2 = 1e9, mx2 = 0; for (size_t a = 4800; a + 1200 < o2.size(); a += 1200) { const double b = bright (o2, a, a + 1200); mn2 = std::min (mn2, b); mx2 = std::max (mx2, b); }
        std::printf ("      drawn %.2f flat %.2f\n", mx / mn, mx2 / mn2); CHECK (finite (o2) && mx / mn > 1.3 * (mx2 / mn2), "a flat drawn shape moves the sound much less than a drawn square");
    }

    // 5f. sub shapes and noise
    {
        ls::P base; base.a.level = 0; base.b.level = 0; base.c.level = 0;
        auto run = [&] (ls::P q, int note = 48) { ls::Synth s; s.prepare (48000); return renderNote (s, q, note, 0.5); };
        ls::P ps = base; ps.sub = 1.f; auto sine = run (ps);
        CHECK (finite (sine) && rms (sine, 4800, 20000) > 0.05, "sub oscillator alone makes sound");
        bool allOk = true, differ = true;
        for (int sh = 0; sh < 4; ++sh) { ls::P q = ps; q.subShape = sh; auto o = run (q); if (! finite (o) || rms (o, 4800, 20000) < 0.05) allOk = false;
            if (sh > 0) { double d = 0; for (size_t i = 4800; i < 20000; ++i) d += std::fabs ((double) o[i] - sine[i]); if (d < 100.0) differ = false; } }
        CHECK (allOk && differ, "sub shapes (triangle, saw, square) render and differ from the sine");
        ls::P q2 = ps; q2.subOct = 1; auto o2 = run (q2);
        auto zc = [] (const std::vector<float>& v) { int n = 0; for (size_t i = 5000; i + 1 < 20000; ++i) if (v[i] <= 0 && v[i + 1] > 0) ++n; return n; };
        CHECK (zc (o2) * 1.6 < zc (sine), "sub octave -2 runs an octave lower than -1");
        ls::P pn = base; pn.noise = 1.f;
        double rw = 0, rp = 0, rb = 0; double bw = 0, bp = 0, bb = 0;
        for (int t = 0; t < 3; ++t) { ls::P q = pn; q.noiseType = t; auto o = run (q); CHECK (finite (o) && rms (o, 4800, 20000) > 0.02, "noise type renders audible, finite sound");
            (t == 0 ? rw : t == 1 ? rp : rb) = rms (o, 4800, 20000); (t == 0 ? bw : t == 1 ? bp : bb) = bright (o, 4800, 20000); }
        CHECK (bw > bp && bp > bb, "white noise is brighter than pink, pink brighter than brown");
        ls::P pt = pn; pt.noiseTone = 400.f; auto dark = run (pt), open = run (pn);
        CHECK (bright (dark, 4800, 20000) < bright (open, 4800, 20000) * 0.5, "noise tone closes the noise");
        ls::P pm = pn; pm.noiseWidth = 0.f; ls::Synth sm; sm.prepare (48000); std::vector<float> L (4800), R (4800); sm.noteOn (48, 1.f, pm); sm.render (L.data(), R.data(), 4800, pm);
        double dm = 0; for (size_t i = 100; i < 4800; ++i) dm += std::fabs ((double) L[i] - R[i]);
        ls::P pw = pn; ls::Synth sw; sw.prepare (48000); sw.noteOn (48, 1.f, pw); sw.render (L.data(), R.data(), 4800, pw); double dw = 0; for (size_t i = 100; i < 4800; ++i) dw += std::fabs ((double) L[i] - R[i]);
        CHECK (dm < 1e-3 && dw > 1.0, "noise width 0 is mono, width 1 is stereo");
        ls::P pk = base; pk.mod[0].src = 10; pk.mod[0].dst = 19; pk.mod[0].amt = 1.f; pk.macro[0] = 1.f; auto om = run (pk);
        CHECK (finite (om) && rms (om, 4800, 20000) > 0.02, "a macro routed to noise level opens the noise");
    }

    // 6. real files given on the command line
    for (int a = 1; a < argc; ++a)
    {
        std::ifstream f (argv[a], std::ios::binary); std::vector<uint8_t> b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
        ls::WavData wd; const bool ok = ls::parseWav (b.data(), b.size(), wd); int nf = 0; std::vector<float> fr; if (ok) fr = ls::framesFromAudio (wd.mono, wd.frameSize, nf);
        std::printf ("file %s: parsed=%d fs=%d frames=%d\n", argv[a], (int) ok, wd.frameSize, nf);
        if (! ok || nf < 1) { ++fails; continue; }
        ls::Synth s; s.prepare (48000); s.bank().setCustom (1, ls::buildTableSet (fr.data(), nf, "file"));
        ls::P p; p.a.table = 5; p.a.pos = 0.5f; p.a.uni = 3; p.dist = 0.3f; auto o = renderNote (s, p, 40, 0.5);
        CHECK (finite (o, 4.0f) && rms (o, 4800, 20000) > 0.02, "real table renders audible, finite sound");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
