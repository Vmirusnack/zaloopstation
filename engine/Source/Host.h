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
    if (const Json* po = fv.get ("p"); po != nullptr && po->isObj())
        for (const auto& kv : po->o)
        {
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

inline Project projectFromJson (const Json& v, std::vector<std::string>& unsupported)
{
    Project p;
    p.bpm = v.num ("bpm", 140.0);
    p.master = (float) v.num ("master", 1.0);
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
                        if (kv.second.isStr()) t.inst.setStr (kv.first, kv.second.s);
                        else if (kv.second.isBool() || kv.second.isNum()) t.inst.setNum (kv.first, kv.second.num());
                    }
            }
            t.fx = fxListFromJson (tv.get ("fx"), unsupported);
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
            p.buses.push_back (std::move (b));
        }
    p.masterFx = fxListFromJson (v.get ("masterFx"), unsupported);
    return p;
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
                 + ",\"latencyMs\":" + jsonNum (dev.latencyMs) + ",\"fx\":" + fxListJson() + ",\"inst\":" + instListJson() + ",\"sc\":true}\n";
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
        return s + "]}\n";
    }

private:
    std::mutex projMtx; Project lastProject; bool haveProject = false;
};
}
