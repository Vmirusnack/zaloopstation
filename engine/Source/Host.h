// Loop Engine host: the same text protocol as the LoopEngine program (one JSON message per line), without JUCE.
// Used where there is no JUCE: the Android library. A platform layer owns the sound card and calls renderer.process();
// the page's commands come in through handle(), the state for the page is read with stateLine().
#pragma once
#include "Core.h"
#include "Json.h"

namespace le
{
inline FxSpec fxFromJson (const Json& fv, std::vector<std::string>& unsupported)
{
    FxSpec f;
    const std::string type = fv.str ("type");
    f.init (fxTypeFromName (type));
    if (f.type == FxType::None) unsupported.push_back (type);
    f.on = fv.boolean ("on", true);
    if (f.type == FxType::ProEq)
    {   // the Pro EQ band list: [{on,type,f,g,q,slope}, ...] and the output gain
        static const char* names[] = { "bell", "lowshelf", "highshelf", "lowcut", "highcut", "notch" };
        if (const Json* po = fv.get ("p"); po != nullptr && po->isObj())
        {
            f.v[ProEqFx::kOut] = (float) po->num ("out", 0);
            if (const Json* bs = po->get ("bands"); bs != nullptr && bs->isArr())
                for (size_t b = 0; b < bs->a.size() && b < (size_t) ProEqFx::kBands; ++b)
                {
                    const Json& bj = bs->a[b]; float* v = &f.v[b * 6]; int ty = 0; const std::string ts = bj.str ("type");
                    for (int k = 0; k < 6; ++k) if (ts == names[k]) ty = k;
                    v[0] = bj.boolean ("on", true) ? 1.0f : 0.0f; v[1] = (float) ty; v[2] = (float) bj.num ("f", 1000); v[3] = (float) bj.num ("g", 0); v[4] = (float) bj.num ("q", 1); v[5] = (float) bj.num ("slope", 12);
                }
        }
        return f;
    }
    if (const Json* po = fv.get ("p"); po != nullptr && po->isObj())
        for (const auto& kv : po->o)
        {
            if (kv.first == "custom" && f.type == FxType::KeyHarm) { if (kv.second.isArr()) { int nc = 0; for (const auto& e : kv.second.a) if (nc < 12) f.v[(size_t) 8 + nc++] = (float) e.num(); f.v[7] = (float) nc; } continue; }   // the user's own scale
            if (f.type == FxType::KeyHarm && kv.first == "mode") { static const char* km[] = { "Key & notes", "Follow track", "Listen" }; for (int i = 0; i < 3; ++i) if (kv.second.isStr() && kv.second.s == km[i]) f.v[20] = (float) i; continue; }   // what picks the notes: 1 = the notes another track plays
            if (f.type == FxType::KeyHarm && kv.first == "src") { f.v[21] = kv.second.isStr() ? (float) std::atoi (kv.second.s.c_str()) : (float) kv.second.num(); continue; }   // the id of that track
            if (kv.first == "sidechain") { f.keyTrack = kv.second.isStr() ? std::atoi (kv.second.s.c_str()) : (int) kv.second.num(); continue; }   // id of the track that keys a compressor
            if (kv.second.isStr()) f.setStr (kv.first, kv.second.s);
            else if (kv.second.isBool() || kv.second.isNum()) f.setNum (kv.first, kv.second.num());
        }
    return f;
}
inline std::vector<FxSpec> fxListFromJson (const Json* v, std::vector<std::string>& unsupported)
{
    std::vector<FxSpec> out;
    if (v != nullptr && v->isArr()) for (const auto& fv : v->a) out.push_back (fxFromJson (fv, unsupported));
    return out;
}


inline std::shared_ptr<const WtCfg> wtCfgFromJson (const Json& j)
{
    auto c = std::make_shared<WtCfg>();
    auto osc = [] (const Json* o, WtOsc& w)
    {
        if (o == nullptr || ! o->isObj()) return;
        w.on = (int) o->num ("on", 0); w.pos = o->num ("pos", 0); w.tr = o->num ("tr", 0); w.lvl = o->num ("lvl", 0.8); w.pan = o->num ("pan", 0); w.uni = (int) o->num ("uni", 1);
        w.det = o->num ("det", 0.25); w.bl = o->num ("bl", 0.75); w.wid = o->num ("wid", 0.7); w.ph = o->num ("ph", 0); w.rnd = o->num ("rnd", 1); w.wm = (int) o->num ("wm", 0); w.wa = o->num ("wa", 0);
    };
    osc (j.get ("a"), c->a); osc (j.get ("b"), c->b);
    if (const Json* s = j.get ("sub"); s != nullptr && s->isObj()) { c->subLvl = s->num ("lvl", 0); c->subSh = (int) s->num ("sh", 0); c->subOct = s->num ("oct", -1); }
    c->nz = j.num ("nz", 0);
    if (const Json* f = j.get ("f"); f != nullptr && f->isObj()) { c->fty = (int) f->num ("ty", 2); c->fcut = f->num ("cut", 1000); c->fres = f->num ("res", 0.12); c->fdrv = f->num ("drv", 0); c->fkt = f->num ("kt", 0); }
    auto rows = [] (const Json* a, int nr, int nc, double* out)
    {
        if (a == nullptr || ! a->isArr()) return;
        for (int r = 0; r < nr && r < (int) a->a.size(); ++r) if (a->a[(size_t) r].isArr()) for (int k = 0; k < nc && k < (int) a->a[(size_t) r].a.size(); ++k) out[r * nc + k] = a->a[(size_t) r].a[(size_t) k].num();
    };
    rows (j.get ("e"), 3, 5, &c->e[0][0]); rows (j.get ("l"), 3, 4, &c->l[0][0]);
    if (const Json* m = j.get ("mod"); m != nullptr && m->isArr())
        for (int i = 0; i < 8 && i < (int) m->a.size(); ++i) if (m->a[(size_t) i].isArr() && m->a[(size_t) i].a.size() >= 3) { c->ms[i] = (int) m->a[(size_t) i].a[0].num(); c->md[i] = std::max (0, std::min (19, (int) m->a[(size_t) i].a[1].num())); c->ma[i] = m->a[(size_t) i].a[2].num(); }
    if (const Json* fa = j.get ("fx"); fa != nullptr && fa->isArr())
        for (int i = 0; i < 8 && i < (int) fa->a.size(); ++i)
        {
            const Json& o = fa->a[(size_t) i]; if (! o.isObj()) continue;
            const Json* tj = o.get ("ty"); const int ty = tj != nullptr && tj->isStr() ? wfxTypeByName (tj->s) : 0; if (ty == 0) continue;
            WfxSlot& sl = c->fx[i]; sl.init (ty); sl.on = o.boolean ("on", true);
            if (const Json* po = o.get ("p"); po != nullptr && po->isObj())
            {
                const WfxDef& df = wfxDef (ty);
                for (int k = 0; k < df.n; ++k)
                    if (const Json* v = po->get (df.keys[k]))
                    {
                        if (v->isStr()) { const int oi = wfxOptByName (ty, k, v->s); if (oi >= 0) sl.p[k] = oi; else sl.p[k] = v->num (df.def[k]); }
                        else sl.p[k] = v->num (df.def[k]);
                    }
            }
            if (const Json* m = o.get ("m"); m != nullptr && m->isObj())
            {
                sl.d = std::max (0, (int) m->num ("d", 0)); sl.sh = std::max (0, std::min (3, (int) m->num ("sh", 0))); sl.rate = m->num ("rate", 1); sl.sync = m->boolean ("sync", false) ? 1 : 0;
                sl.div = std::max (0, std::min (7, (int) m->num ("div", 4))); sl.a = m->num ("a", 0.5);
            }
            else sl.d = 0;
        }
    c->bpm = j.num ("bpm", 120); c->vox = (int) j.num ("vox", 8); c->fix = (int) j.num ("fix", 0); c->root = j.num ("root", 48); c->gain = j.num ("gain", 1.9); c->gl = j.num ("gl", 0); c->acc = j.num ("acc", 0);
    return c;
}

// automation lanes: {"k":"vol"|"pan"|"fx","fx":<insert index>,"p":"<parameter>","step":0|1,"pts":[[beat,value],...]}; a stepped parameter sends option names as strings
inline std::vector<AutoLane> lanesFromJson (const Json* v, const std::vector<FxSpec>& fx)
{
    std::vector<AutoLane> out;
    if (v == nullptr || ! v->isArr()) return out;
    for (const auto& lj : v->a)
    {
        AutoLane L; const std::string k = lj.str ("k"); L.step = lj.boolean ("step", false);
        if (k == "vol") L.kind = 0; else if (k == "pan") L.kind = 1;
        else if (k == "fx")
        {
            L.kind = 2; L.fx = (int) lj.num ("fx", -1); if (L.fx < 0 || L.fx >= (int) fx.size()) continue;
            const auto& d = fxDefs (fx[(size_t) L.fx].type); const std::string name = lj.str ("p"); int idx = -1;
            for (size_t i = 0; i < d.size(); ++i) if (name == d[i].k) idx = (int) i;
            if (idx < 0 || idx >= 40) continue;
            L.param = idx;
        }
        else continue;
        const Json* pa = lj.get ("pts"); if (pa == nullptr || ! pa->isArr()) continue;
        for (const auto& pt : pa->a)
        {
            if (! pt.isArr() || pt.a.size() < 2) continue;
            float val = (float) pt.a[1].num();
            if (L.kind == 2 && pt.a[1].isStr()) { FxSpec tmp; tmp.init (fx[(size_t) L.fx].type); if (! tmp.setStr (lj.str ("p"), pt.a[1].s)) continue; val = tmp.v[(size_t) L.param]; }
            L.pts.push_back ({ pt.a[0].num(), val });
        }
        std::stable_sort (L.pts.begin(), L.pts.end(), [] (const auto& x, const auto& y) { return x.first < y.first; });
        if (! L.pts.empty()) out.push_back (std::move (L));
    }
    return out;
}
inline Project projectFromJson (const Json& v, std::vector<std::string>& unsupported)
{
    Project p;
    p.bpm = v.num ("bpm", 140.0);
    p.master = (float) v.num ("master", 1.0);
    p.pdc = v.num ("pdc", 0.0);
    if (const Json* lo = v.get ("loop"); lo != nullptr && lo->isObj()) { p.loop = lo->boolean ("on", false); p.loopStart = lo->num ("start", 0.0); p.loopEnd = lo->num ("end", 16.0); }
    if (const Json* arr = v.get ("tracks"); arr != nullptr && arr->isArr())
        for (const auto& tv : arr->a)
        {
            Track t;
            t.id = (int) tv.num ("id", 0); t.name = tv.str ("name");
            t.gain = (float) tv.num ("gain", 1.0); t.pan = (float) tv.num ("pan", 0.0);
            t.mute = tv.boolean ("mute", false); t.solo = tv.boolean ("solo", false);
            if (const Json* so = tv.get ("synth"); so != nullptr && so->isObj())
                for (const auto& kv : so->o) setSynthParam (t.synth, kv.first, (float) kv.second.num());
            if (const Json* clips = tv.get ("clips"); clips != nullptr && clips->isArr())
                for (const auto& cv : clips->a)
                {
                    Clip c; c.start = cv.num ("start", 0.0); c.len = cv.num ("len", 4.0);
                    if (const Json* notes = cv.get ("notes"); notes != nullptr && notes->isArr())
                        for (const auto& nv : notes->a)
                            if (nv.isArr() && nv.a.size() >= 3)
                                c.notes.push_back ({ nv.a[1].num(), nv.a[2].num(), (int) nv.a[0].num(), nv.a.size() > 3 ? (float) nv.a[3].num() : 0.8f });
                    t.clips.push_back (std::move (c));
                }
            if (const Json* io = tv.get ("inst"); io != nullptr && io->isObj())
            {
                t.inst.init (instTypeFromName (io->str ("type")));
                if (const Json* po = io->get ("p"); po != nullptr && po->isObj())
                    for (const auto& kv : po->o)
                    {
                        if (kv.first == "cfg") { if (kv.second.isObj()) t.inst.wt = wtCfgFromJson (kv.second); continue; }
                        if (kv.second.isStr()) t.inst.setStr (kv.first, kv.second.s);
                        else if (kv.second.isBool() || kv.second.isNum()) t.inst.setNum (kv.first, kv.second.num());
                    }
            }
            t.fx = fxListFromJson (tv.get ("fx"), unsupported);
            t.lanes = lanesFromJson (tv.get ("auto"), t.fx);
            if (const Json* so = tv.get ("sends"); so != nullptr && so->isObj())
                for (const auto& kv : so->o) t.sends.push_back ({ std::atoi (kv.first.c_str()), (float) kv.second.num() });
            p.tracks.push_back (std::move (t));
        }
    if (const Json* arr = v.get ("buses"); arr != nullptr && arr->isArr())
        for (const auto& bv : arr->a)
        {
            Bus b; b.id = (int) bv.num ("id", 0); b.name = bv.str ("name");
            b.gain = (float) bv.num ("gain", 1.0); b.pan = (float) bv.num ("pan", 0.0); b.mute = bv.boolean ("mute", false);
            b.fx = fxListFromJson (bv.get ("fx"), unsupported);
            b.lanes = lanesFromJson (bv.get ("auto"), b.fx);
            p.buses.push_back (std::move (b));
        }
    p.masterFx = fxListFromJson (v.get ("masterFx"), unsupported);
    p.masterLanes = lanesFromJson (v.get ("masterAuto"), p.masterFx);
    return p;
}

inline std::string base64Encode (const unsigned char* d, size_t n)
{
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o; o.reserve ((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3)
    {
        const uint32_t v = ((uint32_t) d[i] << 16) | ((i + 1 < n ? (uint32_t) d[i + 1] : 0u) << 8) | (i + 2 < n ? (uint32_t) d[i + 2] : 0u);
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += i + 1 < n ? t[(v >> 6) & 63] : '='; o += i + 2 < n ? t[v & 63] : '=';
    }
    return o;
}

inline bool base64Decode (const std::string& in, std::vector<unsigned char>& out)
{
    static const auto val = [] (char c) -> int
    {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+' || c == '-') return 62;
        if (c == '/' || c == '_') return 63;
        return -1;
    };
    out.clear(); out.reserve (in.size() / 4 * 3);
    uint32_t acc = 0; int bits = 0;
    for (const char c : in)
    {
        if (c == '=' || c == '\n' || c == '\r' || c == ' ') continue;
        const int v = val (c); if (v < 0) return false;
        acc = (acc << 6) | (uint32_t) v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back ((unsigned char) ((acc >> bits) & 0xFF)); }
    }
    return true;
}

class Host
{
public:
    struct Device { std::string name = "Android audio"; double sampleRate = 48000; int buffer = 0; double latencyMs = 0; } dev;
    Renderer renderer;
    std::atomic<int> nTracks { 0 };
    std::string version = "0.2.0";

