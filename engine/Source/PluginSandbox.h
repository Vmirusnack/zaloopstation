// The engine's side of a plug-in that runs in its own process (LoopPluginHost). The audio goes over shared memory (PlugShm.h), the host tells what happens
// on its standard output ("L <latency> <name>" loaded, "E <text>" error, "S <state>" the plug-in's state, "W 1|0" window open or closed), and the engine
// gives it commands through the shared memory. If the host dies (the plug-in crashed) the engine keeps playing: the slot passes the sound or is silent.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PlugShm.h"

namespace lej
{
class RemoteProc : private juce::Thread
{
public:
    struct Events
    {
        std::function<void (int latency, const std::string& name)> loaded;
        std::function<void (const std::string& text)> error;       // the plug-in did not load
        std::function<void (const std::string& b64)> state;
        std::function<void (bool open)> window;
        std::function<void()> crashed;                               // the host process is gone after it had loaded
    };
    explicit RemoteProc (Events e) : juce::Thread ("plug-in host reader"), ev (std::move (e)) {}
    ~RemoteProc() override { stop(); }

    // ---- message thread ----
    bool start (const juce::File& hostExe, const juce::PluginDescription& d, const std::string& state, double sr, int block, bool inst, std::string& err)
    {
        static std::atomic<unsigned> counter { 0 };
        tag = juce::String::toHexString ((int) juce::Time::getMillisecondCounter()).toStdString() + std::to_string (++counter);
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
        shmFile = tmp.getChildFile ("zls_" + juce::String (tag) + ".shm"); descFile = tmp.getChildFile ("zls_" + juce::String (tag) + ".xml"); stateFile = tmp.getChildFile ("zls_" + juce::String (tag) + ".st");
        sampleRate = sr; isInst = inst;
        {
            juce::FileOutputStream os (shmFile); if (os.failedToOpen()) { err = "the shared memory file could not be made"; return false; }
            os.setPosition (0); os.truncate();
            std::vector<char> zeros (65536, 0); for (size_t left = sizeof (le::Shm); left > 0;) { const size_t k = std::min (left, zeros.size()); os.write (zeros.data(), k); left -= k; }
        }
        map = std::make_unique<juce::MemoryMappedFile> (shmFile, juce::MemoryMappedFile::readWrite, false);
        if (map->getData() == nullptr || map->getSize() < (size_t) sizeof (le::Shm)) { err = "the shared memory could not be mapped"; return false; }
        shm = static_cast<le::Shm*> (map->getData()); shm->magic = le::kShmMagic; shm->version = le::kShmVersion; shm->sampleRate = sr; shm->isInst = inst ? 1 : 0;
        if (! sig.create (tag)) { err = "the wake-up signal could not be made"; return false; }
        es.m = shm; es.sig = &sig;
        if (auto xml = d.createXml()) xml->writeTo (descFile);
        if (! state.empty()) stateFile.replaceWithText (juce::String (state));
        juce::StringArray args { hostExe.getFullPathName(), "--plugin", shmFile.getFullPathName(), juce::String (tag), descFile.getFullPathName(),
                                 state.empty() ? juce::String ("-") : stateFile.getFullPathName(), juce::String (sr, 1), juce::String (block), inst ? "1" : "0" };
        if (! child.start (args, juce::ChildProcess::wantStdOut)) { err = "the plug-in host could not be started"; return false; }
        zeros.assign ((size_t) le::kShmBlock, 0.0f);
        startedAtMs = juce::Time::getMillisecondCounterHiRes(); started = true; startThread();
        return true;
    }
    void stop()
    {
        if (started)
        {
            stopping = true; if (shm != nullptr) shm->quit.store (1); sig.post();
            if (! child.waitForProcessToFinish (2000)) child.kill();
            stopThread (1000); started = false;
        }
        es.m = nullptr; shm = nullptr; map.reset(); sig.close();
        shmFile.deleteFile(); shmFile.withFileExtension ("log").deleteFile(); descFile.deleteFile(); stateFile.deleteFile();
    }
    void command (le::ShmCmd c) { if (shm != nullptr && ready.load() && ! dead.load()) shm->cmd.store (c); }
    void beat() { if (shm != nullptr) shm->engineBeat.fetch_add (1); }
    bool isReady() const { return ready.load() && ! dead.load(); }
    bool isDead() const { return dead.load(); }
    uint32_t missedBlocks() const { return es.missed; }

