// The Wavetable synth's own effect rack (a port of the page's wfx*): eight slots in series after the voices, every slot one effect plus its own LFO
// that moves one of the effect's parameters. Included by Inst.h after Shaper (the distortion uses it); needs Fx.h (Biquad, PartConv).
// Audio thread: slots are created and rebuilt lazily, a reverb builds its impulse response a few partitions per block.
// This file is included inside namespace le (see Inst.h).
#pragma once

class WtRack
{
public:
    static constexpr int kSub = 16;          // parameters and the slot LFO are updated every 16 samples

    void prepare (double s) { sr = s; for (auto& sl : S) sl = Slot(); }
    static bool anyActive (const WtCfg& C) { for (const auto& d : C.fx) if (d.on && d.ty > 0 && d.ty < 9) return true; return false; }
    // control thread, on a brand new instrument: the reverb impulse responses are ready before the first block
    void warm (const WtCfg& C)
    {
        for (int i = 0; i < 8; ++i) if (C.fx[i].on && C.fx[i].ty == 6) { Slot& s = S[(size_t) i]; make (s, C.fx[i]); static_cast<ReverbE*> (s.fx.get())->warm (C.fx[i].p); }
    }
    void process (float* L, float* R, int n, const WtCfg& C)
    {
        for (int i = 0; i < 8; ++i)
        {
            const WfxSlot& d = C.fx[i]; Slot& s = S[(size_t) i];
            if (! d.on || d.ty <= 0 || d.ty >= 9) { if (s.fx) { s.fx.reset(); s.ty = 0; } continue; }
            if (s.ty != d.ty || ! s.fx) make (s, d);
            const int nP = wfxDef (d.ty).n, opt = wfxDef (d.ty).opt;
            for (int j = 0; j < 8; ++j) s.tgt[j] = d.p[j];
            if (s.fresh) { for (int j = 0; j < 8; ++j) s.cur[j] = s.tgt[j]; s.aCur = d.a; s.fresh = false; }
            for (int o = 0; o < n; o += kSub)
            {
                const int m = std::min (kSub, n - o);
                const double k = 1.0 - std::exp (-(double) m / (sr * 0.015));           // the page moves every parameter with setTargetAtTime(.015)
                for (int j = 0; j < nP; ++j) s.cur[j] = (opt >> j) & 1 ? s.tgt[j] : s.cur[j] + (s.tgt[j] - s.cur[j]) * k;
                s.aCur += (d.a - s.aCur) * k;
                static const double divs[8] { 16, 8, 4, 2, 1, 0.5, 0.25, 0.125 };
                const double f = std::max (0.01, d.sync ? (C.bpm / 60.0) / divs[std::max (0, std::min (7, d.div))] : d.rate);
                const double q = s.ph + f * (m * 0.5) / sr;                              // the LFO in the middle of this piece
                double mv = 0, sl = 0;
                if (d.d > 0)
                {
                    mv = lfo (d.sh, q - std::floor (q)) * s.aCur;
                    const double e0 = s.ph, e1 = s.ph + f * m / sr, v0 = lfo (d.sh, e0 - std::floor (e0)) * s.aCur, v1 = lfo (d.sh, e1 - std::floor (e1)) * s.aCur;
                    if (std::fabs (v1 - v0) < 0.5) sl = (v1 - v0) / m;                       // not across a jump of the saw or the square
                }
                s.ph += f * m / sr; s.ph -= std::floor (s.ph);
                s.fx->run (L + o, R + o, m, s.cur, d.d, mv, C.bpm, sl);
            }
        }
    }

private:
    // the shapes of Web Audio's oscillators: sine, triangle, sawtooth, square (all start at phase 0)
    static double lfo (int sh, double p)
    {
        switch (sh)
        {
            case 1: return p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4;
            // Chromium's band-limited saw and square are scaled so that their Gibbs overshoot reaches 1: the flat parts sit at 0.848
            case 2: return (p < 0.5 ? 2 * p : 2 * p - 2) * 0.848;
            case 3: return p < 0.5 ? 0.848 : -0.848;
            default: return std::sin (2 * kPiD * p);
        }
    }
    static double wetG (double mix, double mod) { return std::sin (mix * kPiD / 2) + mod; }      // the page's dry/wet crossfade, mod added to both gains (wet +, dry -)
    static double dryG (double mix, double mod) { return std::cos (mix * kPiD / 2) - mod; }
    static double detune (double f, double cents) { return cents == 0 ? f : f * std::pow (2.0, cents / 1200.0); }

