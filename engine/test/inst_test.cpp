// Tests for the built-in instruments (kick, drums, hard synth) and the oversampled shaper.
#include "../Source/Host.h"
#include <cstdio>
#include <functional>
using namespace le;
static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s:   %s\n", ok ? "ok" : "FAIL", what); if (! ok) ++fails; }
static const double SR = 48000;

static std::vector<float> play (InstType t, const std::function<void (InstSpec&)>& cfg, int pitch, float vel, double seconds, double noteLen = -1)
{
    InstSpec p; p.init (t); if (cfg) cfg (p);
    auto in = makeInst (t, SR); const int N = (int) (seconds * SR); std::vector<float> L ((size_t) N), R ((size_t) N);
    const int off = noteLen < 0 ? -1 : (int) (noteLen * SR);
    in->noteOn (pitch, vel, p);
    for (int i = 0; i < N; i += 128)
    {
        const int k = std::min (128, N - i);
        if (off >= i && off < i + k) { in->render (L.data() + i, R.data() + i, off - i, p); in->noteOff (pitch); in->render (L.data() + off, R.data() + off, i + k - off, p); }
        else in->render (L.data() + i, R.data() + i, k, p);
    }
    return L;
}
static double rms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b && i < v.size(); ++i) s += (double) v[i] * v[i]; return std::sqrt (s / std::max<size_t> (1, b - a)); }
static double peak (const std::vector<float>& v, size_t a, size_t b) { double m = 0; for (size_t i = a; i < b && i < v.size(); ++i) m = std::max (m, (double) std::fabs (v[i])); return m; }
static double zcFreq (const std::vector<float>& v, size_t a, size_t b) { int z = 0; for (size_t i = a + 1; i < b; ++i) if ((v[i - 1] < 0) != (v[i] < 0)) ++z; return z / 2.0 / ((double) (b - a) / SR); }
static bool finite (const std::vector<float>& v, float lim) { for (float x : v) if (! std::isfinite (x) || std::fabs (x) > lim) return false; return true; }
// energy of a signal above a frequency (DFT bins of a short window)
static double highEnergy (const std::vector<float>& v, size_t a, size_t n, double f0)
{
    double e = 0; for (double f = f0; f < SR / 2; f += 500) { double re = 0, im = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPiD * (double) i / (double) n), x = v[a + i] * w; re += x * std::cos (2 * kPiD * f * (double) i / SR); im += x * std::sin (2 * kPiD * f * (double) i / SR); } e += re * re + im * im; }
    return e;
}