    // ---- audio thread ----
    // an effect: L/R in place. false when the plug-in did not answer (the caller leaves the sound as it is)
    bool fx (float* L, float* R, int n)
    {
        if (! isReady()) return false;
        for (int off = 0; off < n; off += le::kShmBlock)
        {
            const int k = std::min (le::kShmBlock, n - off); es.timeoutMs = budget (k);
            if (! es.exchange (L + off, R + off, k, nullptr, 0)) return false;
            std::memcpy (L + off, shm->out[0], sizeof (float) * (size_t) k); std::memcpy (R + off, shm->out[1], sizeof (float) * (size_t) k);
        }
        return true;
    }
    // an instrument: the events go with the first piece. Output in L/R (silence when the plug-in did not answer)
    void render (float* L, float* R, int n, const le::ShmMidi* evs, int nev)
    {
        std::memset (L, 0, sizeof (float) * (size_t) n); std::memset (R, 0, sizeof (float) * (size_t) n);
        if (! isReady()) return;
        for (int off = 0; off < n; off += le::kShmBlock)
        {
            const int k = std::min (le::kShmBlock, n - off); es.timeoutMs = budget (k);
            if (! es.exchange (zeros.data(), zeros.data(), k, off == 0 ? evs : nullptr, off == 0 ? nev : 0)) return;
            std::memcpy (L + off, shm->out[0], sizeof (float) * (size_t) k); std::memcpy (R + off, shm->out[1], sizeof (float) * (size_t) k);
        }
    }
    int latency() const { return shm != nullptr ? shm->latency.load() : 0; }

private:
    double budget (int frames) const { return std::max (2.0, 0.7 * 1000.0 * (double) frames / std::max (1.0, sampleRate)); }
    void run() override
    {
        std::string line; char buf[8192];
        for (;;)
        {
            const int got = child.readProcessOutput (buf, (int) sizeof (buf));
            if (got <= 0) break;
            for (int i = 0; i < got; ++i)
            {
                if (buf[i] != '\n') { if (line.size() < 64u * 1024u * 1024u) line.push_back (buf[i]); continue; }
                handle (line); line.clear();
            }
        }
        if (! stopping.load())
        {
            const bool wasReady = ready.exchange (false); dead = true;
            if (wasReady) { if (ev.crashed) ev.crashed(); }
            else if (ev.error) ev.error ("the plug-in host stopped before the plug-in was loaded (the plug-in may have crashed while loading)" + deathNote());
        }
    }
public:
    // for a host that is still loading: how long it has been and the last step it logged (a big plug-in is slow, a stuck one stops at one step)
    bool warned = false; double startedAtMs = 0;
    double ageSeconds() const { return (juce::Time::getMillisecondCounterHiRes() - startedAtMs) / 1000.0; }
    std::string lastStep() const
    {
        auto lines = juce::StringArray::fromLines (shmFile.withFileExtension ("log").loadFileAsString()); lines.removeEmptyStrings();
        return lines.size() > 0 ? lines[lines.size() - 1].toStdString() : std::string ("nothing yet");
    }
private:
    // what is known about why the host died: its exit code, the last step it logged, and (on a Mac) the newest crash report
    std::string deathNote()
    {
        child.waitForProcessToFinish (1500);
        juce::String t = " [exit code " + juce::String ((int) child.getExitCode());
        auto lines = juce::StringArray::fromLines (shmFile.withFileExtension ("log").loadFileAsString());
        lines.removeEmptyStrings();
        if (lines.size() > 0) t << "; last step: " << lines[lines.size() - 1];
       #if JUCE_MAC
        {
            auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Logs/DiagnosticReports");
            juce::File newest; juce::Time nt;
            for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "LoopPluginHost*"))
                if (f.getLastModificationTime() > nt && (juce::Time::getCurrentTime() - f.getLastModificationTime()).inSeconds() < 120) { newest = f; nt = f.getLastModificationTime(); }
            if (newest.existsAsFile())
            {
                const auto txt = newest.loadFileAsString();
                auto pick = [&] (const juce::String& key) { auto i = txt.indexOf (key); if (i < 0) return juce::String(); auto j = i + key.length(); return txt.substring (j, txt.indexOfChar (j, '"')); };
                t << "; crash report: " << pick ("\"signal\":\"") << " " << pick ("\"type\":\"") << " " << pick ("\"indicator\":\"");
                int at = std::max (0, txt.indexOf ("\"triggered\":true")), n = 0;
                for (int i = txt.indexOf (at, "\"symbol\":\""); i >= 0 && n < 6; i = txt.indexOf (i + 10, "\"symbol\":\""), ++n)
                { auto j = i + 10; t << (n == 0 ? "; at " : " < ") << txt.substring (j, txt.indexOfChar (j, '"')); }
            }
        }
       #endif
        return (t + "]").toStdString();
    }
    void handle (const std::string& l)
    {
        if (l.size() < 2) return;
        const std::string rest = l.size() > 2 ? l.substr (2) : std::string();
        if (l[0] == 'L')
        {
            const size_t sp = rest.find (' '); const int lat = std::atoi (rest.c_str());
            ready = true; if (ev.loaded) ev.loaded (lat, sp == std::string::npos ? std::string() : rest.substr (sp + 1));
        }
        else if (l[0] == 'E') { if (ev.error) ev.error (rest); }
        else if (l[0] == 'S') { if (ev.state) ev.state (rest); }
        else if (l[0] == 'W') { if (ev.window) ev.window (rest == "1"); }
    }

    Events ev; std::string tag; juce::File shmFile, descFile, stateFile; std::unique_ptr<juce::MemoryMappedFile> map; le::Shm* shm = nullptr; le::Signal sig; le::ShmEngineSide es;
    juce::ChildProcess child; std::vector<float> zeros; std::atomic<bool> ready { false }, dead { false }, stopping { false }; bool started = false, isInst = false; double sampleRate = 44100;
};
}
