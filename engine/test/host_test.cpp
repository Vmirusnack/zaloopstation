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
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
