// LoopEngine: the audio engine of Loop Studio as a separate program.
// It owns the sound card, plays the project it is sent and reports position and levels.
// The user interface (Electron / phone / browser) talks to it over a local TCP socket with one JSON message per line.
#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#elif defined(__APPLE__)
 #include <pthread.h>
 #include <pthread/qos.h>
#endif
#include <juce_audio_devices/juce_audio_devices.h>
#include "Core.h"
#include "Host.h"
#include "PluginHost.h"

namespace
{
constexpr const char* kVersion = "0.1.0";

// worker threads that help the audio thread render tracks: give them a high priority so they are not left behind
void boostWorker()
{
#if defined(_WIN32)
    ::SetThreadPriority (::GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#elif defined(__APPLE__)
    pthread_set_qos_class_self_np (QOS_CLASS_USER_INTERACTIVE, 0);
#endif
}

std::vector<std::string> gUnsupported;   // effect types the engine does not have yet (filled while a project is read)

// The project is read by the same code as the Android host (Host.h): the page's JSON text is parsed there, so both hosts understand every field
// (automation lanes, Pro EQ bands, wavetable configs, the delay compensation, ...) and a new field is added in one place.
le::Project projectFromJson (const juce::var& v)
{
    le::Json j; std::vector<std::string> un;
    if (! le::JsonParser::parse (juce::JSON::toString (v, true).toStdString(), j) || ! j.isObj()) return {};
    auto p = le::projectFromJson (j, un);
    for (const auto& u : un) gUnsupported.push_back (u);
    return p;
}

juce::var instNamesVar() { juce::Array<juce::var> a; for (const auto& n : le::instSupported()) a.add (juce::String (n)); a.add ("vsti"); return a; }   // vsti: a VST3 instrument of another maker
juce::var fxNamesVar()
{
    juce::Array<juce::var> list; for (const auto& n : le::fxSupported()) list.add (juce::String (n));
    list.add ("vst");   // a VST3 effect of another maker
    return list;
}

juce::var obj (std::initializer_list<std::pair<const char*, juce::var>> kv)
{
    auto* o = new juce::DynamicObject();
    for (auto& e : kv) o->setProperty (e.first, e.second);
    return juce::var (o);
}
}

class LoopEngineApp : public juce::JUCEApplicationBase, private juce::AudioIODeviceCallback
{
public:
    const juce::String getApplicationName() override { return "LoopEngine"; }
    const juce::String getApplicationVersion() override { return kVersion; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void anotherInstanceStarted (const juce::String&) override {}
    void systemRequestedQuit() override { quit(); }
    void suspended() override {}
    void resumed() override {}
    void unhandledException (const std::exception*, const juce::String&, int) override {}

    void initialise (const juce::String& cmdLine) override
    {
        int port = 47821, buffer = 256;
        const int hc = (int) std::thread::hardware_concurrency();
        int threads = hc >= 4 ? std::min (hc - 2, 6) : 0;     // worker threads besides the audio thread (--threads N, 0 = off)
        auto args = juce::StringArray::fromTokens (cmdLine, true);
        for (int i = 0; i + 1 < args.size(); ++i)
        {
            if (args[i] == "--port") port = args[i + 1].getIntValue();
            if (args[i] == "--buffer") buffer = args[i + 1].getIntValue();
            if (args[i] == "--threads") threads = args[i + 1].getIntValue();
        }
        le::WorkPool::workerInit = &boostWorker;
        renderer.setThreads (threads);
        auto setup = dm.getAudioDeviceSetup();
        setup.bufferSize = buffer; dm.setAudioDeviceSetup (setup, false);
        const auto err = dm.initialiseWithDefaultDevices (0, 2);
        if (err.isNotEmpty()) std::fprintf (stderr, "audio device: %s\n", err.toRawUTF8());
        auto s = dm.getAudioDeviceSetup(); s.bufferSize = buffer; dm.setAudioDeviceSetup (s, true);
        dm.addAudioCallback (this);
        plugins = std::make_unique<lej::PluginManager> ([this] (const juce::var& v) { pushToPage (v); });   // VST3 plug-ins of other makers (created on this, the message thread)
        le::pluginHost() = plugins.get();
        server = std::make_unique<Server> (*this, port);
        server->startThread();
        std::printf ("LoopEngine %s listening on 127.0.0.1:%d (%d render threads + audio thread)\n", kVersion, port, renderer.threads()); std::fflush (stdout);
    }

    void shutdown() override
    {
        if (server) { server->stopServer(); server.reset(); }
        dm.removeAudioCallback (this);
        dm.closeAudioDevice();
        le::pluginHost() = nullptr; plugins.reset();
    }

    // ---- audio ----
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override
    {
        const int maxBlock = std::max (512, d->getCurrentBufferSizeSamples() * 2);
        renderer.prepare (d->getCurrentSampleRate(), maxBlock);
        const juce::ScopedLock sl (projLock);
        if (haveProject) renderer.setProject (lastProject);
    }
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        if (numOut < 1) return;
        scratch.resize ((size_t) n);
        renderer.process (out[0], numOut > 1 ? out[1] : scratch.data(), n);
        for (int c = 2; c < numOut; ++c) std::memset (out[c], 0, sizeof (float) * (size_t) n);
    }