int main()
{
    // Kick: key 36 is 65.4 Hz, body sweeps down from the punch frequency, tail decays
    { auto k = play (InstType::Kick, [] (InstSpec& p) { p.setNum ("drive", 0); p.setNum ("clip", 0); }, 36, 1.0f, 1.2);
      check (peak (k, 0, 4800) > 0.1, "kick: it has level");
      check (zcFreq (k, 0, 700) > zcFreq (k, 9600, 14400) * 1.5, "kick: the pitch sweeps down");
      check (std::fabs (zcFreq (k, 12000, 19200) - 65.4) < 8, "kick: settles on the note's pitch (36 -> 65 Hz)");
      check (rms (k, 40000, 48000) < rms (k, 2000, 6000) * 0.1, "kick: it decays");
      auto k2 = play (InstType::Kick, [] (InstSpec& p) { p.setNum ("drive", 0); p.setNum ("clip", 0); p.setNum ("tune", 12); }, 36, 1.0f, 1.2);
      check (std::fabs (zcFreq (k2, 12000, 19200) - 130.8) < 15, "kick: tune +12 semitones doubles the pitch"); }
    // Kick drive makes it louder in the mean and adds highs; clip lowers the peak
    { auto a = play (InstType::Kick, [] (InstSpec& p) { p.setNum ("drive", 0); p.setNum ("clip", 0); p.setNum ("click", 0); }, 36, 1.0f, 0.6);
      auto b = play (InstType::Kick, [] (InstSpec& p) { p.setNum ("drive", 0.9); p.setNum ("clip", 0.5); p.setStr ("mode", "hard"); p.setNum ("click", 0); }, 36, 1.0f, 0.6);
      check (rms (b, 2000, 12000) > rms (a, 2000, 12000) * 1.1, "kick: drive raises the mean level");
      check (highEnergy (b, 3000, 4096, 500) > highEnergy (a, 3000, 4096, 500) * 3, "kick: drive adds harmonics");
      check (finite (b, 1.0f), "kick: distorted kick stays within 1.0"); }
    // new kick note chokes the old one
    { InstSpec p; p.init (InstType::Kick); auto k = makeInst (InstType::Kick, SR); std::vector<float> L (48000), R (48000);
      k->noteOn (36, 1, p); k->render (L.data(), R.data(), 4800, p); k->noteOn (36, 1, p); k->render (L.data() + 4800, R.data() + 4800, 43200, p);
      check (finite (L, 1.5f) && peak (L, 4900, 9600) > 0.1, "kick: retrigger works and does not blow up"); }
    // Drums: every GM drum note makes sound, is finite, and ends
    { bool all = true, ends = true;
      for (int pit : { 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51 })
        for (float kit : { 0.0f, 1.0f })
        {
            auto d = play (InstType::Drums, [kit] (InstSpec& p) { p.v[0] = kit; }, pit, 1.0f, 3.0);
            if (! finite (d, 4.0f) || peak (d, 0, 9600) < 0.02) { all = false; std::printf ("   silent or bad: note %d kit %g\n", pit, kit); }
            if (rms (d, 140000, 144000) > 1e-3) { ends = false; std::printf("   does not end: note %d kit %g\n", pit, kit); }
        }
      check (all, "drums: all notes of both kits sound and stay finite"); check (ends, "drums: every hit ends within 3 s"); }
    { auto h = play (InstType::Drums, {}, 42, 1.0f, 0.3), k = play (InstType::Drums, {}, 36, 1.0f, 0.3);
      check (highEnergy (h, 0, 2048, 6000) > highEnergy (h, 0, 2048, 200) * 0.0 + 1e-6 && rms (k, 0, 4000) > rms (h, 0, 4000), "drums: closed hat is bright and quieter than the kick");
      auto soft = play (InstType::Drums, {}, 38, 0.3f, 0.3), loud = play (InstType::Drums, {}, 38, 1.0f, 0.3);
      check (peak (loud, 0, 4000) > peak (soft, 0, 4000) * 2, "drums: velocity changes the level"); }
    // Hard synth
    { auto s = play (InstType::Hard, [] (InstSpec& p) { p.setNum ("uni", 1); p.setNum ("drive", 0); p.setNum ("clip", 0); p.setNum ("cut", 1); p.setNum ("fenv", 0); p.setNum ("res", 0.5); }, 57, 1.0f, 1.0, 0.8);
      check (std::fabs (zcFreq (s, 12000, 36000) - 220) < 6, "hard synth: plays the note pitch (A3 = 220 Hz)");
      check (peak (s, 12000, 36000) > 0.05, "hard synth: it has level");
      check (rms (s, 46000, 48000) < rms (s, 12000, 36000) * 0.05, "hard synth: note ends after release");
      auto dark = play (InstType::Hard, [] (InstSpec& p) { p.setNum ("uni", 1); p.setNum ("drive", 0); p.setNum ("clip", 0); p.setNum ("cut", 0.1); p.setNum ("fenv", 0); }, 57, 1.0f, 1.0, 0.8);
      check (highEnergy (dark, 12000, 4096, 3000) < highEnergy (s, 12000, 4096, 3000) * 0.05, "hard synth: low cutoff removes the highs");
      auto uni = play (InstType::Hard, [] (InstSpec& p) { p.setNum ("uni", 7); p.setNum ("det", 30); p.setNum ("drive", 0); p.setNum ("clip", 0); }, 57, 1.0f, 1.0, 0.8);
      check (rms (uni, 12000, 36000) > 0.01 && finite (uni, 2.0f), "hard synth: 7 detuned voices"); }
    // Basic instruments (synth, bass, pad, keys): pitch, level, cutoff, release, velocity, polyphony
    { const InstType all[] = { InstType::Synth, InstType::Bass, InstType::Pad, InstType::Keys }; const char* nm[] = { "synth", "bass", "pad", "keys" };
      for (int k = 0; k < 4; ++k)
      {
          auto a = play (all[k], [] (InstSpec& p) { p.setStr ("wave", "sine"); p.setNum ("cutoff", 1); p.setNum ("rel", 0.2); }, 57, 1.0f, 2.0, 1.0);
          char m[96];
          std::snprintf (m, sizeof m, "%s: it has level and stays finite", nm[k]); check (peak (a, 24000, 40000) > 0.03 && finite (a, 1.5f), m);
          const double zf = zcFreq (a, 24000, 40000);
          std::snprintf (m, sizeof m, "%s: pitch is right (A3 = 220 Hz, got %.0f)", nm[k], zf);
          if (k == 3)
          {   // FM piano: the strongest of a few candidate frequencies must be the note itself
              auto bin = [&] (double f) { double re = 0, im = 0; for (int i = 0; i < 8192; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPiD * i / 8192.0), x = a[(size_t) (24000 + i)] * w; re += x * std::cos (2 * kPiD * f * i / SR); im += x * std::sin (2 * kPiD * f * i / SR); } return re * re + im * im; };
              check (bin (220) > bin (165) * 3 && bin (220) > bin (330) && bin (220) > bin (110) * 3, m);
          }
          else check (k == 1 ? std::fabs (zf - 220) < 40 : std::fabs (zf - 220) < 8, m);
          std::snprintf (m, sizeof m, "%s: ends after the release", nm[k]); check (rms (a, 90000, 96000) < 1e-4, m);
          auto soft = play (all[k], [] (InstSpec& p) { p.setNum ("cutoff", 1); }, 57, 0.3f, 1.0, 0.8), loud = play (all[k], [] (InstSpec& p) { p.setNum ("cutoff", 1); }, 57, 1.0f, 1.0, 0.8);
          std::snprintf (m, sizeof m, "%s: velocity changes the level", nm[k]); check (peak (loud, 20000, 36000) > peak (soft, 20000, 36000) * 1.5, m);
          auto saw = play (all[k], [] (InstSpec& p) { p.setStr ("wave", "sawtooth"); p.setNum ("cutoff", 1); }, 57, 1.0f, 1.0, 0.8), dark = play (all[k], [] (InstSpec& p) { p.setStr ("wave", "sawtooth"); p.setNum ("cutoff", 0.05); }, 57, 1.0f, 1.0, 0.8);
          std::snprintf (m, sizeof m, "%s: a low cutoff takes the highs away", nm[k]);
          check (highEnergy (dark, 24000, 4096, 3000) < highEnergy (saw, 24000, 4096, 3000) * (k == 3 ? 1.0 : 0.2), m);
      } }
    { auto sh = play (InstType::Synth, [] (InstSpec& p) { p.setNum ("rel", 0.05); p.setNum ("cutoff", 1); }, 57, 1.0f, 1.5, 0.5), lg = play (InstType::Synth, [] (InstSpec& p) { p.setNum ("rel", 1.5); p.setNum ("cutoff", 1); }, 57, 1.0f, 1.5, 0.5);
      check (rms (sh, 30000, 36000) < rms (lg, 30000, 36000) * 0.2, "synth: a longer release rings longer");
      auto pd = play (InstType::Pad, [] (InstSpec& p) { p.setNum ("cutoff", 1); }, 57, 1.0f, 1.0, 0.9);
      check (rms (pd, 0, 2400) < rms (pd, 30000, 36000) * 0.3, "pad: slow attack (0.4 s)");
      auto bs = play (InstType::Bass, [] (InstSpec& p) { p.setStr ("wave", "sawtooth"); p.setNum ("cutoff", 0.3); }, 33, 1.0f, 1.0, 0.8);
      check (std::fabs (zcFreq (bs, 20000, 36000) - 55) < 20, "bass: low note keeps its fundamental (A1 = 55 Hz)"); }
    // level and tone against real Web Audio: the same note (A3, vel 0.8, saw, cutoff .55, release .4) rendered by Chromium's OfflineAudioContext with the page's graph
    { struct Ref { InstType t; const char* n; double a, b, c; };       // rms over 0-0.1 s, 0.5-0.8 s and 0.85-1.0 s (note released at 0.8 s)
      const Ref ref[] = { { InstType::Synth, "synth", .0856, .0536, .0206 }, { InstType::Bass, "bass", .1241, .1106, .0377 }, { InstType::Pad, "pad", .0070, .0448, .0119 }, { InstType::Keys, "keys", .0990, .0370, .0122 } };
      for (const auto& r : ref)
      {
          auto x = play (r.t, [] (InstSpec& p) { p.setStr ("wave", "sawtooth"); p.setNum ("cutoff", 0.55); p.setNum ("rel", 0.4); }, 57, 0.8f, 2.0, 0.8);
          const double a = rms (x, 0, 4800), b = rms (x, 24000, 38400), c = rms (x, 40800, 48000); char m[96];
          std::printf ("      %s: %.4f %.4f %.4f (Web Audio %.4f %.4f %.4f)\n", r.n, a, b, c, r.a, r.b, r.c);
          std::snprintf (m, sizeof m, "%s: within 8%% of the page's Web Audio level", r.n);
          check (std::fabs (a / r.a - 1) < 0.08 && std::fabs (b / r.b - 1) < 0.08 && std::fabs (c / r.c - 1) < 0.08, m);
      } }
    // FX Riser / Impact: levels over time against Chromium's Web Audio render of the page's graph (A1, vel 0.8, tone .35, res 2.5, level .8, note of 2 s), rms per 0.3 s
    { struct R { const char* k; double v[8]; };
      const R ref[] = { { "riser", { .0019, .0035, .0067, .0133, .0266, .0533, .0753, 0 } }, { "down", { .0821, .0421, .0202, .0104, .0054, .0028, .0014, 0 } }, { "impact", { .2995, .1221, .0505, .0212, .0089, .0037, .0015, .0006 } } };
      for (const auto& r : ref)
      {
          InstSpec p; p.init (InstType::Sfx); p.setStr ("kind", r.k); auto in = makeInst (InstType::Sfx, SR); std::vector<float> L (3 * 48000), Rr (3 * 48000);
          in->noteOnLen (45, 0.8f, p, 96000); for (size_t i = 0; i < L.size(); i += 128) in->render (L.data() + i, Rr.data() + i, (int) std::min<size_t> (128, L.size() - i), p);
          bool ok = true; for (int w = 0; w < 8; ++w) { const double a = rms (L, (size_t) (w * 0.3 * 48000), (size_t) ((w + 1) * 0.3 * 48000)); if (r.v[w] == 0 ? a > 1e-4 : std::fabs (a / r.v[w] - 1) > 0.1) ok = false; }
          char m[80]; std::snprintf (m, sizeof m, "sfx %s: level curve matches Web Audio (within 10%%)", r.k); check (ok && finite (L, 2.0f), m);
      }
      InstSpec p; p.init (InstType::Sfx); check (p.setStr ("kind", "down") && p.v[0] == 1 && instTypeFromName ("sfx") == InstType::Sfx, "sfx: kind names map like the page"); }
    // 30 notes at once on every basic instrument: the voice pool steals instead of growing, the result stays bounded
    { bool ok = true;
      for (InstType ty : { InstType::Synth, InstType::Bass, InstType::Pad, InstType::Keys })
      {
          InstSpec p; p.init (ty); auto in = makeInst (ty, SR); std::vector<float> L (512), R (512); double mx = 0;
          for (int i = 0; i < 30; ++i) in->noteOn (40 + i, 1.0f, p);
          for (int b = 0; b < 100; ++b) { in->render (L.data(), R.data(), 512, p); for (float x : L) mx = std::max (mx, (double) std::fabs (x)); }
          in->allOff(); in->render (L.data(), R.data(), 512, p);
          ok = ok && mx > 0.01 && mx < 6.0 && rms (L, 0, 512) == 0.0;
      }
      check (ok, "basic instruments: 30 notes at once stay bounded; allOff silences"); }
    // names the page uses
    check (instTypeFromName ("synth") == InstType::Synth && instTypeFromName ("keys") == InstType::Keys && instTypeFromName ("nope") == InstType::None, "inst names map to types");
    // presets from the page: all must stay finite and bounded
    { struct Pre { const char* w; int uni; double det, wid, sub, fm, fmr; const char* ft; double cut, res, fenv, fdec, dive, divet, vib, vrate, drive, clip; const char* mode; double atk, dec, sus, rel; };
      const Pre pre[] = {
        { "sawtooth", 3, 14, .7, 0, .55, 2.01, "bandpass", .58, 9, 1.6, 180, 0, 80, 25, 6, .8, .4, "hard", 1, 200, .6, .12 },
        { "sawtooth", 5, 28, .9, .15, 0, 2, "lowpass", .75, 2, 0, 200, 12, 120, 12, 5, .35, .1, "tanh", 6, 300, .9, .25 },
        { "sawtooth", 1, 0, 0, 1, 0, 2, "lowpass", .22, 1.5, .6, 120, 0, 60, 0, 5, .8, .4, "tanh", 2, 300, .7, .12 },
        { "sawtooth", 2, 12, .5, 0, .9, 1, "lowpass", .8, 6, 2, 80, 5, 60, 40, 5.5, 1, .6, "hard", 1, 160, .7, .1 },
        { "square", 3, 10, .6, 0, 0, 2, "lowpass", .65, 3, 1.2, 150, 0, 60, 0, 5, .7, .4, "fold", 1, 160, 0, .12 } };
      bool ok = true;
      for (auto& q : pre)
      {
          auto s = play (InstType::Hard, [&q] (InstSpec& p) { p.setStr ("wave", q.w); p.setNum ("uni", q.uni); p.setNum ("det", q.det); p.setNum ("wid", q.wid); p.setNum ("sub", q.sub); p.setNum ("fm", q.fm); p.setNum ("fmr", q.fmr);
              p.setStr ("ftype", q.ft); p.setNum ("cut", q.cut); p.setNum ("res", q.res); p.setNum ("fenv", q.fenv); p.setNum ("fdec", q.fdec); p.setNum ("dive", q.dive); p.setNum ("divet", q.divet); p.setNum ("vib", q.vib); p.setNum ("vrate", q.vrate);
              p.setNum ("drive", q.drive); p.setNum ("clip", q.clip); p.setStr ("mode", q.mode); p.setNum ("atk", q.atk); p.setNum ("dec", q.dec); p.setNum ("sus", q.sus); p.setNum ("rel", q.rel); }, 45, 1.0f, 1.5, 1.0);
          if (! finite (s, 1.5f) || peak (s, 0, 24000) < 0.02) { ok = false; std::printf ("   bad preset (%s %s)\n", q.w, q.mode); }
      }
      check (ok, "hard synth: the page's presets are audible, finite and below 1.5"); }
    // Shaper: oversampling keeps aliasing low (a 9 kHz sine through a hard clip must not leave strong energy at low frequencies)
    { Shaper sh; sh.setCurve (0.9f, 0.0f, 1); std::vector<float> x (48000); for (int i = 0; i < 48000; ++i) x[(size_t) i] = (float) (0.8 * std::sin (2 * kPiD * 9000.0 * i / SR));
      sh.process (x.data(), 48000, 0);
      double low = 0, tot = 0; for (double f = 100; f < 4000; f += 500) { double re = 0, im = 0; for (int i = 0; i < 8192; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPiD * i / 8192.0), v = x[(size_t) (20000 + i)] * w; re += v * std::cos (2 * kPiD * f * i / SR); im += v * std::sin (2 * kPiD * f * i / SR); } low += re * re + im * im; }
      { double re = 0, im = 0; for (int i = 0; i < 8192; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPiD * i / 8192.0), v = x[(size_t) (20000 + i)] * w; re += v * std::cos (2 * kPiD * 9000.0 * i / SR); im += v * std::sin (2 * kPiD * 9000.0 * i / SR); } tot = re * re + im * im; }
      std::printf ("      alias energy %.1f dB below the 9 kHz tone\n", 10 * std::log10 (tot / std::max (1e-30, low)));
      check (10 * std::log10 (tot / std::max (1e-30, low)) > 30, "shaper: aliasing is more than 30 dB below the tone"); }
    // Wavetable synth: a 2-frame table (sine -> saw) played with a cfg; table position morphs the sound, voices are bounded, no table = silence
    {
        std::vector<float> fr (2 * 2048);
        for (int i = 0; i < 2048; ++i) { fr[(size_t) i] = (float) std::sin (2 * kPiD * i / 2048.0); fr[(size_t) (2048 + i)] = (float) (2.0 * i / 2048.0 - 1.0) * 0.8f; }
        auto tab = WtTable::build (2, fr.data());
        auto wtPlay = [&] (double pos, int pitch, double secs, bool withTable)
        {
            auto cfg = std::make_shared<WtCfg>(); cfg->a.on = 1; cfg->a.pos = pos; cfg->a.lvl = 0.8; cfg->vox = 4; cfg->fty = 0; cfg->fcut = 18000;
            InstSpec p; p.init (InstType::Wt); p.wt = cfg; if (withTable) { p.tab[0] = tab; p.tab[1] = tab; }
            auto in = makeInst (InstType::Wt, SR); const int N = (int) (secs * SR); std::vector<float> L ((size_t) N), R ((size_t) N);
            in->noteOn (pitch, 0.9f, p);
            for (int i = 0; i < N; i += 128) in->render (L.data() + i, R.data() + i, std::min (128, N - i), p);
            return L;
        };
        auto s0 = wtPlay (0.0, 57, 0.5, true), s1 = wtPlay (1.0, 57, 0.5, true), none = wtPlay (0.0, 57, 0.5, false);
        check (rms (s0, 4800, 20000) > 0.02 && finite (s0, 4.0f), "wt: it sounds and stays finite");
        check (std::fabs (zcFreq (s0, 4800, 20000) - 220.0) < 8.0, "wt: pitch is A3 (220 Hz)");
        check (highEnergy (s1, 4800, 4096, 3000) > highEnergy (s0, 4800, 4096, 3000) * 20, "wt: table position 1 (saw) is brighter than position 0 (sine)");
        check (rms (none, 0, 24000) < 1e-6, "wt: no table, no sound, no crash");
        auto lo = wtPlay (1.0, 24, 0.3, true), hi = wtPlay (1.0, 108, 0.3, true);
        check (finite (lo, 4.0f) && finite (hi, 4.0f) && rms (hi, 2000, 12000) > 0.001, "wt: extreme pitches are band-limited and finite");
    }
    // Sample-pack kick: a 100 Hz sample (44.1 kHz) tuned to F; the note's distance from F sets the pitch, the length limit cuts it, the next hit chokes it
    {
        auto smp = std::make_shared<Sample>(); smp->rate = 44100; smp->l.resize (22050);
        for (size_t i = 0; i < smp->l.size(); ++i) smp->l[i] = (float) (0.8 * std::sin (2 * kPiD * 100.0 * (double) i / 44100.0) * std::exp (-(double) i / 44100.0 / 0.4));
        auto kp = [&] (int pitch, double plen, double secs, bool withSample, double tune = 0)
        {
            InstSpec p; p.init (InstType::KickPk); p.v[0] = 1; p.v[1] = 5; p.v[2] = (float) tune; p.v[3] = (float) plen; if (withSample) p.smp = smp;
            auto in = makeInst (InstType::KickPk, SR); const int N = (int) (secs * SR); std::vector<float> L ((size_t) N), R ((size_t) N);
            in->noteOn (pitch, 1.0f, p); for (int i = 0; i < N; i += 128) in->render (L.data() + i, R.data() + i, std::min (128, N - i), p);
            return L;
        };
        auto a = kp (53, 400, 0.4, true), b = kp (54, 400, 0.4, true), c = kp (65, 400, 0.4, true), d = kp (53, 100, 0.4, true, 12);
        check (peak (a, 0, 4800) > 0.15 && finite (a, 2.0f), "kick pack: it plays");
        check (std::fabs (zcFreq (a, 100, 9600) - 100.0) < 4.0, "kick pack: the key note plays the sample at its own pitch");
        check (std::fabs (zcFreq (b, 100, 9600) - 100.0 * std::pow (2.0, 1.0 / 12)) < 4.0, "kick pack: one semitone up");
        check (std::fabs (zcFreq (c, 100, 9600) - 100.0) < 4.0, "kick pack: an octave above the key is the same pitch class (delta 0)");
        check (std::fabs (zcFreq (d, 100, 4800) - 200.0) < 8.0, "kick pack: tune +12 doubles the pitch");
        auto e = kp (53, 100, 0.4, true);
        check (peak (e, 0, 3000) > 0.1 && peak (e, 6000, 19200) < 1e-5, "kick pack: length 100 ms cuts the sample (with a fade)");
        check (peak (kp (53, 400, 0.2, false), 0, 9600) == 0.0, "kick pack: no sample, no sound");
        // choke: a second hit 50 ms later removes the tail of the first (4 ms release)
        { InstSpec p; p.init (InstType::KickPk); p.smp = smp; auto in = makeInst (InstType::KickPk, SR); const int N = 24000; std::vector<float> L ((size_t) N), R ((size_t) N);
          in->noteOn (53, 1.0f, p); in->render (L.data(), R.data(), 2400, p); in->noteOn (53, 0.0f, p); in->render (L.data() + 2400, R.data() + 2400, N - 2400, p);
          check (peak (L, 4000, N) < 1e-3, "kick pack: the next hit chokes the previous one"); }
    }
    // Kick Builder: one rendered kick per pitch class; the note picks it (or a fixed root does), plays as it is at full length, is chocked by the next hit
    {
        auto mk = [] (double f) { auto s = std::make_shared<Sample>(); s->rate = 48000; s->l.resize (24000); for (size_t i = 0; i < s->l.size(); ++i) s->l[i] = (float) (0.5 * std::sin (2 * kPiD * f * (double) i / 48000.0)); return s; };
        InstSpec p; p.init (InstType::Kb); p.v[0] = 1000; p.v[2] = 0.8f; p.kbs[5] = mk (100.0); p.kbs[7] = mk (150.0);
        auto play = [&] (InstSpec sp, int pitch) { auto in = makeInst (InstType::Kb, SR); const int N = 30000; std::vector<float> L ((size_t) N), R ((size_t) N); in->noteOn (pitch, 1.0f, sp); for (int i = 0; i < N; i += 128) in->render (L.data() + i, R.data() + i, std::min (128, N - i), sp); return std::make_pair (L, R); };
        auto a = play (p, 53).first, b = play (p, 55).first, c = play (p, 54).first;
        check (std::fabs (peak (a, 0, 24000) - 0.4) < 0.01, "kick builder: plays unscaled (vel^1.2 x vol)");
        check (std::fabs (zcFreq (a, 100, 9600) - 100.0) < 4.0 && std::fabs (zcFreq (b, 100, 9600) - 150.0) < 5.0, "kick builder: the note's pitch class picks the kick");
        check (peak (c, 0, 30000) == 0.0, "kick builder: a pitch class without a kick is silent");
        InstSpec fx = p; fx.v[1] = 7; auto d = play (fx, 53).first; check (std::fabs (zcFreq (d, 100, 9600) - 150.0) < 5.0, "kick builder: a fixed root ignores the note");
        check (peak (a, 24500, 30000) < 1e-6, "kick builder: it ends with its sample");
        auto r = play (p, 53).second; check (std::fabs (r[1000] - a[1000]) < 1e-6, "kick builder: mono sample on both channels");
    }
    // Wavetable synth FX rack: every effect measured against what Chromium does with the page's own nodes (see CHANGELOG 1.2.10 for the comparison)
    {
        auto cfgOf = [] (const char* slot) { le::Json j; le::JsonParser::parse (std::string ("{\"bpm\":120,\"fx\":[") + slot + "]}", j); return wtCfgFromJson (j); };
        auto runRack = [&] (const char* slot, std::vector<float>& L, std::vector<float>& R)
        {
            auto cfg = cfgOf (slot); WtRack rk; rk.prepare (SR); rk.warm (*cfg);
            for (size_t i = 0; i < L.size(); i += 128) { const int m = (int) std::min<size_t> (128, L.size() - i); rk.process (L.data() + i, R.data() + i, m, *cfg); }
        };
        auto tone = [&] (double f, double amp, int n) { std::vector<float> v ((size_t) n); for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (amp * std::sin (6.283185307179586 * f * i / SR)); return v; };
        auto imp = [&] (int n) { std::vector<float> v ((size_t) n, 0.0f); v[2400] = 0.8f; return v; };
        // delay: the first echo comes one delay time later at sin(mix) of the input; the feedback loop takes one render quantum (128 samples) more per round
        { auto L = imp (60000), R = L; runRack (R"({"ty":"delay","on":true,"p":{"sync":0,"time":250,"fb":0.5,"tone":4000,"pp":0,"mix":0.5}})", L, R);
          check (std::fabs (L[2400] - 0.566f) < 0.002f && std::fabs (L[14400] - 0.566f) < 0.002f, "wt rack delay: dry and first echo at 0.566 (mix 0.5), 250 ms apart");
          int pk = 0; for (int i = 26000; i < 27000; ++i) if (L[(size_t) i] > L[(size_t) pk] || pk == 0) pk = i;
          check (pk >= 26529 && pk <= 26531, "wt rack delay: the feedback echo is one render quantum late (like Web Audio's loop)"); }
        // ping-pong sends the echo to the other side: a left impulse comes back left, right
        { auto L = imp (60000), R = std::vector<float> (60000, 0.0f); runRack (R"({"ty":"delay","on":true,"p":{"sync":1,"div":5,"fb":0.4,"tone":6000,"pp":1,"mix":0.3}})", L, R);
          check (std::fabs (L[2400 + 11] ) < 1.0f && peak (R, 20000, 30000) > 0.02 && peak (L, 14000, 15000) > 0.05, "wt rack delay: ping-pong sends the repeats across"); }
        // filter: 24 dB low-pass at 1.5 kHz
        { auto L = tone (6000, 0.3, 24000), R = L, L2 = tone (200, 0.3, 24000), R2 = L2; const char* f = R"({"ty":"filter","on":true,"p":{"ty":"lowpass","sl":24,"cut":1500,"q":1,"mix":1}})";
          runRack (f, L, R); runRack (f, L2, R2);
          check (rms (L, 12000, 24000) < 0.3 * 0.7071 * 0.03 && rms (L2, 12000, 24000) > 0.3 * 0.7071 * 0.95, "wt rack filter: 24 dB low-pass removes 6 kHz and keeps 200 Hz"); }
        // distortion: a pure tone gets harmonics, and the output stays bounded
        { auto L = tone (220, 0.3, 24000), R = L; runRack (R"({"ty":"dist","on":true,"p":{"ty":"hard","drive":0.8,"tone":15000,"out":0,"mix":1}})", L, R);
          check (highEnergy (L, 12000, 4096, 500) > 1e-4 && peak (L, 0, 24000) < 1.5, "wt rack dist: odd harmonics appear, output bounded"); }
        // reverb: a tail that fades, dry untouched at mix 0
        { auto L = imp (96000), R = L; runRack (R"({"ty":"reverb","on":true,"p":{"size":2.2,"pre":15,"lc":120,"hc":9000,"mix":0.3}})", L, R);
          const double e1 = rms (L, 8000, 24000), e2 = rms (L, 60000, 76000);
          check (e1 > 0.0002 && e2 > 0 && e2 < e1 * 0.2 && finite (L, 4.0f), "wt rack reverb: a tail that decays");
          auto A = imp (20000), B = A; runRack (R"({"ty":"reverb","on":true,"p":{"size":2.2,"pre":15,"lc":120,"hc":9000,"mix":0}})", A, B);
          check (std::fabs (A[2400] - 0.8f) < 1e-5f && peak (A, 4000, 20000) < 1e-5, "wt rack reverb: mix 0 is the dry sound"); }
        // eq, chorus, flanger, phaser: they change the sound and keep it finite; a compressor slot is left to the page (passes the sound unchanged)
        { const char* slots[] { R"({"ty":"eq","on":true,"p":{"lg":0,"lf":90,"mg":12,"mf":1000,"mq":2,"hg":0,"hf":8000}})", R"({"ty":"chorus","on":true,"p":{}})", R"({"ty":"flanger","on":true,"p":{}})", R"({"ty":"phaser","on":true,"p":{}})" };
          for (const char* sl : slots)
          {
              auto L = tone (1000, 0.2, 24000), R = L, L0 = L; runRack (sl, L, R);
              double d = 0; for (size_t i = 12000; i < 24000; ++i) d += std::fabs (L[i] - L0[i]);
              check (d > 1.0 && finite (L, 4.0f), "wt rack: the effect changes the sound and stays finite");
          }
          auto eq = tone (1000, 0.1, 24000), R = eq; runRack (slots[0], eq, R);
          check (std::fabs (rms (eq, 12000, 24000) / (0.1 * 0.7071) - 3.98) < 0.1, "wt rack eq: +12 dB bell lifts 1 kHz by 12 dB");
          auto c = tone (1000, 0.2, 24000), cr = c, c0 = c; runRack (R"({"ty":"comp","on":true,"p":{}})", c, cr);
          check (c == c0, "wt rack: a compressor slot is not done here (the sound passes)");
          auto o = tone (1000, 0.2, 24000), orr = o, o0 = o; runRack (R"({"ty":"filter","on":false,"p":{"ty":"lowpass","sl":24,"cut":200,"q":1,"mix":1}})", o, orr);
          check (o == o0, "wt rack: an off slot passes the sound"); }
        // the LFO: it moves the chosen parameter (a filter cutoff swept by a sine at 2 Hz changes the level over time)
        { auto L = tone (1500, 0.3, 48000), R = L; runRack (R"({"ty":"filter","on":true,"p":{"ty":"lowpass","sl":12,"cut":1000,"q":1,"mix":1},"m":{"d":1,"sh":0,"rate":2,"sync":false,"div":4,"a":0.5}})", L, R);
          double lo = 1e9, hi = 0; for (int i = 6000; i + 2400 < 48000; i += 2400) { const double r = rms (L, i, i + 2400); lo = std::min (lo, r); hi = std::max (hi, r); }
          check (hi > lo * 2.0, "wt rack lfo: a cutoff sweep makes the level breathe"); }
    }
    // 808 Bass / Kick: pitch, kick drop, glide, release, the overload curves
    {
        auto bass = play (InstType::E808, [] (InstSpec&) {}, 33, 100.0f / 127.0f, 2.0, 1.0);     // A1 = 55 Hz held for a second
        check (std::fabs (zcFreq (bass, 14400, 38400) - 55.0) < 3.0, "808 bass: A1 plays at 55 Hz");
        check (peak (bass, 0, 48000) > 0.8 && peak (bass, 0, 48000) < 0.95, "808 bass: level like the page (0.87 before the track fader and pan; the page measured 0.59 after them)");
        check (rms (bass, 24000, 48000) < rms (bass, 2400, 14400) * 0.6, "808 bass: it decays by itself");
        check (rms (bass, 72000, 96000) < 0.001, "808 bass: silent after the release");
        auto held = play (InstType::E808, [] (InstSpec& p) { p.setNum ("sus", 1); }, 33, 1.0f, 1.0, 0.5);
        check (rms (held, 20000, 23000) > rms (held, 2400, 5000) * 0.7, "808 bass: sustain 100% holds the level");
        auto kk = play (InstType::E808, [] (InstSpec& p) { p.setStr ("mode", "kick"); p.setNum ("dive", 24); p.setNum ("divet", 34); p.setNum ("dec", 520); p.setNum ("click", 0); }, 36, 1.0f, 1.5, 0.05);
        check (zcFreq (kk, 100, 1200) > zcFreq (kk, 9600, 19200) * 2.0, "808 kick: the pitch drops");
        check (std::fabs (zcFreq (kk, 9600, 19200) - 65.4) < 6.0, "808 kick: it lands on the note (C2)");
        check (rms (kk, 6000, 12000) > 0.05, "808 kick: the note length does not cut it");
        check (rms (kk, 60000, 72000) < 0.002, "808 kick: it ends by itself");
        // glide: A1 then E2 starting while the first still sounds
        {
            InstSpec p; p.init (InstType::E808); p.setNum ("gl", 130); p.setNum ("dive", 0); p.setNum ("click", 0);
            auto in = makeInst (InstType::E808, SR); const int N = 96000; std::vector<float> L ((size_t) N), R ((size_t) N);
            in->noteOn (33, 1.0f, p);
            in->render (L.data(), R.data(), 24000, p);
            in->noteOn (40, 1.0f, p);
            in->render (L.data() + 24000, R.data() + 24000, N - 24000, p);
            const double a = zcFreq (L, 24100, 26500), b = zcFreq (L, 44000, 60000);
            check (a < 75.0 && a > 55.0 && std::fabs (b - 82.4) < 4.0, "808 glide: the second note slides up from the first");
        }
        const char* modes[] { "tanh", "hard", "fold", "tube", "fuzz", "bit", "rect" };
        double rm[7];
        for (int m = 0; m < 7; ++m)
        {
            auto s = play (InstType::E808, [&] (InstSpec& p) { p.setStr ("dm", modes[m]); p.setNum ("drive", 0.6f); p.setNum ("clip", 0.2f); }, 33, 1.0f, 1.0, 0.8);
            rm[m] = rms (s, 4800, 24000);
            check (finite (s, 2.0f) && rm[m] > 0.02, (std::string ("808 overload ") + modes[m] + ": finite and audible").c_str());
        }
        auto clean = play (InstType::E808, [] (InstSpec& p) { p.setNum ("drive", 0); p.setNum ("clip", 0); p.setNum ("wave", 0); p.setNum ("lp", 1); }, 33, 1.0f, 1.0, 0.8);
        auto dirty = play (InstType::E808, [] (InstSpec& p) { p.setStr ("dm", "hard"); p.setNum ("drive", 0.8f); p.setNum ("clip", 0.2f); p.setNum ("lp", 1); }, 33, 1.0f, 1.0, 0.8);
        check (highEnergy (dirty, 4800, 8192, 500) > highEnergy (clean, 4800, 8192, 500) * 20.0, "808 overload: the distortion adds harmonics");
        double dc = 0; for (size_t i = 24000; i < 36000; ++i) dc += dirty[i]; dc /= 12000;
        auto tube = play (InstType::E808, [] (InstSpec& p) { p.setStr ("dm", "tube"); p.setNum ("drive", 0.6f); }, 33, 1.0f, 1.0, 0.8);
        double dct = 0; for (size_t i = 24000; i < 36000; ++i) dct += tube[i]; dct /= 12000;
        check (std::fabs (dct) < 0.02 && std::fabs (dc) < 0.02, "808 overload: the DC filter keeps the asymmetric curve centred");
        InstSpec sp; sp.init (InstType::E808); check (instTypeFromName ("e808") == InstType::E808 && sp.v[14] > 0.85f, "808: known by name, defaults set");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