    struct Eff
    {
        virtual ~Eff() = default;
        // P: the smoothed parameters; d: the destination of the LFO (0 none); mv: the LFO value times its depth
        virtual void run (float* L, float* R, int m, const double* P, int d, double mv, double bpm, double sl) = 0;      // sl: the change of mv per sample over this piece
        double sr = 48000;
    };
    // a delay line with linear interpolation, like Web Audio's DelayNode
    struct Line
    {
        std::vector<float> b; int w = 0, mask = 0;
        void init (int minSize) { int n = 16; while (n < minSize) n <<= 1; b.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
        float read (double dt) const
        {
            const double pos = (double) w - dt; const double fl = std::floor (pos); const int i0 = (int) fl; const double fr = pos - fl;
            return (float) ((double) b[(size_t) (i0 & mask)] * (1 - fr) + (double) b[(size_t) ((i0 + 1) & mask)] * fr);
        }
    };

    // ---- distortion: a gain, the page's curve through a 4x oversampled shaper, a low-pass (tone), a 22 Hz high-pass, an output gain ----
    struct DistE : Eff
    {
        void run (float* L, float* R, int m, const double* P, int d, double mv, double, double) override
        {
            const int ty = std::max (0, std::min (3, (int) P[0]));
            if (ty != curTy) { curve (ty); sh.setRaw (cv, 2048, ty); curTy = ty; }
            const bool fold = ty == 3; const double drive = P[1];
            const double pre = (fold ? 0.1 + 0.9 * drive : 0.4 + drive * 24) + (d == 1 ? mv * 10 : 0);
            tone.set (Biquad::LP, sr, detune (P[2], d == 2 ? mv * 2400 : 0), qLpWeb (0.5)); hp.set (Biquad::HP, sr, 22, qLpWeb (0.5));
            const double post = dbToLin (P[3]) / (fold ? 1.0 : std::sqrt (1 + drive * 5)), wg = wetG (P[4], d == 3 ? mv : 0), dg = dryG (P[4], d == 3 ? mv : 0);
            float* ch[2] { L, R };
            for (int c = 0; c < 2; ++c)
            {
                for (int i = 0; i < m; ++i) tmp[i] = (float) ((double) ch[c][i] * pre);
                sh.process (tmp, m, c);
                for (int i = 0; i < m; ++i)
                {
                    const double y = hp.run (c, tone.run (c, (double) tmp[i])) * post; float& r = wd[c][(size_t) wi[c]]; const double yd = r; r = (float) y; wi[c] = (wi[c] + 1) % kWetLat;
                    ch[c][i] = (float) ((double) ch[c][i] * dg + yd * wg);
                }
            }
        }
        void curve (int ty)
        {
            for (int i = 0; i < 2048; ++i)
            {
                const double x = (double) i / 2047 * 2 - 1; double y;
                switch (ty)
                {
                    case 1: y = std::max (-1.0, std::min (1.0, x)); break;
                    case 2: y = x >= 0 ? std::tanh (x * 1.6) / std::tanh (1.6) : std::tanh (x * 0.9) / std::tanh (0.9) * 0.8; break;
                    case 3: y = std::sin (x * kPiD * 2.5); break;
                    default: y = std::tanh (x * 2) / std::tanh (2.0);
                }
                cv[i] = (float) y;
            }
        }
        // Chromium's 4x oversampling shaper answers about 193 samples late, ours about 16: the difference is added to the wet signal, so a dry/wet mix has the same phase relation as in the page
        static constexpr int kWetLat = 177;
        Shaper sh; Biquad tone, hp; float cv[2048] {}, tmp[kSub] {}, wd[2][kWetLat] {}; int curTy = -1, wi[2] { 0, 0 };
    };