    void setProject (const juce::var& v)
    {
        auto p = projectFromJson (v);
        nTracks.store ((int) p.tracks.size());
        { const juce::ScopedLock sl (projLock); lastProject = p; haveProject = true; }
        renderer.setProject (std::move (p));
    }

    // messages for the page that do not come as an answer (plug-in list, plug-in state): the server thread sends them
    void pushToPage (const juce::var& v) { const juce::ScopedLock sl (outLock); if (outbox.size() > 400) outbox.erase (outbox.begin()); outbox.push_back (v); }
    std::vector<juce::var> takeOutbox() { std::vector<juce::var> o; const juce::ScopedLock sl (outLock); o.swap (outbox); return o; }
    std::unique_ptr<lej::PluginManager> plugins;

    le::Renderer renderer;
    juce::AudioDeviceManager dm;
    std::atomic<int> nTracks { 0 };

private:
    class Server : public juce::Thread
    {
    public:
        Server (LoopEngineApp& a, int p) : juce::Thread ("engine-server"), app (a), port (p) {}
        void stopServer() { signalThreadShouldExit(); listener.close(); if (client) client->close(); stopThread (2000); }

        void run() override
        {
            if (! listener.createListener (port, "127.0.0.1")) { std::fprintf (stderr, "cannot listen on port %d\n", port); return; }
            while (! threadShouldExit())
            {
                client.reset (listener.waitForNextConnection());
                if (client == nullptr) continue;
                serve();
                client.reset();
            }
        }

    private:
        // belt and braces: no raw control character or unknown escape can reach the app inside a message
        static juce::String cleanJson (const juce::String& in)
        {
            juce::String out; out.preallocateBytes ((size_t) in.getNumBytesAsUTF8() + 16);
            bool esc = false;
            for (auto it = in.getCharPointer(); ! it.isEmpty();)
            {
                const auto c = it.getAndAdvance();
                if (esc) { esc = false; if (c == '"' || c == '\\' || c == '/' || c == 'b' || c == 'f' || c == 'n' || c == 'r' || c == 't' || c == 'u') out << juce::String::charToString (c); else out << "u0020"; continue; }
                if (c == '\\') { esc = true; out << "\\"; continue; }
                out << juce::String::charToString (c < 32 ? (juce::juce_wchar) ' ' : c);
            }
            return out;
        }
        // a socket may take only part of a big message in one write (a plug-in list is hundreds of KB): write until all of it is gone, and never let two threads mix their lines
        std::mutex sendMtx;
        void send (const juce::var& v)
        {
            const auto s = cleanJson (juce::JSON::toString (v, true)) + "\n";
            const char* p = s.toRawUTF8(); int left = (int) s.getNumBytesAsUTF8();
            std::lock_guard<std::mutex> lk (sendMtx);
            while (left > 0 && client != nullptr) { const int w = client->write (p, left); if (w <= 0) break; p += w; left -= w; }
        }

