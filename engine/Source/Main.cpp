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

le::FxSpec fxFromJson (const juce::var& fv)
{
    le::FxSpec f;
    const auto type = fv.getProperty ("type", "").toString().toStdString();
    f.init (le::fxTypeFromName (type));
    if (f.type == le::FxType::None) gUnsupported.push_back (type);
    f.on = (bool) fv.getProperty ("on", true);
    if (auto* po = fv.getProperty ("p", {}).getDynamicObject())
        for (const auto& kv : po->getProperties())
        {
            const auto k = kv.name.toString().toStdString();
            if (kv.value.isString()) f.setStr (k, kv.value.toString().toStdString());
            else if (kv.value.isBool()) f.setNum (k, (bool) kv.value ? 1.0 : 0.0);
            else if (kv.value.isDouble() || kv.value.isInt() || kv.value.isInt64()) f.setNum (k, (double) kv.value);
        }
    return f;
}
std::vector<le::FxSpec> fxListFromJson (const juce::var& v)
{
    std::vector<le::FxSpec> out;
    if (auto* arr = v.getArray()) for (const auto& fv : *arr) out.push_back (fxFromJson (fv));
    return out;
}

le::Project projectFromJson (const juce::var& v)
{
    le::Project p;
    p.bpm = (double) v.getProperty ("bpm", 140.0);
    p.master = (float) (double) v.getProperty ("master", 1.0);
    if (auto* lo = v.getProperty ("loop", {}).getDynamicObject())
    { p.loop = (bool) lo->getProperty ("on"); p.loopStart = (double) lo->getProperty ("start"); p.loopEnd = (double) lo->getProperty ("end"); }
    if (auto* arr = v.getProperty ("tracks", {}).getArray())
        for (const auto& tv : *arr)
        {
            le::Track t;
            t.id = (int) tv.getProperty ("id", 0); t.name = tv.getProperty ("name", "").toString().toStdString();
            t.gain = (float) (double) tv.getProperty ("gain", 1.0); t.pan = (float) (double) tv.getProperty ("pan", 0.0);
            t.mute = (bool) tv.getProperty ("mute", false); t.solo = (bool) tv.getProperty ("solo", false);
            if (auto* so = tv.getProperty ("synth", {}).getDynamicObject())
                for (const auto& kv : so->getProperties()) le::setSynthParam (t.synth, kv.name.toString().toStdString(), (float) (double) kv.value);
            if (auto* clips = tv.getProperty ("clips", {}).getArray())
                for (const auto& cv : *clips)
                {
                    le::Clip c; c.start = (double) cv.getProperty ("start", 0.0); c.len = (double) cv.getProperty ("len", 4.0);
                    if (auto* notes = cv.getProperty ("notes", {}).getArray())
                        for (const auto& nv : *notes)
                            if (auto* a = nv.getArray(); a != nullptr && a->size() >= 3)
                                c.notes.push_back ({ (double) (*a)[1], (double) (*a)[2], (int) (*a)[0], a->size() > 3 ? (float) (double) (*a)[3] : 0.8f });
                    t.clips.push_back (std::move (c));
                }
            if (auto* io = tv.getProperty ("inst", {}).getDynamicObject())
            {
                t.inst.init (le::instTypeFromName (io->getProperty ("type").toString().toStdString()));
                if (auto* po = io->getProperty ("p").getDynamicObject())
                    for (const auto& kv : po->getProperties())
                    {
                        const auto k = kv.name.toString().toStdString();
                        if (kv.value.isString()) t.inst.setStr (k, kv.value.toString().toStdString());
                        else if (kv.value.isDouble() || kv.value.isInt() || kv.value.isInt64() || kv.value.isBool()) t.inst.setNum (k, (double) kv.value);
                    }
            }
            t.fx = fxListFromJson (tv.getProperty ("fx", {}));
            if (auto* so = tv.getProperty ("sends", {}).getDynamicObject())
                for (const auto& kv : so->getProperties()) t.sends.push_back ({ kv.name.toString().getIntValue(), (float) (double) kv.value });
            p.tracks.push_back (std::move (t));
        }
    if (auto* arr = v.getProperty ("buses", {}).getArray())
        for (const auto& bv : *arr)
        {
            le::Bus b; b.id = (int) bv.getProperty ("id", 0); b.name = bv.getProperty ("name", "").toString().toStdString();
            b.gain = (float) (double) bv.getProperty ("gain", 1.0); b.pan = (float) (double) bv.getProperty ("pan", 0.0); b.mute = (bool) bv.getProperty ("mute", false);
            b.fx = fxListFromJson (bv.getProperty ("fx", {}));
            p.buses.push_back (std::move (b));
        }
    p.masterFx = fxListFromJson (v.getProperty ("masterFx", {}));
    return p;
}

juce::var instNamesVar() { juce::Array<juce::var> a; for (const auto& n : le::instSupported()) a.add (juce::String (n)); return a; }
juce::var fxNamesVar()
{
    juce::Array<juce::var> list; for (const auto& n : le::fxSupported()) list.add (juce::String (n));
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
        server = std::make_unique<Server> (*this, port);
        server->startThread();
        std::printf ("LoopEngine %s listening on 127.0.0.1:%d (%d render threads + audio thread)\n", kVersion, port, renderer.threads()); std::fflush (stdout);
    }

    void shutdown() override
    {
        if (server) { server->stopServer(); server.reset(); }
        dm.removeAudioCallback (this);
        dm.closeAudioDevice();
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
        void send (const juce::var& v) { const auto s = juce::JSON::toString (v, true) + "\n"; client->write (s.toRawUTF8(), (int) s.getNumBytesAsUTF8()); }

        void handle (const juce::var& m)
        {
            const auto cmd = m.getProperty ("cmd", "").toString();
            auto& r = app.renderer;
            if (cmd == "hello")
            {
                auto* d = app.dm.getCurrentAudioDevice();
                send (obj ({ { "t", "hello" }, { "engine", "LoopEngine" }, { "version", kVersion },
                             { "device", d ? d->getName() : juce::String() }, { "threads", app.renderer.threads() }, { "fx", fxNamesVar() }, { "inst", instNamesVar() }, { "sc", true }, { "wtfx", true }, { "sampleRate", d ? d->getCurrentSampleRate() : 0.0 },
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
            else if (cmd == "stop") r.stop();
            else if (cmd == "panic") r.panic();
            else if (cmd == "seek") r.seekBeats ((double) m.getProperty ("beats", 0.0));
            else if (cmd == "note") r.liveNote ((int) m.getProperty ("track", 0), (int) m.getProperty ("pitch", 60), (float) (double) m.getProperty ("vel", 0.8), (bool) m.getProperty ("on", true));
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
                const auto now = juce::Time::getMillisecondCounter();
                if (now - lastState >= 33)
                {
                    lastState = now;
                    float ml = 0, mr = 0; app.renderer.readMaster (ml, mr);
                    juce::Array<juce::var> tr; for (int i = 0, nt = app.nTracks.load(); i < nt; ++i) tr.add ((double) app.renderer.readTrackPeak (i));
                    juce::var st = obj ({ { "t", "state" }, { "playing", app.renderer.playing() }, { "pos", app.renderer.positionBeats() }, { "master", juce::Array<juce::var> { (double) ml, (double) mr } }, { "tracks", tr } });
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
    juce::CriticalSection projLock;
    le::Project lastProject; bool haveProject = false;
    std::vector<float> scratch;
};

START_JUCE_APPLICATION (LoopEngineApp)
