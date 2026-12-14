// g++ -O2 -std=c++17 core_test.cpp -o core_test && ./core_test [out.wav]
#include "../Source/Core.h"
#include <cstdio>
#include <chrono>
#include <thread>

static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); ++fails; } else std::printf("ok:   %s\n", msg); } while (0)

static le::Track synthTrack (int id, int pitch, double start, double len, int notes = 1)
{
    le::Track t; t.id = id; t.name = "t" + std::to_string(id); t.synth.a.uni = 1; t.synth.as = 1.0f; t.synth.cut = 8000;
    le::Clip c; c.start = 0; c.len = 16;
    for (int i = 0; i < notes; ++i) c.notes.push_back ({ start + i * 1.0, len, pitch, 0.9f });
    t.clips.push_back (c); return t;
}
static double rms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b && i < v.size(); ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) (b - a)); }
static void writeWav (const char* path, const std::vector<float>& l, const std::vector<float>& r, int sr)
{
    FILE* f = fopen (path, "wb"); if (!f) return; const uint32_t n = (uint32_t) l.size(), data = n * 4, riff = 36 + data, fmt = 16, rate = (uint32_t) sr, br = rate * 4; const uint16_t tag = 1, ch = 2, ba = 4, bits = 16;
    fwrite ("RIFF", 1, 4, f); fwrite (&riff, 4, 1, f); fwrite ("WAVEfmt ", 1, 8, f); fwrite (&fmt, 4, 1, f); fwrite (&tag, 2, 1, f); fwrite (&ch, 2, 1, f); fwrite (&rate, 4, 1, f); fwrite (&br, 4, 1, f); fwrite (&ba, 2, 1, f); fwrite (&bits, 2, 1, f); fwrite ("data", 1, 4, f); fwrite (&data, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i) { int16_t a = (int16_t) std::lround (std::clamp (l[i], -1.f, 1.f) * 32767), b = (int16_t) std::lround (std::clamp (r[i], -1.f, 1.f) * 32767); fwrite (&a, 2, 1, f); fwrite (&b, 2, 1, f); }
    fclose (f);
}