        void handle (const juce::var& m)
        {
            const auto cmd = m.getProperty ("cmd", "").toString();
            auto& r = app.renderer;
            if (cmd == "hello")
            {
                auto* d = app.dm.getCurrentAudioDevice();
                send (obj ({ { "t", "hello" }, { "engine", "LoopEngine" }, { "version", kVersion },
                             { "device", d ? d->getName() : juce::String() }, { "threads", app.renderer.threads() }, { "fx", fxNamesVar() }, { "inst", instNamesVar() }, { "sc", true }, { "wtfx", true }, { "vst", true }, { "vstSandbox", app.plugins != nullptr && app.plugins->sandboxAvailable() }, { "vstIsolated", app.plugins != nullptr && app.plugins->sandboxOn() }, { "sampleRate", d ? d->getCurrentSampleRate() : 0.0 },
                             { "buffer", d ? d->getCurrentBufferSizeSamples() : 0 }, { "latencyMs", d ? 1000.0 * d->getOutputLatencyInSamples() / std::max (1.0, d->getCurrentSampleRate()) : 0.0 } }));
            }
            else if (cmd == "project")
            {
                gUnsupported.clear(); app.setProject (m.getProperty ("project", {}));
                juce::Array<juce::var> un; for (const auto& u : gUnsupported) un.addIfNotAlreadyThere (juce::String (u));
                if (! un.isEmpty()) send (obj ({ { "t", "unsupported" }, { "effects", un } }));
            }
            else if (cmd == "play") r.play ((int) std::llround ((double) m.getProperty ("delayMs", 0.0) * r.sampleRateNow() / 1000.0));
            else if (cmd == "wavetable")
            {
                // user wavetable for slot 0-3: base64 of little-endian float32, frames of 2048 samples
                juce::MemoryOutputStream out; juce::String err;
                const int slot = (int) m.getProperty ("slot", 0);
                if (! juce::Base64::convertFromBase64 (out, m.getProperty ("data", "").toString())) err = "bad data";
                const size_t nFloat = out.getDataSize() / sizeof (float), nf = nFloat / (size_t) ls::kTable;
                if (err.isEmpty() && (nf < 1 || nf > (size_t) ls::kMaxFrames || slot < 0 || slot >= ls::kCustom)) err = "bad size or slot";
                if (err.isEmpty())
                {
                    std::vector<float> fr (nf * (size_t) ls::kTable); std::memcpy (fr.data(), out.getData(), fr.size() * sizeof (float));
                    r.tableBank().setCustom (slot, ls::buildTableSet (fr.data(), (int) nf, m.getProperty ("name", "User").toString().toStdString()));
                }
                send (obj ({ { "t", "wavetable" }, { "slot", slot }, { "error", err } }));
            }
            else if (cmd == "sample")
            {
                // a decoded sample (the kick pack, a Kick Builder kick): base64 of little-endian float32 per channel ("l", and "r" when stereo), at "rate" Hz
                juce::MemoryOutputStream a, b; juce::String err; const int id = (int) m.getProperty ("id", 0);
                auto s = std::make_shared<le::Sample>(); s->rate = (double) m.getProperty ("rate", 48000.0);
                const auto rs = m.getProperty ("r", "").toString();
                if (! juce::Base64::convertFromBase64 (a, m.getProperty ("l", "").toString()) || a.getDataSize() < 8 * sizeof (float) || a.getDataSize() > 16u * 1024 * 1024) err = "bad data";
                if (err.isEmpty() && rs.isNotEmpty() && (! juce::Base64::convertFromBase64 (b, rs) || b.getDataSize() != a.getDataSize())) err = "bad right channel";
                if (err.isEmpty() && (s->rate < 8000 || s->rate > 384000)) err = "bad rate";
                if (err.isEmpty())
                {
                    s->l.resize (a.getDataSize() / sizeof (float)); std::memcpy (s->l.data(), a.getData(), s->l.size() * sizeof (float));
                    if (b.getDataSize() > 0) { s->r.resize (s->l.size()); std::memcpy (s->r.data(), b.getData(), s->r.size() * sizeof (float)); }
                    r.setSample (id, s);
                }
                send (obj ({ { "t", "sample" }, { "id", id }, { "error", err } }));
            }
            else if (cmd == "wttable")
            {
                // Wavetable synth table: base64 of little-endian float32, frames of 2048 samples, for slot 0 or 1 of a track
                juce::MemoryOutputStream raw; juce::String err; const int tid = (int) m.getProperty ("track", 0), slot = (int) m.getProperty ("slot", 0);
                if (! juce::Base64::convertFromBase64 (raw, m.getProperty ("data", "").toString())) err = "bad data";
                const size_t nf = raw.getDataSize() / sizeof (float) / 2048;
                if (err.isEmpty() && (nf < 1 || nf > 256 || slot < 0 || slot > 1)) err = "bad size or slot";
                if (err.isEmpty())
                {
                    std::vector<float> fr (nf * 2048); std::memcpy (fr.data(), raw.getData(), fr.size() * sizeof (float));
                    r.setWtTable (tid, slot, le::WtTable::build ((int) nf, fr.data()));
                }
                send (obj ({ { "t", "wttable" }, { "track", tid }, { "slot", slot }, { "error", err } }));
            }
            else if (cmd == "stop") r.stop();
            else if (cmd == "panic") r.panic();
            else if (cmd == "seek") r.seekBeats ((double) m.getProperty ("beats", 0.0));
            else if (cmd == "note") r.liveNote ((int) m.getProperty ("track", 0), (int) m.getProperty ("pitch", 60), (float) (double) m.getProperty ("vel", 0.8), (bool) m.getProperty ("on", true));
            else if (cmd == "plugscan") { if (app.plugins) app.plugins->scan(); }
            else if (cmd == "plugreload") { if (app.plugins) app.plugins->reload (m.getProperty ("key", "").toString().toStdString()); }
            else if (cmd == "plugpaths") { if (app.plugins) { juce::StringArray p; if (auto* a = m.getProperty ("paths", juce::var()).getArray()) for (const auto& v : *a) if (v.toString().isNotEmpty()) p.add (v.toString()); app.plugins->setExtraPaths (p); } }
            else if (cmd == "plugmode") { if (app.plugins) app.plugins->setSandbox ((bool) m.getProperty ("isolate", true)); }
            else if (cmd == "plugeditor") { if (app.plugins) app.plugins->openEditor (m.getProperty ("key", "").toString().toStdString()); }
            else if (cmd == "probe") r.setProbe ((int) m.getProperty ("kind", 0), (int) m.getProperty ("id", 0), (int) m.getProperty ("fx", 0));
            else if (cmd == "devices")
            {
                juce::Array<juce::var> list;
                if (auto* t = app.dm.getCurrentDeviceTypeObject()) for (auto& n : t->getDeviceNames (false)) list.add (n);
                send (obj ({ { "t", "devices" }, { "outputs", list } }));
            }
            else if (cmd == "setDevice")
            {
                auto s = app.dm.getAudioDeviceSetup();
                if (m.hasProperty ("name")) s.outputDeviceName = m.getProperty ("name", "").toString();
                if (m.hasProperty ("buffer")) s.bufferSize = (int) m.getProperty ("buffer", 256);
                const auto e = app.dm.setAudioDeviceSetup (s, true);
                send (obj ({ { "t", "setDevice" }, { "error", e } }));
            }
        }

