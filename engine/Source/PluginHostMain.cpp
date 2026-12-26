// LoopPluginHost: a small program that holds ONE VST3 plug-in (or scans for plug-ins) for the engine, so that a plug-in that crashes cannot take the engine
// and the song down with it (Bitwig-style plug-in isolation).
//   LoopPluginHost --plugin <shm file> <tag> <description.xml> <state file|-> <sample rate> <block> <instrument 0|1>
//   LoopPluginHost --scan <list.xml> <crash file>
// It tells the engine what happens on standard output, one line each: "L <latency> <name>", "E <text>", "S <state base64>", "W 1|0".
#include <cstdio>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PlugShm.h"
#include "PlugLoad.h"

namespace
{
void say (const char* kind, const std::string& text)
{
    std::fputs (kind, stdout); std::fputc (' ', stdout); std::fputs (text.c_str(), stdout); std::fputc ('\n', stdout); std::fflush (stdout);
}

// the audio thread of the host: wakes up for every block of the engine, runs the plug-in, answers
class AudioLoop : public juce::Thread
{
public:
    AudioLoop (le::Shm* m, le::Signal& s, juce::AudioPluginInstance& pl, bool inst)
        : juce::Thread ("plug-in audio"), shm (m), sig (s), p (pl), isInst (inst)
    {
        const int ch = std::max (2, std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()));
        buf.setSize (ch, le::kShmBlock, false, true, true); midi.ensureSize (2048);
    }
    void run() override
    {
        uint32_t done = shm->req.load();
        while (! threadShouldExit() && shm->quit.load() == 0)
        {
            if (! sig.wait (200)) continue;
            le::shmHostStep (shm, done, [this] (int n) { block (n); });
        }
    }
private:
    void block (int n)
    {
        juce::ScopedNoDenormals nd;
        buf.clear();
        if (! isInst) { std::memcpy (buf.getWritePointer (0), shm->in[0], sizeof (float) * (size_t) n); std::memcpy (buf.getWritePointer (1), shm->in[1], sizeof (float) * (size_t) n); }
        midi.clear();
        for (int i = 0; i < shm->nMidi; ++i)
        {
            const auto& e = shm->midi[i]; if (e.len < 1 || e.len > 3) continue;
            midi.addEvent (juce::MidiMessage (e.d, e.len, 0.0), std::max (0, std::min (n - 1, (int) e.offset)));
        }
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), n);
        p.processBlock (view, midi);
        std::memcpy (shm->out[0], view.getReadPointer (0), sizeof (float) * (size_t) n);
        std::memcpy (shm->out[1], view.getReadPointer (p.getTotalNumOutputChannels() > 1 ? 1 : 0), sizeof (float) * (size_t) n);
    }
    le::Shm* shm; le::Signal& sig; juce::AudioPluginInstance& p; bool isInst; juce::AudioBuffer<float> buf; juce::MidiBuffer midi;
};

