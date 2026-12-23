// 808 Bass / Kick: the native voice against the page's e8Voice (numbers rendered by Chromium's Web Audio at 120 bpm, one track, no master; see the page's test notes).
#include "../Source/Host.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include <array>
using namespace le;
struct Set { const char* k; float n; const char* s; };
struct Case { const char* name; std::vector<Set> cfg; std::vector<std::array<float,3>> notes; std::vector<double> rms; };
static const Case cases[] = {
    { "base", {  }, { {33,0.0,1.0} }, { 0.35625,0.24846,0.13077,0.00017 } },
    { "tri", { {"sh",0.0f,"tri"} }, { {33,0.0,1.0} }, { 0.28914,0.19581,0.10095,0.00013 } },
    { "hybrid", { {"sh",0.0f,"hybrid"} }, { {33,0.0,1.0} }, { 0.38993,0.28375,0.15388,0.0002 } },
    { "sat", { {"sh",0.0f,"sat"} }, { {33,0.0,1.0} }, { 0.40867,0.2898,0.15404,0.0002 } },
    { "noise", { {"noise",0.5f,nullptr},{"click",0.0f,nullptr} }, { {33,0.0,1.0} }, { 0.35625,0.24911,0.13149,0.00017 } },
    { "atk", { {"atk",80.0f,nullptr} }, { {33,0.0,1.0} }, { 0.31164,0.30943,0.1703,0.00022 } },
    { "fine", { {"fine",100.0f,nullptr} }, { {33,0.0,1.0} }, { 0.35512,0.24909,0.13002,0.00016 } },
    { "ktoff", { {"kt",0.0f,nullptr} }, { {45,0.0,1.0} }, { 0.35663,0.24611,0.13006,0.00018 } },
    { "oct", { {"oct",1.0f,nullptr} }, { {33,0.0,1.0} }, { 0.34803,0.24352,0.1283,0.00016 } },
    { "dat", { {"dat",20.0f,nullptr},{"dive",12.0f,nullptr},{"divet",60.0f,nullptr} }, { {33,0.0,1.0} }, { 0.35537,0.24816,0.13091,0.00017 } },
    { "gc1", { {"gl",150.0f,nullptr},{"gc",1.0f,nullptr},{"dive",0.0f,nullptr} }, { {33,0.0,2.0},{40,1.0,1.0} }, { 0.35337,0.24876,0.13103,0.21739 } },
    { "gc2", { {"gl",150.0f,nullptr},{"gc",2.0f,nullptr},{"dive",0.0f,nullptr} }, { {33,0.0,2.0},{40,1.0,1.0} }, { 0.35337,0.24876,0.13103,0.21755 } },
    { "vm2", { {"gl",150.0f,nullptr},{"vm",2.0f,nullptr},{"dive",0.0f,nullptr} }, { {33,0.0,0.5},{40,1.0,1.0} }, { 0.35338,0.23639,0.00559,0.21816 } },
    { "vm0", { {"gl",150.0f,nullptr},{"vm",0.0f,nullptr},{"dive",0.0f,nullptr} }, { {33,0.0,2.0},{40,1.0,1.0} }, { 0.35337,0.24875,0.13103,0.21842 } },
    { "res", { {"res",0.8f,nullptr},{"lp",0.4f,nullptr} }, { {33,0.0,1.0} }, { 0.35752,0.24934,0.13123,0.00017 } },
    { "slope", { {"slope",1.0f,nullptr},{"lp",0.35f,nullptr},{"wave",0.6f,nullptr} }, { {33,0.0,1.0} }, { 0.41103,0.30694,0.16881,0.00022 } },
    { "eq", { {"sub",1.0f,nullptr},{"punch",0.0f,nullptr},{"body",1.0f,nullptr} }, { {33,0.0,1.0} }, { 0.45495,0.31837,0.16742,0.00021 } },
    { "crush", { {"crush",0.6f,nullptr},{"drive",0.3f,nullptr} }, { {33,0.0,1.0} }, { 0.47695,0.44126,0.31059,0.00013 } },
    { "warm", { {"warm",0.8f,nullptr},{"drive",0.3f,nullptr} }, { {33,0.0,1.0} }, { 0.47413,0.43922,0.31047,0.00045 } },
    { "mix", { {"mix",0.5f,nullptr},{"drive",0.8f,nullptr},{"dm",0.0f,"hard"} }, { {33,0.0,1.0} }, { 0.32735,0.29911,0.27176,0.0014 } },
    { "soft", { {"soft",0.6f,nullptr} }, { {33,0.0,1.0} }, { 0.42386,0.35837,0.2344,0.00045 } },
    { "hard", { {"hard",0.6f,nullptr} }, { {33,0.0,1.0} }, { 0.47166,0.4468,0.35319,0.00063 } },
    { "ceil", { {"ceil",0.3f,nullptr} }, { {33,0.0,1.0} }, { 0.07108,0.04957,0.02609,3e-05 } },
    { "out", { {"out",0.5f,nullptr} }, { {33,0.0,1.0} }, { 0.17812,0.12423,0.06539,8e-05 } },
    { "tape", { {"dm",0.0f,"tape"},{"drive",0.6f,nullptr} }, { {33,0.0,1.0} }, { 0.49728,0.48455,0.43692,0.00129 } },
};
int main()
{
    int fails = 0; const double sr = 48000, scale = 0.6767;
    const double win[4][2] { { .02, .1 }, { .1, .3 }, { .3, .5 }, { .6, .9 } };
    for (const auto& c : cases)
    {
        InstSpec p; p.init (InstType::E808);
        for (const auto& s : c.cfg) { if (s.s) p.setStr (s.k, s.s); else p.setNum (s.k, s.n); }
        auto in = makeInst (InstType::E808, sr); const int N = (int) (3 * sr), B = 64; std::vector<float> L ((size_t) N), R ((size_t) N);
        struct Ev { int at; bool on; int pitch; }; std::vector<Ev> ev;
        for (auto& n : c.notes) { ev.push_back ({ (int) std::lround (n[1] * 0.5 * sr), true, (int) n[0] }); ev.push_back ({ (int) std::lround ((n[1] + n[2]) * 0.5 * sr), false, (int) n[0] }); }
        for (int pos = 0; pos < N; pos += B)
        {
            for (auto& e : ev) if (e.at >= pos && e.at < pos + B) { if (e.on) in->noteOn (e.pitch, 100.0f / 127.0f, p); else in->noteOff (e.pitch); }
            in->render (L.data() + pos, R.data() + pos, std::min (B, N - pos), p);
        }
        bool ok = true; char buf[256]; std::string line = std::string (c.name) + ":";
        for (int w = 0; w < 4; ++w)
        {
            double s = 0; int a = (int) (win[w][0] * sr), b = (int) (win[w][1] * sr); for (int i = a; i < b; ++i) s += (double) L[(size_t) i] * L[(size_t) i];
            const double r = std::sqrt (s / (b - a)) * scale, ref = c.rms[(size_t) w], tol = std::strcmp (c.name, "noise") == 0 ? 0.15 : 0.10;
            if (std::fabs (r - ref) > ref * tol + 0.004) ok = false;
            std::snprintf (buf, sizeof buf, " %.4f/%.4f", r, ref); line += buf;
        }
        std::printf ("%s %s\n", ok ? "ok:  " : "FAIL:", line.c_str()); if (! ok) ++fails;
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails); return fails ? 1 : 0;
}