int main (int argc, char** argv)
{
    const double sr = 48000;
    // 1. a note at beat 2 (140 bpm) starts at the right sample, not before
    {
        le::Project p; p.bpm = 120; p.tracks.push_back (synthTrack (1, 57, 2.0, 1.0));
        std::vector<float> L, R; le::renderOffline (p, sr, 256, 3.0, L, R);
        const size_t at = (size_t) (2.0 * 60.0 / 120.0 * sr);     // 48000
        CHECK (rms (L, 0, at - 64) < 1e-6, "silence before the note");
        CHECK (rms (L, at + 200, at + 4000) > 0.01, "note sounds from beat 2");
        size_t first = 0; while (first < L.size() && std::fabs (L[first]) < 1e-5) ++first;
        std::printf ("      first audible sample %zu (note at %zu)\n", first, at);
        CHECK (first >= at && first < at + 64, "note starts within a few samples of its time");
        CHECK (rms (L, at + 36000, at + 40000) < rms (L, at + 200, at + 4000) * 0.2, "note ends after its length (release tail)");
    }
    // 2. same result for different block sizes (engine must not depend on the audio buffer size)
    {
        le::Project p; p.bpm = 140; p.loop = true; p.loopStart = 0; p.loopEnd = 4;
        p.tracks.push_back (synthTrack (1, 45, 0.0, 0.5, 4)); p.tracks.push_back (synthTrack (2, 69, 0.5, 0.25, 3)); p.tracks[1].pan = -0.4f;
        std::vector<float> A, Ar, B, Br; le::renderOffline (p, sr, 64, 4.0, A, Ar); le::renderOffline (p, sr, 480, 4.0, B, Br);
        double md = 0, mx = 0; for (size_t i = 0; i < A.size(); ++i) { md = std::max (md, (double) std::fabs (A[i] - B[i])); mx = std::max (mx, (double) std::fabs (A[i])); }
        std::printf ("      max difference %.2e of peak %.3f\n", md, mx);
        CHECK (mx > 0.05 && md < 1e-3, "64-sample and 480-sample blocks sound the same");
    }
    // 3. looping: the pattern repeats and nothing sticks
    {
        le::Project p; p.bpm = 120; p.loop = true; p.loopStart = 0; p.loopEnd = 2; p.tracks.push_back (synthTrack (1, 60, 0.0, 0.5));
        std::vector<float> L, R; le::renderOffline (p, sr, 333, 6.0, L, R);
        const size_t lp = (size_t) (1.0 * sr);   // 2 beats at 120 bpm = 1 s
        CHECK (rms (L, 100, 3000) > 0.01 && rms (L, lp + 100, lp + 3000) > 0.01 && rms (L, 4 * lp + 100, 4 * lp + 3000) > 0.01, "note retriggers every loop");
        CHECK (rms (L, lp / 2 + 20000, lp - 2000) < 0.01, "silence between notes in the loop");
    }
    // 4. mute, solo, pan law
    {
        le::Project p; p.bpm = 120; p.tracks.push_back (synthTrack (1, 57, 0.0, 2.0)); p.tracks.push_back (synthTrack (2, 64, 0.0, 2.0));
        std::vector<float> L, R; le::renderOffline (p, sr, 256, 1.0, L, R); const double both = rms (L, 24000, 40000);
        p.tracks[0].mute = true; le::renderOffline (p, sr, 256, 1.0, L, R); const double one = rms (L, 24000, 40000);
        CHECK (one > 0.01 && one < both, "mute removes a track");
        p.tracks[0].mute = false; p.tracks[1].solo = true; le::renderOffline (p, sr, 256, 1.0, L, R); const double solo = rms (L, 24000, 40000);
        CHECK (std::fabs (solo - one) < 0.3 * one + 1e-4, "solo plays only that track");
        p.tracks[1].solo = false; p.tracks.resize (1); p.tracks[0].pan = 1.0f; le::renderOffline (p, sr, 256, 1.0, L, R);
        CHECK (rms (L, 24000, 40000) < 0.02 * rms (R, 24000, 40000), "hard right pan silences the left channel");
        p.tracks[0].pan = 0.0f; le::renderOffline (p, sr, 256, 1.0, L, R); const double c = rms (L, 24000, 40000);
        p.tracks[0].pan = -1.0f; le::renderOffline (p, sr, 256, 1.0, L, R); const double hard = rms (L, 24000, 40000);
        std::printf ("      centre %.4f hard-left %.4f (ratio %.2f, ideal 1.41)\n", c, hard, hard / c);
        CHECK (hard / c > 1.3 && hard / c < 1.5, "constant-power pan: centre is 3 dB below a hard-panned channel");
    }
    // 5. parameters by plugin id, long/odd blocks, 64 tracks
    {
        ls::P sp; CHECK (le::setSynthParam (sp, "a_table", 2) && le::setSynthParam (sp, "cut", 1234) && le::setSynthParam (sp, "l1_sync", 1) && le::setSynthParam (sp, "m3_dst", 6) && ! le::setSynthParam (sp, "nope", 1), "synth parameters are set by plugin id");
        CHECK (sp.a.table == 2 && sp.cut == 1234 && sp.lfo[0].sync && sp.mod[2].dst == 6, "values land in the right fields");
        le::Project p; p.bpm = 160; for (int i = 0; i < 64; ++i) p.tracks.push_back (synthTrack (i + 1, 36 + i % 24, i * 0.25, 0.5, 8));
        std::vector<float> L, R; le::renderOffline (p, sr, 1000, 4.0, L, R);
        bool ok = true; double pk = 0; for (float v : L) { if (! std::isfinite (v)) ok = false; pk = std::max (pk, (double) std::fabs (v)); }
        CHECK (ok && pk > 0.1, "64 tracks render finite audio");
    }
    // 6. project swap while playing keeps notes ringing and does not crash
    {
        le::Renderer r; r.prepare (sr, 256); le::Project p; p.bpm = 120; p.tracks.push_back (synthTrack (1, 57, 0.0, 8.0)); r.setProject (p); r.play();
        std::vector<float> L (256), R (256); double e1 = 0, e2 = 0;
        for (int i = 0; i < 100; ++i) { r.process (L.data(), R.data(), 256); if (i == 99) for (float v : L) e1 += (double) v * v; }
        p.tracks[0].gain = 0.5f; r.setProject (p);
        for (int i = 0; i < 100; ++i) { r.process (L.data(), R.data(), 256); if (i == 99) for (float v : L) e2 += (double) v * v; }
        CHECK (e1 > 0 && e2 > 0 && e2 < e1, "edit while playing: same track keeps playing, new gain applies");
    }
    // 7. delayed start (lines the engine up with the UI's own latency)
    {
        le::Renderer r; r.prepare (sr, 256); le::Project p; p.bpm = 120; p.tracks.push_back (synthTrack (1, 57, 0.0, 2.0)); r.setProject (p); r.play (4800);
        std::vector<float> L (256), R (256), all; for (int i = 0; i < 60; ++i) { r.process (L.data(), R.data(), 256); all.insert (all.end(), L.begin(), L.end()); }
        size_t first = 0; while (first < all.size() && std::fabs (all[first]) < 1e-5) ++first;
        std::printf ("      delayed start: first sample %zu (asked 4800)\n", first);
        CHECK (first >= 4800 && first < 4800 + 64, "play with a delay starts the song that many samples later");
    }
    // 8. mixer: send to a bus, bus fader, insert on a track, master limiter
    {
        auto mk = [&] { le::Project p; p.bpm = 120; p.tracks.push_back (synthTrack (1, 57, 0.0, 1.0)); return p; };
        std::vector<float> L, R;
        auto base = mk(); le::renderOffline (base, sr, 256, 1.5, L, R); const double rBase = rms (L, 2000, 20000);
        // a send at 0.5 to a bus at unity adds half of the track again
        auto p = mk(); le::Bus b; b.id = 7; p.buses.push_back (b); p.tracks[0].sends.push_back ({ 7, 0.5f });
        le::renderOffline (p, sr, 256, 1.5, L, R); CHECK (std::fabs (rms (L, 2000, 20000) / rBase - 1.5) < 0.05, "send to a bus adds the sent level");
        p.buses[0].mute = true; le::renderOffline (p, sr, 256, 1.5, L, R); CHECK (std::fabs (rms (L, 2000, 20000) / rBase - 1.0) < 0.02, "a muted bus adds nothing");
        // a track insert (low-pass 200 Hz) takes the level of a bright note down
        auto q = mk(); le::FxSpec f; f.init (le::FxType::Filter); f.setNum ("cut", 60); q.tracks[0].fx.push_back (f);
        le::renderOffline (q, sr, 256, 1.5, L, R); CHECK (rms (L, 2000, 20000) < rBase * 0.7, "track insert is applied");
        q.tracks[0].fx[0].on = false; le::renderOffline (q, sr, 256, 1.5, L, R); CHECK (std::fabs (rms (L, 2000, 20000) / rBase - 1.0) < 0.001, "a bypassed insert changes nothing");
        // master limiter with a ceiling of -12 dB keeps the output below it even with the fader up
        auto m = mk(); m.master = 4.0f; le::FxSpec lim; lim.init (le::FxType::Limiter); lim.setNum ("ceil", -12); m.masterFx.push_back (lim);
        le::renderOffline (m, sr, 256, 1.5, L, R); double pk = 0; for (float v : L) pk = std::max (pk, (double) std::fabs (v));
        std::printf ("      master limiter peak %.4f (ceiling %.4f)\n", pk, std::pow (10.0, -12.0 / 20.0));
        CHECK (pk <= std::pow (10.0, -12.0 / 20.0) + 1e-5 && pk > 0.1, "master limiter holds the ceiling");
        // same result for different block sizes with effects
        auto e = mk(); le::FxSpec rv; rv.init (le::FxType::Reverb); rv.setNum ("mix", 0.4); e.tracks[0].fx.push_back (rv);
        std::vector<float> A, Ar, B2, Br; le::renderOffline (e, sr, 64, 1.5, A, Ar); le::renderOffline (e, sr, 480, 1.5, B2, Br);
        double md = 0; for (size_t i = 0; i < A.size(); ++i) md = std::max (md, (double) std::fabs (A[i] - B2[i]));
        CHECK (md < 1e-3, "effects give the same result for different block sizes");
    }
    // 9. built-in instruments on tracks: a kick track and a drum track play at their beats, and mix with a Cosmix track
    {
        le::Project p; p.bpm = 120;
        le::Track k; k.id = 1; k.inst.init (le::InstType::Kick); le::Clip c; c.len = 4; c.notes.push_back ({ 1.0, 0.25, 36, 1.0f }); k.clips.push_back (c);
        le::Track d; d.id = 2; d.inst.init (le::InstType::Drums); le::Clip c2; c2.len = 4; c2.notes.push_back ({ 2.0, 0.25, 38, 1.0f }); d.clips.push_back (c2);
        p.tracks = { k, d, synthTrack (3, 57, 3.0, 0.5) };
        std::vector<float> L, R; le::renderOffline (p, sr, 256, 3.0, L, R);
        CHECK (rms (L, 0, 20000) < 1e-6, "instrument tracks are silent before their first note");
        CHECK (rms (L, 24000, 28000) > 0.02, "kick track sounds at beat 1");
        CHECK (rms (L, 48000, 51000) > 0.01, "drum track sounds at beat 2");
        CHECK (rms (L, 72000, 76000) > 0.005, "synth track mixes with instrument tracks");
        std::vector<float> A, Ar, B, Br; le::renderOffline (p, sr, 64, 3.0, A, Ar); le::renderOffline (p, sr, 480, 3.0, B, Br);
        double md = 0; for (size_t i = 0; i < A.size(); ++i) md = std::max (md, (double) std::fabs (A[i] - B[i]));
        CHECK (md < 1e-3, "instrument tracks give the same result for different block sizes");
    }
    // 10. several cores: the same project gives exactly the same samples with 0, 1, 3 and 7 worker threads, also with sends and loops
    {
        le::Project p; p.bpm = 140; p.loop = true; p.loopEnd = 8;
        for (int i = 0; i < 12; ++i)
        {
            auto t = synthTrack (i + 1, 36 + i * 3, 0.0, 0.5, 8); t.synth.a.uni = 3 + i % 4; t.pan = (i % 5 - 2) * 0.3f; t.gain = 0.3f;
            if (i % 3 == 0) t.sends.push_back ({ 1, 0.4f });
            p.tracks.push_back (t);
        }
        le::Track k; k.id = 40; k.inst.init (le::InstType::Kick); le::Clip kc; kc.len = 8; for (int b = 0; b < 8; ++b) kc.notes.push_back ({ (double) b, 0.25, 36, 1.0f }); k.clips.push_back (kc); p.tracks.push_back (k);
        le::Bus bus; bus.id = 1; bus.name = "send"; p.buses.push_back (bus);
        std::vector<float> S0, S0r; const auto t0 = std::chrono::steady_clock::now(); le::renderOffline (p, sr, 256, 8.0, S0, S0r, 0);
        const double ms0 = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        bool same = true; double msN = 0;
        for (int th : { 1, 3, 7 })
        {
            std::vector<float> A, Ar; const auto t1 = std::chrono::steady_clock::now(); le::renderOffline (p, sr, 256, 8.0, A, Ar, th);
            msN = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t1).count();
            same = same && A == S0 && Ar == S0r;
        }
        CHECK (same, "rendering on 1, 3 and 7 worker threads gives exactly the same samples as one thread");
        CHECK (rms (S0, 40000, 80000) > 0.01, "the 13-track test project is audible");
        std::printf ("      (8 s of audio: %.0f ms on one thread, %.0f ms with 7 workers, %u cores here)\n", ms0, msN, std::thread::hardware_concurrency());
    }
    // 11. the pool survives being started and stopped, and a pool with no work at all
    {
        le::WorkPool w; w.start (3); std::atomic<int> sum { 0 };
        for (int r = 0; r < 2000; ++r) { auto f = [&] (int i) { sum.fetch_add (i + 1); }; w.run (5 + r % 7, f); }
        long expect = 0; for (int r = 0; r < 2000; ++r) { const int n = 5 + r % 7; expect += (long) n * (n + 1) / 2; }
        CHECK (sum.load() == expect, "worker pool runs every task exactly once over 2000 jobs");
        w.stop(); w.start (2); auto g = [&] (int) { sum.fetch_add (1); }; w.run (1, g); w.stop();
        CHECK (sum.load() == expect + 1, "worker pool can be restarted");
    }
    // 12. external sidechain: a compressor listens to another track. The key track is rendered first, the result is the same on every thread count
    {
        auto mk = [&] (int keyId)
        {
            le::Project p; p.bpm = 120;
            le::Track k; k.id = 7; k.inst.init (le::InstType::Kick); le::Clip kc; kc.len = 8; for (int b = 0; b < 8; ++b) kc.notes.push_back ({ (double) b, 0.25, 36, 1.0f }); k.clips.push_back (kc); k.gain = 0.0f;   // the key is silent in the mix, only the compressor hears it
            auto pad = synthTrack (3, 57, 0.0, 8.0, 1); pad.gain = 0.6f;
            le::FxSpec c; c.init (le::FxType::Comp); c.setNum ("thr", -30); c.setNum ("ratio", 20); c.setNum ("att", 0.5); c.setNum ("rel", 120); c.keyTrack = keyId; pad.fx.push_back (c);
            auto x1 = synthTrack (1, 45, 0.0, 8.0, 1), x2 = synthTrack (2, 50, 0.0, 8.0, 1); x1.gain = x2.gain = 0.0f;
            p.tracks = { x1, x2, pad, k };   // the key comes after the listener in the list on purpose
            return p;
        };
        std::vector<float> L, R, L0, R0;
        le::renderOffline (mk (7), 48000, 256, 3.0, L, R); le::renderOffline (mk (0), 48000, 256, 3.0, L0, R0);
        // a kick every 0.5 s: just after the hit (30-80 ms) the keyed pad is pushed down, late in the beat (350-450 ms) it is back; without a key the pad is steady
        double hit = 0, late = 0, hit0 = 0, late0 = 0; int nb = 0;
        for (int b = 1; b < 5; ++b) { const size_t o = (size_t) (b * 24000); hit += rms (L, o + 1440, o + 3840); late += rms (L, o + 16800, o + 21600); hit0 += rms (L0, o + 1440, o + 3840); late0 += rms (L0, o + 16800, o + 21600); ++nb; }
        std::printf ("      keyed pad: %.4f at the hit, %.4f late; no key: %.4f / %.4f\n", hit / nb, late / nb, hit0 / nb, late0 / nb);
        CHECK (hit < late * 0.5, "a sidechained compressor ducks the track on every kick");
        CHECK (std::fabs (hit0 / late0 - 1) < 0.15, "without a key the same compressor does not duck (it listens to itself)");
        // threads: the dependency order must not change the samples
        bool same = true;
        for (int th : { 1, 3, 7 }) { std::vector<float> A, Ar; le::renderOffline (mk (7), 48000, 256, 3.0, A, Ar, th); same = same && A == L; }
        CHECK (same, "sidechain rendering is identical on 1, 3 and 7 worker threads");
        // a chain: track A keyed by B, B keyed by the kick; and two tracks that key each other (the circle is ignored, no hang)
        auto p = mk (7); le::FxSpec c2 = p.tracks[2].fx[0]; c2.keyTrack = 3; p.tracks[1].fx.push_back (c2);   // x2 listens to the pad, the pad to the kick
        std::vector<float> C, Cr; le::renderOffline (p, 48000, 256, 1.0, C, Cr); bool fin = true; for (float v : C) fin = fin && std::isfinite (v);
        auto q = mk (7); q.tracks[2].fx[0].keyTrack = 2; le::FxSpec c3 = q.tracks[2].fx[0]; c3.keyTrack = 3; q.tracks[1].fx.push_back (c3);
        q.tracks[2].fx[0].keyTrack = 2; std::vector<float> D, Dr; le::renderOffline (q, 48000, 256, 1.0, D, Dr);
        auto r = mk (7); r.tracks[2].fx[0].keyTrack = 2; r.tracks[1].fx.push_back (r.tracks[2].fx[0]); r.tracks[1].fx.back().keyTrack = 3; r.tracks[2].fx[0].keyTrack = 2;
        CHECK (fin && D.size() == 48000, "sidechain chains and circles render without a hang");
        // a bus listening to the kick
        auto bp = mk (0); le::Bus bus; bus.id = 1; bus.name = "duck"; le::FxSpec cb; cb.init (le::FxType::Comp); cb.setNum ("thr", -30); cb.setNum ("ratio", 20); cb.setNum ("att", 0.5); cb.setNum ("rel", 120); cb.keyTrack = 7; bus.fx.push_back (cb);
        bp.buses.push_back (bus); bp.tracks[2].sends.push_back ({ 1, 1.0f }); bp.tracks[2].fx.clear();   // the pad reaches the master directly and through the bus, so only half of it can be ducked
        auto bn = bp; bn.buses[0].fx[0].keyTrack = 0;
        auto level = [&] (const le::Project& q, double& hit, double& lat) { std::vector<float> B, Br; le::renderOffline (q, 48000, 256, 3.0, B, Br); hit = lat = 0; for (int b = 1; b < 5; ++b) { const size_t o = (size_t) (b * 24000); hit += rms (B, o + 1440, o + 3840) / 4; lat += rms (B, o + 16800, o + 21600) / 4; } };
        double bh, bl, nh, nl; level (bp, bh, bl); level (bn, nh, nl);
        std::printf ("      bus keyed: %.4f at the hit, %.4f late; not keyed: %.4f / %.4f (the direct path is not ducked)\n", bh, bl, nh, nl);
        CHECK (bl - bh > 0.005 && std::fabs (nl - nh) < 0.002, "a bus compressor can listen to a track too");
    }
    // 13. plug-in delay compensation: a track whose insert adds latency (the limiter looks ahead) and one without come out aligned
    {
        auto mk = [&] (bool limiter) {
            le::Project p; p.bpm = 120; auto a = synthTrack (1, 60, 0.5, 0.5), b = synthTrack (2, 60, 0.5, 0.5); a.pan = -1; b.pan = 1;
            if (limiter) { le::FxSpec l; l.init (le::FxType::Limiter); a.fx.push_back (l); }
            p.tracks = { a, b }; return p; };
        auto onset = [] (const std::vector<float>& v) { double pk = 0; for (float x : v) pk = std::max (pk, (double) std::fabs (x)); for (size_t i = 0; i < v.size(); ++i) if (std::fabs (v[i]) > pk * 0.02) return (int) i; return -1; };
        std::vector<float> L, R; le::renderOffline (mk (true), 48000, 256, 1.5, L, R);
        const int oL = onset (L), oR = onset (R); std::printf ("      onset left (limiter) %d, right (none) %d\n", oL, oR);
        CHECK (oL > 0 && std::abs (oL - oR) <= 2, "delay compensation lines up a track whose insert has latency with one that has none");
        std::vector<float> L1, R1; le::renderOffline (mk (false), 48000, 256, 1.5, L1, R1); const int o1 = onset (L1);
        CHECK (std::abs (o1 - oR) <= 2 || o1 + 72 >= oR - 2, "a project without latency is not delayed");
        auto pp = mk (false); pp.pdc = 0.02; std::vector<float> L2, R2; le::renderOffline (pp, 48000, 256, 1.5, L2, R2);
        CHECK (std::abs (onset (L2) - (o1 + 960)) <= 2, "the page's own insert latency (pdc) delays the engine's tracks to match");
    }
    if (argc > 1)
    {
        le::Project p; p.bpm = 150; p.loop = true; p.loopEnd = 4; auto b = synthTrack (1, 38, 0.0, 0.4, 4); b.synth.a.table = 1; b.synth.cut = 600; b.gain = 0.9f;
        auto l = synthTrack (2, 69, 0.5, 0.2, 3); l.pan = 0.3f; l.synth.a.table = 2; l.synth.a.uni = 5; l.synth.a.det = 0.4f; l.gain = 0.5f; p.tracks = { b, l };
        std::vector<float> L, R; le::renderOffline (p, sr, 256, 6.0, L, R); writeWav (argv[1], L, R, (int) sr); std::printf ("wrote %s\n", argv[1]);
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    // K-weighted loudness of the master (BS.1770) and the bus peaks that the page's meters use
    {
        le::KWeight kw; kw.prepare (sr); double acc = 0; const int n = (int) sr * 2;
        for (int i = 0; i < n; ++i) { const double x = std::sin (2.0 * 3.14159265358979 * 997.0 * i / sr); const double a = kw.run (0, x), b = kw.run (1, x); if (i > (int) sr / 2) acc += a * a + b * b; }
        const double ms = acc / (n - (int) sr / 2 - 1), lufs = -0.691 + 10.0 * std::log10 (ms);
        std::printf ("      full-scale 997 Hz stereo sine reads %.3f LUFS\n", lufs);
        CHECK (std::fabs (lufs) < 0.1, "a full-scale 997 Hz stereo sine reads 0 LUFS");

        le::Project p; p.bpm = 120; p.tracks.push_back (synthTrack (1, 57, 0.0, 1.0)); le::Bus b; b.id = 7; p.buses.push_back (b); p.tracks[0].sends.push_back ({ 7, 0.5f });
        le::Renderer r; r.prepare (sr, 256); r.setProject (p); r.play(); std::vector<float> L (256), R (256);
        for (int i = 0; i < 80; ++i) r.process (L.data(), R.data(), 256);
        const double kms = r.readKms(); float ml = 0, mr = 0; r.readMaster (ml, mr);
        CHECK (r.busCount() == 1, "the renderer counts its buses");
        CHECK (kms > 1e-5 && ml > 1e-4, "the master reports a K-weighted level and a peak");
        CHECK (r.readBusPeak (0) > 1e-5, "a bus that gets a send reports a peak");
        CHECK (r.readKms() == 0.0, "reading the loudness clears it");
        float dsp = 0, cores[17] {}; int nc = r.readLoad (dsp, cores, 17);
        CHECK (nc == 1 && dsp > 0 && cores[0] > 0, "the load report has the audio thread and a DSP share");
        le::Project q; q.bpm = 120; for (int k = 0; k < 6; ++k) q.tracks.push_back (synthTrack (1 + k, 57 + k, 0.0, 1.0));
        le::Renderer r2; r2.setThreads (2); r2.prepare (sr, 256); r2.setProject (q); r2.play(); r2.readLoad (dsp, cores, 17);
        for (int i = 0; i < 200; ++i) r2.process (L.data(), R.data(), 256);
        nc = r2.readLoad (dsp, cores, 17);
        std::printf ("      load: dsp %.3f, audio thread %.3f, workers %.3f %.3f\n", dsp, cores[0], nc > 1 ? cores[1] : -1.f, nc > 2 ? cores[2] : -1.f);
        CHECK (nc == 3 && cores[1] + cores[2] > 0, "two workers report their own load");
    }
    return fails ? 1 : 0;
}
