// g++ -O2 -std=c++17 -pthread host_test.cpp -o host_test && ./host_test
#include "../Source/Host.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); ++fails; } else std::printf("ok:   %s\n", msg); } while (0)
static double rms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b && i < v.size(); ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) (b - a)); }

static std::string projectJson (int hardTracks)
{
    // the same shape the page sends (EB.build): hard synth tracks, a drum track, a Cosmix track, a send bus, master glue compressor
    std::string notes = "["; for (int i = 0; i < 16; ++i) notes += std::string (i ? "," : "") + "[" + std::to_string (36 + (i % 5) * 3) + "," + std::to_string (i * 0.5) + ",0.4,0.9]"; notes += "]";
    std::string t;
    for (int i = 0; i < hardTracks; ++i)
        t += std::string (i ? "," : "") + "{\"id\":" + std::to_string (10 + i) + ",\"name\":\"Hard \\u00e9 " + std::to_string (i) + "\",\"gain\":0.4,\"pan\":" + std::to_string ((i % 3 - 1) * 0.4)
           + ",\"mute\":false,\"solo\":false,\"inst\":{\"type\":\"hard\",\"p\":{\"uni\":5,\"det\":18,\"wave\":\"saw\"}},\"clips\":[{\"start\":0,\"len\":32,\"notes\":" + notes + "}],\"fx\":[],\"sends\":{\"1\":0.3}}";
    t += ",{\"id\":2,\"name\":\"Drums\",\"gain\":0.9,\"pan\":0,\"inst\":{\"type\":\"drums\",\"p\":{\"kit\":\"hard\"}},\"clips\":[{\"start\":0,\"len\":32,\"notes\":[[36,0,0.25,1],[42,0.5,0.1,0.8],[38,1,0.2,1]]}],\"fx\":[{\"type\":\"nothere\",\"on\":true,\"p\":{}}],\"sends\":{}}";
    return "{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"master\":0.9,\"loop\":{\"on\":true,\"start\":0,\"end\":8},\"tracks\":[" + t
         + "],\"buses\":[{\"id\":1,\"name\":\"send\",\"gain\":0.8,\"pan\":0,\"mute\":false,\"fx\":[]}],\"masterFx\":[{\"type\":\"comp\",\"on\":true,\"p\":{\"thr\":-10,\"knee\":14,\"ratio\":3,\"att\":3,\"rel\":250}}]}}";
}
static void render (le::Host& h, int blocks, int n, std::vector<float>& L, std::vector<float>& R)
{
    L.assign ((size_t) blocks * n, 0.f); R = L;
    for (int b = 0; b < blocks; ++b) h.renderer.process (L.data() + (size_t) b * n, R.data() + (size_t) b * n, n);
}