    // ---- chorus and flanger: a delay per channel moved by an LFO (the right one the other way round), the flanger with feedback ----
    struct ModDelayE : Eff
    {
        explicit ModDelayE (bool flange) : fl (flange) {}
        void run (float* L, float* R, int m, const double* P, int d, double mv, double, double) override
        {
            if (line[0].b.empty()) { line[0].init ((int) (sr * 0.1) + 4); line[1].init ((int) (sr * 0.1) + 4); }
            const double rate = P[0] + (d == 1 ? mv * (fl ? 2 : 3) : 0), depth = P[1] * (fl ? 0.0025 : 0.006) + (d == 2 ? mv * (fl ? 0.003 : 0.004) : 0), base = P[2] / 1000;
            const double fb = fl ? P[3] + (d == 3 ? mv * 0.5 : 0) : 0, mix = fl ? P[4] : P[3]; const int md = fl ? 4 : 3;
            const double wg = wetG (mix, d == md ? mv : 0), dg = dryG (mix, d == md ? mv : 0), lo = 0.0;
            float* ch[2] { L, R };
            for (int i = 0; i < m; ++i)
            {
                ph += 2 * kPiD * rate / sr; if (ph > 1e6 || ph < -1e6) ph = std::fmod (ph, 2 * kPiD);
                const double s = std::sin (ph);
                for (int c = 0; c < 2; ++c)
                {
                    Line& ln = line[c]; const double dt = std::max (lo, std::min (0.1, base + (c == 0 ? s : -s) * depth)) * sr, x = ch[c][i];
                    float o;
                    if (fl) { o = ln.read (dt); ln.b[(size_t) ln.w] = (float) (x + fb * (double) hist[c][(size_t) hi]); hist[c][(size_t) hi] = o; }
                    else { ln.b[(size_t) ln.w] = (float) x; o = ln.read (dt); }
                    ln.w = (ln.w + 1) & ln.mask;
                    ch[c][i] = (float) (x * dg + (double) o * wg);
                }
                hi = (hi + 1) & (kLoop - 1);
            }
        }
        // Web Audio breaks a feedback loop with one render quantum (128 samples): the fed-back sound arrives that much later than the delay time says
        static constexpr int kLoop = 128;
        bool fl; Line line[2]; double ph = 0; float hist[2][kLoop] {}; int hi = 0;
    };

    // ---- phaser: six all-pass filters whose frequency an LFO sweeps ----
    struct PhaserE : Eff
    {
        void run (float* L, float* R, int m, const double* P, int d, double mv, double, double) override
        {
            const double rate = P[0] + (d == 1 ? mv * 3 : 0), dep = P[1] * 2400 + (d == 2 ? mv * 1500 : 0);
            const double mid = ph + 2 * kPiD * rate * (m * 0.5) / sr; ph += 2 * kPiD * rate * m / sr; if (ph > 1e6 || ph < -1e6) ph = std::fmod (ph, 2 * kPiD);
            const double f = detune (P[2], std::sin (mid) * dep + (d == 3 ? mv * 2400 : 0)), wg = wetG (P[4], d == 4 ? mv : 0), dg = dryG (P[4], d == 4 ? mv : 0);
            for (auto& a : ap) a.set (Biquad::AP, sr, f, P[3]);
            float* ch[2] { L, R };
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < m; ++i) { const double x = ch[c][i]; double y = x; for (auto& a : ap) y = a.run (c, y); ch[c][i] = (float) (x * dg + y * wg); }
        }
        Biquad ap[6]; double ph = 0;
    };