        void serve()
        {
            juce::String pending; char buf[8192]; juce::uint32 lastState = 0;
            while (! threadShouldExit() && client != nullptr && client->isConnected())
            {
                if (client->waitUntilReady (true, 20) == 1)
                {
                    const int n = client->read (buf, sizeof (buf), false);
                    if (n <= 0) break;
                    pending += juce::String::fromUTF8 (buf, n);
                    if (pending.length() > 64 * 1024 * 1024) break;
                    for (int nl; (nl = pending.indexOfChar ('\n')) >= 0;)
                    {
                        const auto line = pending.substring (0, nl); pending = pending.substring (nl + 1);
                        const auto v = juce::JSON::parse (line);
                        if (v.isObject()) handle (v);
                    }
                }
                for (const auto& v : app.takeOutbox()) send (v);
                const auto now = juce::Time::getMillisecondCounter();
                if (now - lastState >= 33)
                {
                    lastState = now;
                    float ml = 0, mr = 0; app.renderer.readMaster (ml, mr);
                    juce::Array<juce::var> tr; for (int i = 0, nt = app.nTracks.load(); i < nt; ++i) tr.add ((double) app.renderer.readTrackPeak (i));
                    juce::Array<juce::var> bs; for (int i = 0, nb = app.renderer.busCount(); i < nb; ++i) bs.add ((double) app.renderer.readBusPeak (i));
                    juce::var st = obj ({ { "t", "state" }, { "playing", app.renderer.playing() }, { "pos", app.renderer.positionBeats() }, { "master", juce::Array<juce::var> { (double) ml, (double) mr } }, { "tracks", tr }, { "ks", app.renderer.readKms() }, { "buses", bs } });
                    {   // the load of the engine: the worst callback as a share of the buffer, and the audio thread and each worker thread as a share of the time
                        float dsp = 0, cores[17] {}; const int nc = app.renderer.readLoad (dsp, cores, 17); juce::Array<juce::var> cv; for (int i = 0; i < nc; ++i) cv.add ((double) cores[i]);
                        st.getDynamicObject()->setProperty ("cpu", obj ({ { "dsp", (double) dsp }, { "cores", cv } }));
                    }
                    {   // the watched insert (the page's Imager and Clipper windows): last 1024 output samples of L and R and the peaks going in and coming out
                        std::vector<float> pv; float ip = 0, op = 0;
                        if (app.renderer.readProbe (pv, 1024, ip, op))
                            st.getDynamicObject()->setProperty ("probe", obj ({ { "l", juce::Base64::toBase64 (pv.data() + 2 * 1024, 1024 * sizeof (float)) }, { "r", juce::Base64::toBase64 (pv.data() + 3 * 1024, 1024 * sizeof (float)) }, { "ip", (double) ip }, { "op", (double) op } }));
                    }
                    send (st);
                }
            }
        }

        LoopEngineApp& app; int port;
        juce::StreamingSocket listener; std::unique_ptr<juce::StreamingSocket> client;
    };

    std::unique_ptr<Server> server;
    juce::CriticalSection projLock, outLock;
    std::vector<juce::var> outbox;
    le::Project lastProject; bool haveProject = false;
    std::vector<float> scratch;
};

START_JUCE_APPLICATION (LoopEngineApp)