int main()
{
    // 1. JSON reader
    {
        le::Json j; const bool ok = le::JsonParser::parse (R"({"a":[1,-2.5e1,true,null,"x\né😀"],"b":{"c":false},"d":"3.5"})", j);
        CHECK (ok && j.isObj() && j.get ("a")->a.size() == 5, "json: nested object and array parse");
        CHECK (ok && j.get ("a")->a[1].num() == -25.0 && j.get ("a")->a[2].b, "json: numbers and booleans");
        CHECK (ok && j.get ("a")->a[4].s == std::string ("x\n\xC3\xA9\xF0\x9F\x98\x80"), "json: escapes, \\u and surrogate pairs become UTF-8");
        CHECK (ok && j.num ("d", 0) == 3.5 && ! j.get ("b")->boolean ("c", true) && j.num ("missing", 7) == 7, "json: defaults and numeric strings");
        le::Json bad; CHECK (! le::JsonParser::parse ("{\"a\":", bad) && ! le::JsonParser::parse ("[1,2", bad) && ! le::JsonParser::parse ("{} x", bad), "json: broken input is rejected");
        std::string deep (200, '['); CHECK (! le::JsonParser::parse (deep, bad), "json: absurd nesting is rejected");
    }
    // 2. base64
    {
        std::vector<unsigned char> o; const bool ok = le::base64Decode ("AAECAwQF", o);
        CHECK (ok && o.size() == 6 && o[0] == 0 && o[5] == 5, "base64 decodes");
        CHECK (! le::base64Decode ("AA$A", o), "base64 rejects bad characters");
    }
    // 3. the page's project plays, with the same behaviour as the desktop engine
    {
        le::Host h; h.renderer.prepare (48000, 512);
        const std::string reply = h.handle (projectJson (2));
        CHECK (reply.find ("\"unsupported\"") != std::string::npos && reply.find ("nothere") != std::string::npos, "unknown effect is reported as unsupported");
        CHECK (h.handle ("{\"cmd\":\"hello\"}").find ("\"t\":\"hello\"") != std::string::npos, "hello answers");
        { const auto hi = h.handle ("{\"cmd\":\"hello\"}"); CHECK (hi.find ("\"fx\":[") != std::string::npos && hi.find ("\"ott\"") != std::string::npos && hi.find ("\"ladder\"") != std::string::npos, "hello lists the effects the engine can run"); }
        h.handle ("{\"cmd\":\"play\",\"delayMs\":0}");
        std::vector<float> L, R; render (h, 300, 256, L, R);
        CHECK (rms (L, 1000, 20000) > 0.01, "project from JSON is audible");
        CHECK (h.stateLine().find ("\"playing\":true") != std::string::npos, "state line says playing");
        h.handle ("{\"cmd\":\"stop\"}"); render (h, 4, 256, L, R);
        CHECK (h.stateLine().find ("\"playing\":false") != std::string::npos, "state line says stopped after stop");
        CHECK (h.stateLine().find ("\"probe\"") == std::string::npos, "state line has no probe data while nothing is watched");
    }
    // 3b. the probe command: the page watches an insert and the state line carries its samples
    {
        le::Host h; h.renderer.prepare (48000, 512);
        std::string pj = projectJson (2);
        const std::string at = "\"fx\":[],\"sends\":{\"1\":0.3}}"; const size_t k = pj.find (at); CHECK (k != std::string::npos, "probe test project found");
        pj.replace (k, at.size(), "\"fx\":[{\"type\":\"imager\",\"on\":true,\"p\":{\"w1\":0.5}}],\"sends\":{\"1\":0.3}}");
        h.handle (pj);
        h.handle ("{\"cmd\":\"play\",\"delayMs\":0}");
        std::vector<float> L, R; render (h, 50, 256, L, R);
        CHECK (h.stateLine().find ("\"probe\"") == std::string::npos, "state line has no probe data while nothing is watched");
        h.handle ("{\"cmd\":\"probe\",\"kind\":1,\"id\":10,\"fx\":0}");
        render (h, 50, 256, L, R);
        const std::string st = h.stateLine();
        const size_t pp = st.find ("\"probe\":{\"l\":\"");
        CHECK (pp != std::string::npos && st.find ("\"r\":\"", pp) != std::string::npos && st.find ("\"ip\":", pp) != std::string::npos, "watching an insert puts its samples in the state line");
        if (pp != std::string::npos)
        {
            const size_t a = pp + 14, b = st.find ('"', a); std::vector<unsigned char> raw; CHECK (le::base64Decode (st.substr (a, b - a), raw) && raw.size() == 1024 * sizeof (float), "the probe samples decode to 1024 floats");
            const size_t ip = st.find ("\"ip\":", pp); CHECK (std::atof (st.c_str() + ip + 5) > 0.0, "the probe reports a level going in");
        }
        h.handle ("{\"cmd\":\"probe\",\"kind\":0}");
        CHECK (h.stateLine().find ("\"probe\"") == std::string::npos, "probe off removes it from the state line");
        h.handle ("{\"cmd\":\"probe\",\"kind\":1,\"id\":10,\"fx\":7}");
        CHECK (h.stateLine().find ("\"probe\"") == std::string::npos, "watching an insert that is not there is harmless");
    }
    // 3c. Key Harmonizer "Follow track": the notes another track plays pick the notes the sound is moved onto
    {
        auto run = [&] (const std::string& khp, const std::string& srcNotes = "[[55,0,8,0.9]]")
        {
            std::string pj = "{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"master\":0.9,\"loop\":{\"on\":true,\"start\":0,\"end\":8},\"tracks\":["
                "{\"id\":5,\"name\":\"src\",\"gain\":1,\"pan\":0,\"mute\":true,\"solo\":false,\"inst\":{\"type\":\"hard\",\"p\":{}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":" + srcNotes + "}],\"fx\":[],\"sends\":{}},"
                "{\"id\":6,\"name\":\"fol\",\"gain\":0.5,\"pan\":0,\"mute\":false,\"solo\":false,\"inst\":{\"type\":\"hard\",\"p\":{\"uni\":3,\"det\":10,\"wave\":\"saw\"}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[41,0,8,0.9],[48,0,8,0.9]]}],"
                "\"fx\":[{\"type\":\"keyharm\",\"on\":true,\"p\":{" + khp + "}}],\"sends\":{}}],\"buses\":[],\"masterFx\":[]}}";
            le::Host h; h.renderer.prepare (48000, 512); h.handle (pj); h.handle ("{\"cmd\":\"play\",\"delayMs\":0}");
            std::vector<float> L, R; render (h, 200, 256, L, R); return L;
        };
        const auto follow = run ("\"mode\":\"Follow track\",\"src\":5,\"key\":\"C\",\"scale\":\"Major\"");
        const auto fixedG = run ("\"key\":\"G\",\"scale\":\"Custom\",\"custom\":[0]");
        const auto keyed = run ("\"key\":\"C\",\"scale\":\"Major\"");
        double dFix = 0, dKey = 0; for (size_t i = 20000; i < follow.size(); ++i) { dFix = std::max (dFix, (double) std::fabs (follow[i] - fixedG[i])); dKey = std::max (dKey, (double) std::fabs (follow[i] - keyed[i])); }
        { const auto brief = run ("\"mode\":\"Follow track\",\"src\":5,\"key\":\"C\",\"scale\":\"Major\"", "[[55,0,0.5,0.9]]"); double d = 0; for (size_t i = 20000; i < brief.size(); ++i) d = std::max (d, (double) std::fabs (brief[i] - fixedG[i])); CHECK (d < 1e-6, "key harmonizer follow: when the source falls silent the last notes stay"); }
        CHECK (rms (follow, 20000, 40000) > 0.005, "key harmonizer follow: audible");
         CHECK (dFix < 1e-6, "key harmonizer follow: the notes of the source track (G) give the same sound as a scale of just G");
        CHECK (dKey > 1e-3, "key harmonizer follow: it is not the same as the key and scale it would use without it");
    }
    // 3d. plug-ins from other makers: the renderer asks the platform's PluginHost for the slot's effect or instrument
    {
        struct HalfFx : le::Fx { void process (float* L, float* R, int n, const le::FxSpec&) override { for (int i = 0; i < n; ++i) { L[i] *= 0.5f; R[i] *= 0.5f; } } };
        struct ToneInst : le::Inst
        {
            bool on = false; double ph = 0, hz = 220;
            void noteOn (int pitch, float, const le::InstSpec&) override { on = true; hz = 440.0 * std::pow (2.0, (pitch - 69) / 12.0); }
            void noteOff (int) override { on = false; }
            void allOff() override { on = false; }
            void render (float* L, float* R, int n, const le::InstSpec&) override { for (int i = 0; i < n; ++i) { const float v = on ? (float) (0.3 * std::sin (ph)) : 0.0f; ph += 2 * 3.14159265358979 * hz / sr; L[i] = R[i] = v; } }
        };
        struct Fake : le::PluginHost
        {
            std::vector<std::string> keys, ids, states;
            std::shared_ptr<le::Fx> effect (const std::string& id, const std::string& key, const std::string& st, double, int) override { keys.push_back (key); ids.push_back (id); states.push_back (st); return std::make_shared<HalfFx>(); }
            std::shared_ptr<le::Inst> instrument (const std::string& id, const std::string& key, const std::string& st, double sr, int) override { keys.push_back (key); ids.push_back (id); states.push_back (st); auto t = std::make_shared<ToneInst>(); t->prepare (sr); return t; }
        } fake;
        auto proj = [] (const std::string& inst, const std::string& fx)
        {
            return "{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"master\":1,\"loop\":{\"on\":true,\"start\":0,\"end\":8},\"tracks\":[{\"id\":7,\"name\":\"p\",\"gain\":1,\"pan\":0,\"mute\":false,\"solo\":false,"
                   "\"inst\":" + inst + ",\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[69,0,8,1]]}],\"fx\":[" + fx + "],\"sends\":{}}],\"buses\":[],\"masterFx\":[]}}";
        };
        auto level = [&] (const std::string& pj)
        {
            le::Host h; h.renderer.prepare (48000, 512); h.handle (pj); h.handle ("{\"cmd\":\"play\",\"delayMs\":0}");
            std::vector<float> L, R; render (h, 120, 256, L, R); return rms (L, 4000, 20000);
        };
        const std::string vsti = "{\"type\":\"vsti\",\"p\":{\"plug\":\"fake.tone\",\"state\":\"S1\"}}";
        const double none = level (proj (vsti, ""));
        le::pluginHost() = &fake;
        const double inst = level (proj (vsti, ""));
        const double half = level (proj (vsti, "{\"type\":\"vst\",\"on\":true,\"p\":{\"plug\":\"fake.half\",\"state\":\"S2\"}}"));
        const double missing = level (proj ("{\"type\":\"vsti\",\"p\":{}}", ""));
        le::pluginHost() = nullptr;
        CHECK (none < 1e-9, "plug-in instrument without a host is silent (and is not replaced by Cosmix)");
        CHECK (inst > 0.05, "plug-in instrument plays through the host");
        CHECK (std::fabs (half / inst - 0.5) < 0.02, "plug-in effect runs in the track's insert chain");
        CHECK (missing < 1e-9, "plug-in instrument without an identifier is silent");
        bool k1 = false, k2 = false, s1 = false, s2 = false, i1 = false, i2 = false;
        for (size_t i = 0; i < fake.keys.size(); ++i) { k1 = k1 || fake.keys[i] == "i7"; k2 = k2 || fake.keys[i] == "f1_7_0"; s1 = s1 || fake.states[i] == "S1"; s2 = s2 || fake.states[i] == "S2"; i1 = i1 || fake.ids[i] == "fake.tone"; i2 = i2 || fake.ids[i] == "fake.half"; }
        CHECK (k1 && k2, "plug-in slots are named i<track> and f<kind>_<id>_<index>");
        CHECK (s1 && s2 && i1 && i2, "plug-in identifier and saved state reach the host");
    }
    // 4. several worker threads give exactly the same samples
    {
        std::vector<float> A, Ar, B, Br;
        { le::Host h; h.renderer.setThreads (0); h.renderer.prepare (48000, 512); h.handle (projectJson (8)); h.handle ("{\"cmd\":\"play\"}"); render (h, 400, 256, A, Ar); }
        { le::Host h; h.renderer.setThreads (3); h.renderer.prepare (48000, 512); h.handle (projectJson (8)); h.handle ("{\"cmd\":\"play\"}"); render (h, 400, 256, B, Br); }
        CHECK (A == B && Ar == Br && rms (A, 5000, 30000) > 0.01, "host project: 3 workers = 1 thread, sample for sample");
    }
    // 5. live notes and bad commands do not crash
    {
        le::Host h; h.renderer.prepare (48000, 512); h.handle (projectJson (1));
        h.handle ("{\"cmd\":\"note\",\"track\":10,\"pitch\":48,\"vel\":1,\"on\":true}");
        std::vector<float> L, R; render (h, 40, 256, L, R);
        CHECK (rms (L, 2000, 9000) > 0.005, "live note sounds");
        h.handle ("garbage"); h.handle ("{\"cmd\":\"nope\"}"); h.handle ("{\"cmd\":\"project\",\"project\":5}"); h.handle ("{\"cmd\":\"wavetable\",\"slot\":9,\"data\":\"AAAA\"}");
        CHECK (true, "garbage commands are ignored");
    }
    // 6. the page's basic instruments (synth, bass, pad, keys) are announced and play from the page's JSON, with the page's parameter names
    {
        le::Host h; h.renderer.prepare (48000, 512);
        const auto hi = h.handle ("{\"cmd\":\"hello\"}");
        CHECK (hi.find ("\"inst\":[") != std::string::npos && hi.find ("\"keys\"") != std::string::npos && hi.find ("\"synth\"") != std::string::npos, "hello lists the instrument types the engine can play");
        const char* ty[] = { "synth", "bass", "pad", "keys" };
        for (int k = 0; k < 4; ++k)
        {
            std::string j = "{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"tracks\":[{\"id\":1,\"name\":\"t\",\"gain\":1,\"pan\":0,\"inst\":{\"type\":\"" + std::string (ty[k]) + "\",\"p\":{\"wave\":\"sawtooth\",\"cutoff\":0.6,\"rel\":0.3}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[57,0,1,0.9],[64,1,1,0.9]]}],\"fx\":[]}],\"buses\":[],\"masterFx\":[]}}";
            h.handle (j); h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}");
            std::vector<float> L, R; render (h, 120, 256, L, R);
            CHECK (rms (L, 1000, 20000) > 0.01, (std::string (ty[k]) + " track from JSON is audible").c_str());
            h.handle ("{\"cmd\":\"stop\"}");
        }
    }
    // 7. Wavetable synth track from JSON, with its table sent as a wttable command
    {
        auto b64 = [] (const unsigned char* d, size_t n)
        {
            static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string o;
            for (size_t i = 0; i < n; i += 3) { unsigned v = (unsigned) d[i] << 16 | (i + 1 < n ? (unsigned) d[i + 1] << 8 : 0u) | (i + 2 < n ? d[i + 2] : 0u); o += A[v >> 18 & 63]; o += A[v >> 12 & 63]; o += i + 1 < n ? A[v >> 6 & 63] : '='; o += i + 2 < n ? A[v & 63] : '='; }
            return o;
        };
        std::vector<float> fr (2048); for (int i = 0; i < 2048; ++i) fr[(size_t) i] = (float) (2.0 * i / 2048.0 - 1.0) * 0.8f;
        const std::string data = b64 ((const unsigned char*) fr.data(), fr.size() * sizeof (float));
        const std::string proj = "{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"tracks\":[{\"id\":7,\"name\":\"wt\",\"gain\":1,\"pan\":0,\"inst\":{\"type\":\"wt\",\"p\":{\"drive\":0,\"clip\":0,\"mode\":\"tanh\",\"cfg\":{\"a\":{\"on\":1,\"pos\":0,\"lvl\":0.8},\"f\":{\"ty\":0,\"cut\":16000},\"vox\":4}}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[57,0,2,0.9]]}],\"fx\":[]}],\"buses\":[],\"masterFx\":[]}}";
        auto run = [&] (bool table, bool tableFirst)
        {
            le::Host h; h.renderer.prepare (48000, 512);
            std::string rep;
            if (tableFirst && table) rep = h.handle ("{\"cmd\":\"wttable\",\"track\":7,\"slot\":0,\"data\":\"" + data + "\"}");
            h.handle (proj);
            if (! tableFirst && table) rep = h.handle ("{\"cmd\":\"wttable\",\"track\":7,\"slot\":0,\"data\":\"" + data + "\"}");
            if (table) CHECK (rep.find ("\"error\":\"\"") != std::string::npos, "wttable is accepted");
            h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}");
            std::vector<float> L, R; render (h, 100, 256, L, R); return rms (L, 3000, 20000);
        };
        const double withTab = run (true, false), tabFirst = run (true, true), without = run (false, false);
        CHECK (withTab > 0.02, "wt track plays once its table has arrived");
        CHECK (tabFirst > 0.02, "wt track plays when the table came before the project");
        CHECK (without < 1e-6, "wt track without a table is silent");
        { le::Host h; h.renderer.prepare (48000, 512); h.handle (proj);
          const auto e1 = h.handle ("{\"cmd\":\"wttable\",\"track\":7,\"slot\":5,\"data\":\"" + data + "\"}"), e2 = h.handle ("{\"cmd\":\"wttable\",\"track\":7,\"slot\":0,\"data\":\"!!!\"}");
          CHECK (e1.find ("\"error\":\"bad") != std::string::npos && e2.find ("\"error\":\"bad") != std::string::npos, "wttable rejects a bad slot and bad data"); }
        // the rack from the page's JSON: announced in hello, a 120 Hz low-pass slot darkens the saw, an empty rack changes nothing
        {
            auto withFx = [&] (const std::string& slots)
            {
                std::string pr = proj; const std::string key = "\"vox\":4}"; const size_t at = pr.find (key); CHECK (at != std::string::npos, "wt project text found");
                pr.replace (at, key.size(), "\"vox\":4,\"fx\":[" + slots + "]}");
                le::Host h; h.renderer.prepare (48000, 512); h.handle (pr); h.handle ("{\"cmd\":\"wttable\",\"track\":7,\"slot\":0,\"data\":\"" + data + "\"}");
                h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}");
                std::vector<float> L, R; render (h, 100, 256, L, R); return rms (L, 3000, 20000);
            };
            const double plain = withFx (""), dark = withFx ("{\"ty\":\"filter\",\"on\":true,\"p\":{\"ty\":\"lowpass\",\"sl\":24,\"cut\":120,\"q\":1,\"mix\":1},\"m\":{\"d\":0,\"sh\":0,\"rate\":1,\"sync\":false,\"div\":4,\"a\":0.5}}");
            CHECK (plain > 0.02 && dark < plain * 0.7 && dark > 0.0, "wt track: a filter slot in the rack changes the sound");
            CHECK (std::fabs (withFx ("{\"ty\":\"comp\",\"on\":true,\"p\":{}},{\"ty\":\"nonsense\",\"on\":true}") - plain) < 1e-9, "wt track: a compressor slot and an unknown one are passed over");
            le::Host h; CHECK (h.handle ("{\"cmd\":\"hello\"}").find ("\"wtfx\":true") != std::string::npos, "hello announces the wavetable effect rack");
        }
    }
    // 8. Rumble insert from the page's JSON: announced in hello, builds its reverb ahead and sounds on a kick
    {
        le::Host h; h.renderer.prepare (48000, 512);
        CHECK (h.handle ("{\"cmd\":\"hello\"}").find ("\"rumble\"") != std::string::npos, "hello lists the Rumble effect");
        const std::string j = "{\"cmd\":\"project\",\"project\":{\"bpm\":145,\"tracks\":[{\"id\":1,\"name\":\"k\",\"gain\":1,\"pan\":0,\"inst\":{\"type\":\"kick\",\"p\":{}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[36,0,0.5,1],[36,1,0.5,1]]}],\"fx\":[{\"type\":\"rumble\",\"on\":true,\"p\":{\"amount\":1,\"decay\":1.2,\"thr\":-30}}]}],\"buses\":[],\"masterFx\":[]}}";
        h.handle (j); h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}");
        std::vector<float> L, R; render (h, 400, 256, L, R);
        CHECK (rms (L, 20000, 90000) > 0.02, "kick with a Rumble insert plays");
    }
    // 9. Pro EQ bands from the page's JSON
    {
        le::Host h; h.renderer.prepare (48000, 512);
        CHECK (h.handle ("{\"cmd\":\"hello\"}").find ("\"proq\"") != std::string::npos, "hello lists the Pro EQ");
        auto level = [&] (const char* bands) {
            const std::string j = std::string ("{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"tracks\":[{\"id\":1,\"name\":\"s\",\"gain\":1,\"pan\":0,\"inst\":{\"type\":\"synth\",\"p\":{\"wave\":\"sawtooth\",\"cutoff\":0.7,\"rel\":0.3}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[57,0,4,0.9]]}],\"fx\":[{\"type\":\"proq\",\"on\":true,\"p\":{\"out\":0,\"range\":12,\"an\":\"post\",\"bands\":") + bands + "}}]}],\"buses\":[],\"masterFx\":[]}}";
            h.handle (j); h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}"); std::vector<float> L, R; render (h, 150, 256, L, R); h.handle ("{\"cmd\":\"stop\"}"); return rms (L, 8000, 36000); };
        const double flat = level ("[]"), cut = level ("[{\"on\":true,\"type\":\"highcut\",\"f\":200,\"g\":0,\"q\":1,\"slope\":48}]");
        CHECK (flat > 0.01 && cut < flat * 0.5, "a Pro EQ high cut from the page's JSON darkens the track");
    }
    // 10. Key Harmonizer from the page's JSON (names for key, scale, quality and a custom scale)
    {
        le::Host h; h.renderer.prepare (48000, 512);
        CHECK (h.handle ("{\"cmd\":\"hello\"}").find ("\"keyharm\"") != std::string::npos, "hello lists the Key Harmonizer");
        const std::string j = "{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"tracks\":[{\"id\":1,\"name\":\"s\",\"gain\":1,\"pan\":0,\"inst\":{\"type\":\"synth\",\"p\":{\"wave\":\"sawtooth\",\"cutoff\":0.7,\"rel\":0.3}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[57,0,4,0.9]]}],\"fx\":[{\"type\":\"keyharm\",\"on\":true,\"p\":{\"key\":\"E\",\"scale\":\"Custom\",\"custom\":[0,4,7],\"snap\":1,\"cut\":150,\"mix\":1,\"out\":0,\"q\":\"Fast (\\u224821 ms)\"}}]}],\"buses\":[],\"masterFx\":[]}}";
        h.handle (j); h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}"); std::vector<float> L, R; render (h, 300, 256, L, R);
        CHECK (rms (L, 20000, 60000) > 0.005, "a track with a Key Harmonizer insert plays");
    }
    // 11. 808 Bass / Kick from the page's JSON (strings for the mode and the overload curve)
    {
        le::Host h; h.renderer.prepare (48000, 512);
        CHECK (h.handle ("{\"cmd\":\"hello\"}").find ("\"e808\"") != std::string::npos, "hello lists the 808 instrument");
        auto level = [&] (const char* mode, const char* dm, int note, size_t a, size_t b) {
            const std::string j = std::string ("{\"cmd\":\"project\",\"project\":{\"bpm\":120,\"tracks\":[{\"id\":1,\"name\":\"e\",\"gain\":1,\"pan\":0,\"inst\":{\"type\":\"e808\",\"p\":{\"mode\":\"") + mode + "\",\"dm\":\"" + dm + "\",\"drive\":0.5,\"dec\":600}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[" + std::to_string (note) + ",0,0.25,1]]}],\"fx\":[],\"sends\":{}}]}}";
            h.handle (j); h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}"); std::vector<float> L, R; render (h, 150, 256, L, R); h.handle ("{\"cmd\":\"stop\"}"); return rms (L, a, b); };
        CHECK (level ("kick", "fold", 36, 9000, 20000) > 0.02, "an 808 kick (fold) from the page's JSON plays past the note end");
        CHECK (level ("bass", "hard", 33, 1500, 5500) > 0.02 && level ("bass", "hard", 33, 14000, 24000) < 0.002, "an 808 bass (hard clip) from the page's JSON plays and stops with the note");
    }
    // 8. sample-pack kick track from JSON; the sample arrives with the "sample" command (before or after the project)
    {
        auto b64 = [] (const unsigned char* d, size_t n)
        {
            static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string o;
            for (size_t i = 0; i < n; i += 3) { unsigned v = (unsigned) d[i] << 16 | (i + 1 < n ? (unsigned) d[i + 1] << 8 : 0u) | (i + 2 < n ? d[i + 2] : 0u); o += A[v >> 18 & 63]; o += A[v >> 12 & 63]; o += i + 1 < n ? A[v >> 6 & 63] : '='; o += i + 2 < n ? A[v & 63] : '='; }
            return o;
        };
        std::vector<float> sm (24000); for (size_t i = 0; i < sm.size(); ++i) sm[i] = (float) (0.8 * std::sin (6.2831853 * 100.0 * (double) i / 48000.0) * std::exp (-(double) i / 48000.0 / 0.3));
        const std::string cmd = "{\"cmd\":\"sample\",\"id\":3,\"rate\":48000,\"l\":\"" + b64 ((const unsigned char*) sm.data(), sm.size() * sizeof (float)) + "\"}";
        const std::string proj = "{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"tracks\":[{\"id\":9,\"name\":\"k\",\"gain\":1,\"pan\":0,\"inst\":{\"type\":\"kickpk\",\"p\":{\"pk\":3,\"key\":5,\"tune\":0,\"plen\":400,\"drive\":0,\"clip\":0,\"mode\":\"tanh\"}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[53,0,1,1.0]]}],\"fx\":[]}],\"buses\":[],\"masterFx\":[]}}";
        auto run = [&] (int order)
        {
            le::Host h; h.renderer.prepare (48000, 512); std::string rep;
            if (order == 1) rep = h.handle (cmd);
            h.handle (proj);
            if (order == 2) rep = h.handle (cmd);
            h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}");
            std::vector<float> L, R; render (h, 60, 256, L, R); return rms (L, 200, 8000);
        };
        CHECK (run (1) > 0.05 && run (2) > 0.05, "kickpk plays, whether the sample came before or after the project");
        CHECK (run (0) < 1e-6, "kickpk without its sample is silent");
        { le::Host h; h.renderer.prepare (48000, 512); const auto e = h.handle ("{\"cmd\":\"sample\",\"id\":3,\"rate\":48000,\"l\":\"!!\"}"); CHECK (e.find ("\"error\":\"bad") != std::string::npos, "sample rejects bad data"); }
        { le::Host h; h.renderer.prepare (48000, 512); const auto hi = h.handle ("{\"cmd\":\"hello\"}"); CHECK (hi.find ("kickpk") != std::string::npos, "hello lists kickpk"); }
    }
    // 9. Kick Builder track from JSON: one sample per pitch class (ids base+pc), a fixed root, volume
    {
        auto b64 = [] (const unsigned char* d, size_t n)
        {
            static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string o;
            for (size_t i = 0; i < n; i += 3) { unsigned v = (unsigned) d[i] << 16 | (i + 1 < n ? (unsigned) d[i + 1] << 8 : 0u) | (i + 2 < n ? d[i + 2] : 0u); o += A[v >> 18 & 63]; o += A[v >> 12 & 63]; o += i + 1 < n ? A[v >> 6 & 63] : '='; o += i + 2 < n ? A[v & 63] : '='; }
            return o;
        };
        std::vector<float> sm (12000); for (size_t i = 0; i < sm.size(); ++i) sm[i] = (float) (0.8 * std::sin (6.2831853 * 90.0 * (double) i / 48000.0));
        const std::string cmd = "{\"cmd\":\"sample\",\"id\":1005,\"rate\":48000,\"l\":\"" + b64 ((const unsigned char*) sm.data(), sm.size() * sizeof (float)) + "\"}";
        auto proj = [] (int root) { return std::string ("{\"cmd\":\"project\",\"project\":{\"bpm\":140,\"tracks\":[{\"id\":4,\"name\":\"kb\",\"gain\":1,\"pan\":0,\"inst\":{\"type\":\"kbs\",\"p\":{\"base\":1000,\"root\":") + std::to_string (root) + ",\"vol\":1}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[53,0,1,1.0]]}],\"fx\":[]}],\"buses\":[],\"masterFx\":[]}}"; };
        auto run = [&] (int root, bool smp) { le::Host h; h.renderer.prepare (48000, 512); h.handle (proj (root)); if (smp) h.handle (cmd); h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}"); std::vector<float> L, R; render (h, 40, 256, L, R); return rms (L, 200, 6000); };
        CHECK (run (-1, true) > 0.1, "kbs plays the kick of the note's pitch class (F = 5)");
        CHECK (run (-1, false) < 1e-6, "kbs without its sample is silent");
        CHECK (run (2, true) < 1e-6 && run (5, true) > 0.1, "kbs with a fixed root uses that pitch class's kick");
    }
    // 10. automation lanes: fader, pan, insert parameter and master fader follow their curves while the transport runs
    {
        auto proj = [] (const std::string& trackExtra, const std::string& fx, const std::string& master)
        {
            return std::string ("{\"cmd\":\"project\",\"project\":{\"bpm\":140,") + master + "\"tracks\":[{\"id\":1,\"name\":\"k\",\"gain\":1,\"pan\":0," + trackExtra + "\"inst\":{\"type\":\"kick\",\"p\":{}},\"clips\":[{\"start\":0,\"len\":8,\"notes\":[[48,0,0.2,1.0],[48,1,0.2,1.0],[48,2,0.2,1.0],[48,3,0.2,1.0]]}],\"fx\":[" + fx + "]}],\"buses\":[],\"masterFx\":[]}}";
        };
        auto beatPeaks = [&] (const std::string& pj, bool play, std::vector<double>& pk, std::vector<double>* rpk = nullptr)
        {
            le::Host h; h.renderer.prepare (48000, 512); h.handle (pj);
            if (play) { h.handle ("{\"cmd\":\"seek\",\"beats\":0}"); h.handle ("{\"cmd\":\"play\"}"); } else h.handle ("{\"cmd\":\"note\",\"track\":1,\"pitch\":48,\"vel\":1,\"on\":true}");
            std::vector<float> L, R; render (h, 330, 256, L, R);
            const int bs = (int) (48000 * 60.0 / 140.0);
            for (int b = 0; b < 4; ++b) { double m = 0, r = 0; for (int i = b * bs; i < b * bs + 4000 && i < (int) L.size(); ++i) { m = std::max (m, (double) std::fabs (L[(size_t) i])); r = std::max (r, (double) std::fabs (R[(size_t) i])); } pk.push_back (m); if (rpk) rpk->push_back (r); }
        };
        std::vector<double> flat, ramp, lft, rgt, fxl, mst, stopped;
        beatPeaks (proj ("", "", ""), true, flat);
        beatPeaks (proj ("\"auto\":[{\"k\":\"vol\",\"pts\":[[0,0],[4,1]]}],", "", ""), true, ramp);
        CHECK (flat[0] > 0.1 && flat[3] > 0.1 && std::fabs (flat[3] / flat[0] - 1.0) < 0.2, "automation: without a lane the kicks are even");
        CHECK (ramp[0] < 0.05 * flat[0] && ramp[3] > 0.55 * flat[3] && ramp[3] > 2.0 * ramp[1], "automation: a fader lane 0 -> 1 over 4 beats fades the kicks in");
        std::vector<double> rl;
        beatPeaks (proj ("\"auto\":[{\"k\":\"pan\",\"pts\":[[0,-1],[4,-1]]}],", "", ""), true, lft, &rl);
        CHECK (lft[1] > 0.1 && rl[1] < 0.02, "automation: a pan lane at -1 puts the sound in the left channel");
        beatPeaks (proj ("", "{\"type\":\"ott\",\"on\":true,\"p\":{\"mix\":1}}", ""), true, rgt);
        beatPeaks (proj ("\"auto\":[{\"k\":\"fx\",\"fx\":0,\"p\":\"outG\",\"pts\":[[0,-60],[4,-60]]}],", "{\"type\":\"ott\",\"on\":true,\"p\":{\"mix\":1}}", ""), true, fxl);
        CHECK (rgt[1] > 0.05 && fxl[1] < 0.02 * rgt[1], "automation: an insert parameter lane (OTT output gain -60 dB) follows its curve");
        beatPeaks (proj ("", "", "\"masterAuto\":[{\"k\":\"vol\",\"pts\":[[0,0],[4,0]]}],"), true, mst);
        CHECK (mst[1] < 1e-4, "automation: a master fader lane at 0 silences the mix");
        beatPeaks (proj ("\"auto\":[{\"k\":\"vol\",\"pts\":[[0,0],[4,0]]}],", "", ""), false, stopped);
        CHECK (stopped[0] > 0.1, "automation: lanes are not applied while the transport is stopped");
        { le::Json j; const std::string txt = "[{\"k\":\"fx\",\"fx\":0,\"p\":\"scale\",\"step\":1,\"pts\":[[4,\"Major\"],[0,\"Natural minor\"]]},{\"k\":\"fx\",\"fx\":3,\"p\":\"x\",\"pts\":[[0,1]]},{\"k\":\"vol\",\"pts\":[]}]";
          if (le::JsonParser::parse (txt, j)) { std::vector<le::FxSpec> fx (1); fx[0].init (le::FxType::KeyHarm); auto ln = le::lanesFromJson (&j, fx);
            CHECK (ln.size() == 1 && ln[0].pts.size() == 2 && ln[0].pts[0].first == 0.0 && ln[0].step, "automation: option names become values, points are sorted, bad lanes are dropped"); }
          else CHECK (false, "automation: parse test json"); }
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