    // ---- delay: stereo delay lines with a low-passed feedback, normal or ping-pong, free or tempo-synced time ----
    struct DelayE : Eff
    {
        void run (float* L, float* R, int m, const double* P, int d, double mv, double bpm, double sl) override
        {
            if (line[0].b.empty()) { line[0].init ((int) (sr * 2) + 8); line[1].init ((int) (sr * 2) + 8); }
            static const double divs[8] { 16, 8, 4, 2, 1, 0.5, 0.25, 0.125 };
            double tm;
            if (P[0] > 0.5)
            {
                const double tt = divs[std::max (0, std::min (7, (int) P[2]))] * 60.0 / std::max (30.0, bpm);
                tmS = tmFresh ? tt : tmS + (tt - tmS) * (1.0 - std::exp (-(double) m / (sr * 0.015))); tmFresh = false; tm = tmS;
            }
            else { tm = P[1] / 1000; tmFresh = true; }
            const double fb = P[3] + (d == 2 ? mv * 0.4 : 0), pp = P[5];
            lp.set (Biquad::LP, sr, P[4], qLpWeb (0.5));
            const double wg = wetG (P[6], d == 3 ? mv : 0), dg = dryG (P[6], d == 3 ? mv : 0);
            for (int i = 0; i < m; ++i)
            {
                const double dt = std::max (0.0, std::min (2.0, tm + (d == 1 ? (mv + sl * (i - (m - 1) * 0.5)) * 0.15 : 0.0))) * sr;      // the time glides over the piece, so there are no steps
                const double xl = L[i], xr = R[i], oL = line[0].read (dt), oR = line[1].read (dt);
                const double sL = lp.run (0, oL), sR = lp.run (1, oR);
                // Web Audio breaks the feedback loops with one render quantum (128 samples): the left line's own feedback and its way over to the right line arrive that much
                // later than the delay time says, the right line's own feedback too, the way from the right line to the left one does not
                const double dL = (double) hist[0][(size_t) hi] * fb, dR = (double) hist[1][(size_t) hi] * fb;
                hist[0][(size_t) hi] = (float) sL; hist[1][(size_t) hi] = (float) sR; hi = (hi + 1) & (kLoop - 1);
                line[0].b[(size_t) line[0].w] = (float) (xl + pp * xr + (1 - pp) * dL + pp * sR * fb);
                line[1].b[(size_t) line[1].w] = (float) ((1 - pp) * xr + (1 - pp) * dR + pp * dL);
                for (auto& ln : line) ln.w = (ln.w + 1) & ln.mask;
                L[i] = (float) (xl * dg + oL * wg); R[i] = (float) (xr * dg + oR * wg);
            }
        }
        static constexpr int kLoop = 128;     // see ModDelayE
        Line line[2]; Biquad lp; double tmS = 0; bool tmFresh = true; float hist[2][kLoop] {}; int hi = 0;
    };

    // ---- reverb: pre-delay, high-pass, convolution with a decaying noise (the page's wfxIR), low-pass ----
    struct ReverbE : Eff
    {
        void warm (const double* P) { ensure (P[0], true); }
        void run (float* L, float* R, int m, const double* P, int d, double mv, double, double) override
        {
            ensure (P[0], false);
            if (pd[0].b.empty()) { pd[0].init ((int) (sr * 0.2) + 8); pd[1].init ((int) (sr * 0.2) + 8); }
            const double dt = std::max (0.0, std::min (0.2, P[1] / 1000 + (d == 1 ? mv * 0.05 : 0))) * sr;
            hp.set (Biquad::HP, sr, P[2], qLpWeb (0.5)); lp.set (Biquad::LP, sr, P[3], qLpWeb (0.5));
            const double wg = wetG (P[4], d == 2 ? mv : 0), dg = dryG (P[4], d == 2 ? mv : 0);
            for (int i = 0; i < m; ++i)
            {
                float* ch[2] { L, R };
                for (int c = 0; c < 2; ++c) { Line& ln = pd[c]; ln.b[(size_t) ln.w] = ch[c][i]; xin[c][i] = (float) hp.run (c, (double) ln.read (dt)); ln.w = (ln.w + 1) & ln.mask; }
            }
            if (! cv.has()) return;                                                       // the first impulse response is still being built: the sound passes unchanged
            cv.conv (0, xin[0], w[0], m); cv.conv (1, xin[1], w[1], m);
            const double sc = cv.scale();
            for (int i = 0; i < m; ++i)
            {
                const double xl = L[i], xr = R[i];
                L[i] = (float) (xl * dg + lp.run (0, (double) w[0][i] * sc) * wg); R[i] = (float) (xr * dg + lp.run (1, (double) w[1][i] * sc) * wg);
            }
        }
        // the page's impulse response: stereo noise, low-passed more and more, with an exponential decay and a 4 ms fade-in
        void ensure (double sec, bool now)
        {
            sec = std::max (0.3, std::min (8.0, sec));
            const double need = std::min (10.0, sec * 1.15) + 0.02;
            if (need > cap) { cap = std::max (need, 2.6); cv.prepare (sr, cap); }          // a longer response than ever before: the convolver gets bigger (and starts over)
            if (cv.building()) { cv.step (24); return; }
            if (cv.has() && std::fabs (sec - cv.tag()) <= 0.005 * cv.tag()) return;
            const int n = std::max (2048, (int) std::lround (sr * std::min (10.0, sec * 1.15))); const double srr = sr;
            struct St { uint32_t s[2] { 7932u, 15851u }; double lp[2] { 0, 0 }; };
            auto st = std::make_shared<St>();
            auto gen = [st, sec, srr] (int c, int i)
            {
                st->s[c] = st->s[c] * 1664525u + 1013904223u; const double nz = (double) st->s[c] / 2147483648.0 - 1, tt = i / srr;
                const double env = std::exp (-6.9 * tt / sec) * std::min (1.0, i / (srr * 0.004));
                st->lp[c] += (nz - st->lp[c]) * (0.9 - 0.7 * std::min (1.0, tt / sec));
                return (double) (float) (st->lp[c] * env);
            };
            if (now || ! cv.has()) cv.buildNow (n, sec, gen); else cv.start (n, sec, gen);
        }
        PartConv cv; double cap = 0; Line pd[2]; Biquad hp, lp; float xin[2][kSub] {}, w[2][kSub] {};
    };