    static std::string instListJson() { std::string o = "["; for (size_t i = 0; i < instSupported().size(); ++i) o += (i ? "," : "") + jsonQuote (instSupported()[i]); return o + "]"; }
    static std::string fxListJson() { std::string o = "["; for (size_t i = 0; i < fxSupported().size(); ++i) o += (i ? "," : "") + jsonQuote (fxSupported()[i]); return o + "]"; }

    // called by the platform layer before the sound card starts; keeps the project the page sent
    void prepare (double sampleRate, int maxBlock)
    {
        renderer.prepare (sampleRate, maxBlock);
        std::lock_guard<std::mutex> lk (projMtx);
        if (haveProject) renderer.setProject (lastProject);
    }

    // One command line in, zero or more reply lines out (each ends with a newline).
    std::string handle (const std::string& line)
    {
        Json m;
        if (! JsonParser::parse (line, m) || ! m.isObj()) return {};
        const std::string cmd = m.str ("cmd");
        auto& r = renderer;
        if (cmd == "hello")
            return "{\"t\":\"hello\",\"engine\":\"LoopEngine\",\"version\":" + jsonQuote (version) + ",\"device\":" + jsonQuote (dev.name)
                 + ",\"threads\":" + std::to_string (r.threads()) + ",\"sampleRate\":" + jsonNum (dev.sampleRate) + ",\"buffer\":" + std::to_string (dev.buffer)
                 + ",\"latencyMs\":" + jsonNum (dev.latencyMs) + ",\"fx\":" + fxListJson() + ",\"inst\":" + instListJson() + ",\"sc\":true,\"wtfx\":true}\n";
        if (cmd == "project")
        {
            std::vector<std::string> un;
            if (const Json* pj = m.get ("project"); pj != nullptr && pj->isObj())
            {
                Project p = projectFromJson (*pj, un);
                nTracks.store ((int) p.tracks.size());
                { std::lock_guard<std::mutex> lk (projMtx); lastProject = p; haveProject = true; }
                r.setProject (std::move (p));
            }
            std::string names; std::vector<std::string> seen;
            for (const auto& u : un) { bool dup = false; for (const auto& x : seen) dup = dup || x == u; if (! dup) { seen.push_back (u); names += (names.empty() ? "" : ",") + jsonQuote (u); } }
            return names.empty() ? std::string() : "{\"t\":\"unsupported\",\"effects\":[" + names + "]}\n";
        }
        if (cmd == "play") { r.play ((int) std::llround (m.num ("delayMs", 0.0) * r.sampleRateNow() / 1000.0)); return {}; }
        if (cmd == "stop") { r.stop(); return {}; }
        if (cmd == "panic") { r.panic(); return {}; }
        if (cmd == "seek") { r.seekBeats (m.num ("beats", 0.0)); return {}; }
        if (cmd == "note") { r.liveNote ((int) m.num ("track", 0), (int) m.num ("pitch", 60), (float) m.num ("vel", 0.8), m.boolean ("on", true)); return {}; }
        if (cmd == "wavetable")
        {
            // user wavetable for slot 0-3: base64 of little-endian float32, frames of 2048 samples
            std::string err; const int slot = (int) m.num ("slot", 0);
            std::vector<unsigned char> raw;
            if (! base64Decode (m.str ("data"), raw)) err = "bad data";
            const size_t nFloat = raw.size() / sizeof (float), nf = nFloat / (size_t) ls::kTable;
            if (err.empty() && (nf < 1 || nf > (size_t) ls::kMaxFrames || slot < 0 || slot >= ls::kCustom)) err = "bad size or slot";
            if (err.empty())
            {
                std::vector<float> fr (nf * (size_t) ls::kTable); std::memcpy (fr.data(), raw.data(), fr.size() * sizeof (float));
                r.tableBank().setCustom (slot, ls::buildTableSet (fr.data(), (int) nf, m.str ("name", "User")));
            }
            return "{\"t\":\"wavetable\",\"slot\":" + std::to_string (slot) + ",\"error\":" + jsonQuote (err) + "}\n";
        }
        if (cmd == "sample")
        {
            // a decoded sample (the kick pack): base64 of little-endian float32 per channel ("l", and "r" when stereo), at "rate" Hz
            std::vector<unsigned char> a, b; std::string err; const int id = (int) m.num ("id", 0);
            auto s = std::make_shared<Sample>(); s->rate = m.num ("rate", 48000);
            if (! base64Decode (m.str ("l"), a) || a.size() < 8 * sizeof (float) || a.size() > 16u * 1024 * 1024) err = "bad data";
            if (err.empty() && ! m.str ("r").empty() && (! base64Decode (m.str ("r"), b) || b.size() != a.size())) err = "bad right channel";
            if (err.empty() && (s->rate < 8000 || s->rate > 384000)) err = "bad rate";
            if (err.empty())
            {
                s->l.resize (a.size() / sizeof (float)); std::memcpy (s->l.data(), a.data(), s->l.size() * sizeof (float));
                if (! b.empty()) { s->r.resize (s->l.size()); std::memcpy (s->r.data(), b.data(), s->r.size() * sizeof (float)); }
                r.setSample (id, s);
            }
            return "{\"t\":\"sample\",\"id\":" + std::to_string (id) + ",\"error\":" + jsonQuote (err) + "}\n";
        }
        if (cmd == "wttable")
        {
            // Wavetable synth table: base64 of little-endian float32, frames of 2048 samples, for slot 0 or 1 of a track
            std::vector<unsigned char> raw; std::string err; const int tid = (int) m.num ("track", 0), slot = (int) m.num ("slot", 0);
            if (! base64Decode (m.str ("data"), raw)) err = "bad data";
            const size_t nf = raw.size() / sizeof (float) / 2048;
            if (err.empty() && (nf < 1 || nf > 256 || slot < 0 || slot > 1)) err = "bad size or slot";
            if (err.empty())
            {
                std::vector<float> fr (nf * 2048); std::memcpy (fr.data(), raw.data(), fr.size() * sizeof (float));
                r.setWtTable (tid, slot, WtTable::build ((int) nf, fr.data()));
            }
            return "{\"t\":\"wttable\",\"track\":" + std::to_string (tid) + ",\"slot\":" + std::to_string (slot) + ",\"error\":" + jsonQuote (err) + "}\n";
        }
        if (cmd == "probe") { r.setProbe ((int) m.num ("kind", 0), (int) m.num ("id", 0), (int) m.num ("fx", 0)); return {}; }   // live view of one insert for the page (kind 0 = off)
        if (cmd == "devices") return "{\"t\":\"devices\",\"outputs\":[" + jsonQuote (dev.name) + "]}\n";
        if (cmd == "setDevice") return "{\"t\":\"setDevice\",\"error\":\"The phone chooses the output\"}\n";
        return {};
    }