class HostApp : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "LoopPluginHost"; }
    const juce::String getApplicationVersion() override { return "1.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String&) override
    {
        auto a = getCommandLineParameterArray();
        if (a.size() >= 4 && a[0] == "--scan") { scan (juce::File (a[1]), juce::File (a[2]), juce::File (a[3]), a); setApplicationReturnValue (0); quit(); return; }
        if (a.size() >= 8 && a[0] == "--plugin")   // "--plugin" and the seven things the engine passes (see RemoteProc::start)
 { if (! openPlugin (a)) { setApplicationReturnValue (2); quit(); } return; }
        std::fputs ("usage: LoopPluginHost --plugin <shm> <tag> <desc.xml> <state|-> <rate> <block> <inst> | --scan <list.xml> <crash file> <failed file> [folder ...]\n", stderr);
        setApplicationReturnValue (1); quit();
    }
    void shutdown() override { stopTimer(); window.reset(); audio.reset(); proc.reset(); }
    void anotherInstanceStarted (const juce::String&) override {}
    void systemRequestedQuit() override { quit(); }

private:
    // ---------------- scanning ----------------
    void scan (const juce::File& listFile, const juce::File& crashFile, const juce::File& failedFile, const juce::StringArray& args)
    {
        juce::StringArray failed;
        juce::AudioPluginFormatManager fm; fm.addDefaultFormats();
        juce::KnownPluginList list;
        if (auto xml = juce::XmlDocument::parse (listFile)) list.recreateFromXml (*xml);
        for (const auto& t : list.getTypes()) { bool there = false; for (int f = 0; f < fm.getNumFormats(); ++f) if (fm.getFormat (f)->getName() == t.pluginFormatName) there = fm.getFormat (f)->doesPluginStillExist (t); if (! there) list.removeType (t); }   // uninstalled ones go
        listFile.getParentDirectory().createDirectory();
        juce::Array<int> order;   // VST3 first: Audio Units are slow to check, the plug-ins most people want should not wait for them
        for (int f = 0; f < fm.getNumFormats(); ++f) if (fm.getFormat (f)->getName() == "VST3") order.add (f);
        for (int f = 0; f < fm.getNumFormats(); ++f) if (fm.getFormat (f)->getName() != "VST3") order.add (f);
        for (int f : order)
        {
            auto* fmt = fm.getFormat (f);
            juce::FileSearchPath where (fmt->getDefaultLocationsToSearch()); for (int i = 4; i < args.size(); ++i) where.addIfNotAlreadyThere (juce::File (args[i]));   // the folders the user added
            juce::PluginDirectoryScanner sc (list, *fmt, where, true, crashFile, false);
            juce::String name;
            while (sc.scanNextFile (true, name))
            {
                if (auto xml = list.createXml()) xml->writeTo (listFile);   // after every file: if the next plug-in crashes the host, what was found stays
                say ("P", name.toStdString());
            }
            for (const auto& ff : sc.getFailedFiles()) failed.addIfNotAlreadyThere (fmt->getName() + ": " + ff);
        }
        if (auto xml = list.createXml()) xml->writeTo (listFile);
        failedFile.replaceWithText (failed.joinIntoString ("\n"));
    }

    // ---------------- one plug-in ----------------
    // where the host got to: the engine reads this when the host dies without a word
    void crumb (const char* what) { if (log.getFullPathName().isNotEmpty()) log.appendText (juce::String (what) + "\n"); }
    juce::File log;
    bool openPlugin (const juce::StringArray& a)
    {
        const juce::File shmFile (a[1]); log = shmFile.withFileExtension ("log"); log.deleteFile(); crumb ("started"); tag = a[2].toStdString();
        const double sr = a[5].getDoubleValue(); const int block = std::max (64, a[6].getIntValue()); isInst = a[7].getIntValue() != 0;
        map = std::make_unique<juce::MemoryMappedFile> (shmFile, juce::MemoryMappedFile::readWrite, false);
        if (map->getData() == nullptr || map->getSize() < (size_t) sizeof (le::Shm)) { say ("E", "the host could not map the shared memory"); return false; }
        shm = static_cast<le::Shm*> (map->getData()); crumb ("shared memory mapped");
        if (shm->magic != le::kShmMagic || shm->version != le::kShmVersion) { say ("E", "the engine and the plug-in host are different versions"); return false; }
        if (! sig.open (tag)) { say ("E", "the host could not open the wake-up signal"); return false; }

        crumb ("wake-up signal opened");
        juce::PluginDescription d;
        { auto xml = juce::XmlDocument::parse (juce::File (a[3])); if (xml == nullptr || ! d.loadFromXml (*xml)) { say ("E", "the plug-in description could not be read"); return false; } }
        std::string state; if (a[4] != "-") state = juce::File (a[4]).loadFileAsString().toStdString();

        crumb ("loading the plug-in");
        juce::AudioPluginFormatManager fm; fm.addDefaultFormats();
        juce::String err;
        proc = fm.createPluginInstance (d, sr, block, err);
        crumb (proc != nullptr ? "plug-in loaded" : "plug-in did not load");
        if (proc == nullptr) { say ("E", err.isNotEmpty() ? err.toStdString() : std::string ("the plug-in did not load")); return false; }
        lej::configureInstance (*proc, isInst, sr, block, state); crumb ("plug-in prepared");
        lastState = lej::stateOf (*proc);

        audio = std::make_unique<AudioLoop> (shm, sig, *proc, isInst);
        if (! audio->startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (8))) audio->startThread (juce::Thread::Priority::highest);
        crumb ("audio thread started");
        shm->latency.store (proc->getLatencySamples());
        shm->hostReady.store (1);
        crumb ("ready");
        say ("L", std::to_string (proc->getLatencySamples()) + " " + proc->getName().toStdString());
        lastEngineBeat = shm->engineBeat.load(); beatAt = juce::Time::getMillisecondCounterHiRes();
        startTimer (30);
        return true;
    }
    void timerCallback() override
    {
        shm->hostBeat.fetch_add (1);
        const double now = juce::Time::getMillisecondCounterHiRes();
        const uint32_t eb = shm->engineBeat.load();
        if (eb != lastEngineBeat) { lastEngineBeat = eb; beatAt = now; }
        else if (now - beatAt > 10000.0) { quit(); return; }                  // the engine is gone: nobody needs this host any more
        if (shm->quit.load() != 0) { quit(); return; }
        switch (shm->cmd.exchange (le::CmdNone))
        {
            case le::CmdOpenEditor: openEditor(); break;
            case le::CmdCloseEditor: closeEditor(); break;
            case le::CmdSendState: sendState (true); break;
            default: break;
        }
        if (window != nullptr && ++ticks % 50 == 0) sendState (false);         // while the window is open the engine gets the state now and then
    }
    void sendState (bool force)
    {
        const auto st = lej::stateOf (*proc);
        if (! force && st == lastState) return;
        lastState = st; say ("S", st);
    }
    struct Win : juce::DocumentWindow
    {
        Win (HostApp& h, const juce::String& title, juce::AudioProcessorEditor* ed) : juce::DocumentWindow (title, juce::Colours::black, juce::DocumentWindow::closeButton), host (h)
        { setUsingNativeTitleBar (true); setContentOwned (ed, true); setResizable (ed->isResizable(), false); centreWithSize (getWidth(), getHeight()); setVisible (true); }
        void closeButtonPressed() override { juce::MessageManager::callAsync ([h = &host] { h->closeEditor(); }); }
        HostApp& host;
    };
    void openEditor()
    {
        if (window != nullptr) { window->toFront (true); return; }
        if (! proc->hasEditor()) { say ("E", "this plug-in has no window"); return; }
        juce::Process::makeForegroundProcess();
        auto* ed = proc->createEditorIfNeeded(); if (ed == nullptr) { say ("E", "the plug-in window could not be made"); return; }
        window = std::make_unique<Win> (*this, proc->getName(), ed); say ("W", "1");
    }
    void closeEditor()
    {
        if (window == nullptr) return;
        window.reset(); say ("W", "0"); sendState (true);
    }

    std::unique_ptr<juce::MemoryMappedFile> map; le::Shm* shm = nullptr; le::Signal sig; std::string tag, lastState; bool isInst = false;
    std::unique_ptr<juce::AudioPluginInstance> proc; std::unique_ptr<AudioLoop> audio; std::unique_ptr<Win> window;
    uint32_t lastEngineBeat = 0; double beatAt = 0; int ticks = 0;
};
}

START_JUCE_APPLICATION (HostApp)