    // ---- EQ: low shelf, bell, high shelf ----
    struct EqE : Eff
    {
        void run (float* L, float* R, int m, const double* P, int d, double mv, double, double) override
        {
            lo.set (Biquad::LowShelf, sr, P[1], 0.7071067811865476, P[0] + (d == 3 ? mv * 12 : 0));
            mi.set (Biquad::Peak, sr, detune (P[3], d == 1 ? mv * 2400 : 0), P[4], P[2] + (d == 2 ? mv * 12 : 0));
            hi.set (Biquad::HighShelf, sr, P[6], 0.7071067811865476, P[5] + (d == 4 ? mv * 12 : 0));
            float* ch[2] { L, R };
            for (int c = 0; c < 2; ++c) for (int i = 0; i < m; ++i) ch[c][i] = (float) hi.run (c, mi.run (c, lo.run (c, (double) ch[c][i])));
        }
        Biquad lo, mi, hi;
    };

    // ---- filter: one biquad, or two for 24 dB (at 12 dB the second is an all-pass, like the page); Web Audio's Q is in dB for low-pass and high-pass ----
    struct FilterE : Eff
    {
        void run (float* L, float* R, int m, const double* P, int d, double mv, double, double) override
        {
            const int ty = std::max (0, std::min (3, (int) P[0])); const bool s24 = P[1] >= 24;
            const double fr = detune (P[2], d == 1 ? mv * 4800 : 0), q = (s24 ? std::max (0.3, P[3] * 0.7) : P[3]) + (d == 2 ? mv * 6 : 0);
            static const Biquad::Kind K[4] { Biquad::LP, Biquad::HP, Biquad::BP, Biquad::Notch };
            const double qq = ty < 2 ? qLpWeb (q) : q;
            a.set (K[ty], sr, fr, qq);
            if (s24) b.set (K[ty], sr, fr, qq); else b.set (Biquad::AP, sr, fr, q);
            const double wg = wetG (P[4], d == 3 ? mv : 0), dg = dryG (P[4], d == 3 ? mv : 0);
            float* ch[2] { L, R };
            for (int c = 0; c < 2; ++c) for (int i = 0; i < m; ++i) { const double x = ch[c][i]; ch[c][i] = (float) (x * dg + b.run (c, a.run (c, x)) * wg); }
        }
        Biquad a, b;
    };

    struct Slot { int ty = 0; std::unique_ptr<Eff> fx; double tgt[8] {}, cur[8] {}, aCur = 0, ph = 0; bool fresh = true; };
    void make (Slot& s, const WfxSlot& d)
    {
        switch (d.ty)
        {
            case 1: s.fx = std::make_unique<DistE>(); break;
            case 2: s.fx = std::make_unique<ModDelayE> (false); break;
            case 3: s.fx = std::make_unique<ModDelayE> (true); break;
            case 4: s.fx = std::make_unique<PhaserE>(); break;
            case 5: s.fx = std::make_unique<DelayE>(); break;
            case 6: s.fx = std::make_unique<ReverbE>(); break;
            case 7: s.fx = std::make_unique<EqE>(); break;
            default: s.fx = std::make_unique<FilterE>(); break;
        }
        s.fx->sr = sr; s.ty = d.ty; s.fresh = true; s.ph = 0;
    }
    double sr = 48000; Slot S[8];
};