    // the same state message the desktop engine sends about 30 times a second
    std::string stateLine()
    {
        float ml = 0, mr = 0; renderer.readMaster (ml, mr);
        std::string s = "{\"t\":\"state\",\"playing\":" + std::string (renderer.playing() ? "true" : "false") + ",\"pos\":" + jsonNum (renderer.positionBeats(), "%.5f")
                      + ",\"master\":[" + jsonNum (ml) + "," + jsonNum (mr) + "],\"tracks\":[";
        for (int i = 0, nt = nTracks.load(); i < nt; ++i) s += (i ? "," : "") + jsonNum (renderer.readTrackPeak (i));
        s += "],\"ks\":" + jsonNum ((float) renderer.readKms()) + ",\"buses\":[";
        for (int i = 0, nb = renderer.busCount(); i < nb; ++i) s += (i ? "," : "") + jsonNum (renderer.readBusPeak (i));
        s += "]";
        { float dsp = 0, cores[17] {}; const int nc = renderer.readLoad (dsp, cores, 17);
          s += ",\"cpu\":{\"dsp\":" + jsonNum (dsp) + ",\"cores\":["; for (int i = 0; i < nc; ++i) s += (i ? "," : "") + jsonNum (cores[i]); s += "]}"; }
        std::vector<float> pv; float ip = 0, op = 0;
        if (renderer.readProbe (pv, 1024, ip, op))   // the last 1024 samples of the watched insert: its output L and R (base64 float32), the peaks going in and coming out
        {
            const size_t n = 1024; const unsigned char* b = reinterpret_cast<const unsigned char*> (pv.data());
            s += ",\"probe\":{\"l\":\"" + base64Encode (b + 2 * n * sizeof (float), n * sizeof (float)) + "\",\"r\":\"" + base64Encode (b + 3 * n * sizeof (float), n * sizeof (float))
               + "\",\"ip\":" + jsonNum (ip) + ",\"op\":" + jsonNum (op) + "}";
        }
        return s + "}\n";
    }

private:
    std::mutex projMtx; Project lastProject; bool haveProject = false;
};
}
