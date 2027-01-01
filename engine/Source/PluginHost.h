// Plug-ins from other makers (VST3) for the desktop engine, on top of JUCE. The renderer asks this class (through le::PluginHost) for the effect or instrument of a slot;
// the plug-in itself is created on the message thread, so until it is there the slot passes the sound through (effect) or is silent (instrument).
#pragma once
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Plug.h"
#include "PlugLoad.h"
#include "PluginSandbox.h"

namespace lej
{
class PluginManager;

// one plug-in instance. Created and destroyed on the message thread; the audio threads only use `live`.
struct Slot
{
    std::string id, key, state, name; bool isInst = false;
    std::atomic<juce::AudioPluginInstance*> live { nullptr };
    std::atomic<int> latency { 0 };
    std::unique_ptr<juce::AudioPluginInstance> owner;
    std::unique_ptr<juce::DocumentWindow> window;
    std::string lastState; bool baseline = false;
    // a plug-in in its own process (LoopPluginHost): `remote` lives on the message thread, the audio threads only use `rlive`
    std::shared_ptr<RemoteProc> remote; std::atomic<RemoteProc*> rlive { nullptr }; std::vector<std::shared_ptr<RemoteProc>> grave; std::atomic<int> gen { 0 };
    double sr = 44100; int blockMax = 512;
};

inline std::shared_ptr<Slot> makeSlot() { return std::shared_ptr<Slot> (new Slot, [] (Slot* s) { juce::MessageManager::callAsync ([s] { s->live.store (nullptr); delete s; }); }); }

class PluginFx : public le::Fx
{
public:
    PluginFx (std::shared_ptr<Slot> sl, int mb) : s (std::move (sl)), maxBlock (std::max (64, mb)) {}
    int latency() const override { return s->latency.load(); }
    void process (float* L, float* R, int n, const le::FxSpec&) override
    {
        if (auto* r = s->rlive.load()) { r->fx (L, R, n); return; }   // in its own process: a late or dead plug-in leaves the sound as it is
        auto* p = s->live.load(); if (p == nullptr) return;   // not loaded (yet): the sound passes
        const int ch = std::max (2, std::max (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()));
        if (buf.getNumChannels() < ch || buf.getNumSamples() < maxBlock) buf.setSize (ch, maxBlock, false, true, true);
        juce::ScopedNoDenormals nd;
        for (int off = 0; off < n; off += maxBlock)
        {
            const int k = std::min (maxBlock, n - off);
            buf.clear();
            std::memcpy (buf.getWritePointer (0), L + off, sizeof (float) * (size_t) k); std::memcpy (buf.getWritePointer (1), R + off, sizeof (float) * (size_t) k);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), ch, k);
            midi.clear(); p->processBlock (view, midi);
            std::memcpy (L + off, view.getReadPointer (0), sizeof (float) * (size_t) k);
            std::memcpy (R + off, view.getReadPointer (p->getTotalNumOutputChannels() > 1 ? 1 : 0), sizeof (float) * (size_t) k);
        }
    }
private:
    std::shared_ptr<Slot> s; int maxBlock; juce::AudioBuffer<float> buf; juce::MidiBuffer midi;
};

class PluginInst : public le::Inst
{
public:
    PluginInst (std::shared_ptr<Slot> sl, int mb) : s (std::move (sl)), maxBlock (std::max (64, mb)) { pend.reserve (512); }
    void noteOn (int pitch, float vel, const le::InstSpec&) override { pend.push_back ({ 1, pitch, vel }); }
    void noteOff (int pitch) override { pend.push_back ({ 0, pitch, 0.0f }); }
    void allOff() override { pend.push_back ({ 2, 0, 0.0f }); }
    void render (float* L, float* R, int n, const le::InstSpec&) override
    {
        if (auto* r = s->rlive.load())
        {
            int nev = 0;
            for (const auto& e : pend)
            {
                if (nev >= le::kShmMidi) break;
                auto& m = evs[(size_t) nev++]; m = {}; m.len = 3; m.offset = 0;
                if (e.kind == 1) { m.d[0] = 0x90; m.d[1] = (uint8_t) std::max (0, std::min (127, e.pitch)); m.d[2] = (uint8_t) std::max (1, std::min (127, (int) std::lround (e.vel * 127.0f))); }
                else if (e.kind == 0) { m.d[0] = 0x80; m.d[1] = (uint8_t) std::max (0, std::min (127, e.pitch)); }
                else { m.d[0] = 0xB0; m.d[1] = 123; }
            }
            pend.clear(); r->render (L, R, n, evs.data(), nev); return;
        }
        std::memset (L, 0, sizeof (float) * (size_t) n); std::memset (R, 0, sizeof (float) * (size_t) n);
        auto* p = s->live.load(); if (p == nullptr) { pend.clear(); return; }
        const int ch = std::max (2, std::max (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()));
        if (buf.getNumChannels() < ch || buf.getNumSamples() < maxBlock) buf.setSize (ch, maxBlock, false, true, true);
        juce::ScopedNoDenormals nd;
        bool first = true;
        for (int off = 0; off < n; off += maxBlock)
        {
            const int k = std::min (maxBlock, n - off);
            buf.clear(); midi.clear();
            if (first)
            {
                for (const auto& e : pend)
                {
                    if (e.kind == 1) midi.addEvent (juce::MidiMessage::noteOn (1, std::max (0, std::min (127, e.pitch)), (juce::uint8) std::max (1, std::min (127, (int) std::lround (e.vel * 127.0f)))), 0);
                    else if (e.kind == 0) midi.addEvent (juce::MidiMessage::noteOff (1, std::max (0, std::min (127, e.pitch))), 0);
                    else midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
                }
                pend.clear(); first = false;
            }
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), ch, k);
            p->processBlock (view, midi);
            std::memcpy (L + off, view.getReadPointer (0), sizeof (float) * (size_t) k);
            std::memcpy (R + off, view.getReadPointer (p->getTotalNumOutputChannels() > 1 ? 1 : 0), sizeof (float) * (size_t) k);
        }
    }
private:
    struct Ev { int kind; int pitch; float vel; };
    std::shared_ptr<Slot> s; int maxBlock; std::vector<Ev> pend; juce::AudioBuffer<float> buf; juce::MidiBuffer midi; std::array<le::ShmMidi, le::kShmMidi> evs {};
};

class PluginManager : public le::PluginHost, private juce::Timer
{
public:
    using Push = std::function<void (const juce::var&)>;
    explicit PluginManager (Push p) : push (std::move (p))
    {
        fm.addDefaultFormats();
        listFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("zaloopstation").getChildFile ("plugins.xml");
        if (auto xml = juce::XmlDocument::parse (listFile)) { juce::KnownPluginList kl; kl.recreateFromXml (*xml); descs = kl.getTypes(); }
        hostExe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (juce::String ("LoopPluginHost") + juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFileExtension());
        sandbox = hostExe.existsAsFile();
        startTimer (500);
    }
    ~PluginManager() override { stopTimer(); closeAll(); }

    // ---- what the renderer asks for (any thread) ----
    std::shared_ptr<le::Fx> effect (const std::string& id, const std::string& key, const std::string& state, double sr, int block) override
    {
        auto s = slotFor (id, key, state, false, sr, block); return s ? std::make_shared<PluginFx> (s, block) : nullptr;
    }
    std::shared_ptr<le::Inst> instrument (const std::string& id, const std::string& key, const std::string& state, double sr, int block) override
    {
        auto s = slotFor (id, key, state, true, sr, block); if (! s) return nullptr;
        auto i = std::make_shared<PluginInst> (s, block); i->prepare (sr); return i;
    }

    // ---- from the page (server thread) ----
    bool sandboxAvailable() const { return hostExe.existsAsFile(); }
    bool sandboxOn() const { return sandbox.load(); }
    void setSandbox (bool on) { sandbox = on && hostExe.existsAsFile(); }   // for the plug-ins that load from now on
    void reload (const std::string& key)   // after a crash: a new host process for the same slot, with the last state it sent
    {
        juce::MessageManager::callAsync ([this, key]
        {
            std::shared_ptr<Slot> s; { std::lock_guard<std::mutex> lk (mtx); auto it = slots.find (key); if (it != slots.end()) s = it->second; }
            if (! s || ! s->remote) return;
            s->rlive.store (nullptr); s->grave.push_back (std::move (s->remote)); s->remote.reset(); while (s->grave.size() > 3) s->grave.erase (s->grave.begin());
            load (s, s->sr, s->blockMax);
        });
    }
    void scan()
    {
        if (scanning.exchange (true)) return;
        sendList(); refreshInventory();
        if (sandbox.load()) { scanInHost(); return; }
        scanLocal();
    }
    // the same scan inside the engine (no plug-in host): used when the host is not there or cannot start
    void scanLocal()
    {
        std::thread ([this]
        {
            juce::KnownPluginList found; juce::StringArray fails;
            if (auto xml = juce::XmlDocument::parse (listFile)) found.recreateFromXml (*xml);
            found.clearBlacklistedFiles();   // plug-ins that failed once are tried again: a scan that went wrong earlier must not hide them for ever
            for (int f = 0; f < fm.getNumFormats(); ++f)
            {
                auto* fmt = fm.getFormat (f);
                juce::PluginDirectoryScanner sc (found, *fmt, locationsFor (fmt), true, listFile.getSiblingFile ("scan-crashed.txt"), false);
                juce::String name;
                while (sc.scanNextFile (true, name)) {}
                for (const auto& ff : sc.getFailedFiles()) fails.addIfNotAlreadyThere (fmt->getName() + ": " + ff);
            }
            { std::lock_guard<std::mutex> lk (mtx); descs = found.getTypes(); failed = fails; }
            listFile.getParentDirectory().createDirectory();
            if (auto xml = found.createXml()) xml->writeTo (listFile);
            scanning = false; sendList();
        }).detach();
    }
    // the scan runs in the plug-in host, so a plug-in that crashes while it is scanned cannot take the engine down: the host is started again and skips the plug-in that crashed
    void scanInHost()
    {
        std::thread ([this]
        {
            auto crash = listFile.getSiblingFile ("scan-crashed.txt"); listFile.getParentDirectory().createDirectory();
            { juce::KnownPluginList kl; if (auto xml = juce::XmlDocument::parse (listFile)) { kl.recreateFromXml (*xml); kl.clearBlacklistedFiles(); if (auto x2 = kl.createXml()) x2->writeTo (listFile); } }
            { std::lock_guard<std::mutex> lk (mtx); diag.clear(); }
            hostFailed = false;
            for (int attempt = 0; attempt < 8; ++attempt)
            {
                juce::ChildProcess c;
                juce::StringArray args { hostExe.getFullPathName(), "--scan", listFile.getFullPathName(), crash.getFullPathName(), listFile.getSiblingFile ("scan-failed.txt").getFullPathName() }; { std::lock_guard<std::mutex> lk (mtx); for (const auto& e : extra) args.add (e); }
                if (! c.start (args, 0)) { note ("the plug-in host could not be started: " + hostExe.getFullPathName()); hostFailed = true; break; }
                // as long as the host keeps adding plug-ins to the list it may take its time (the first scan of every Audio Unit takes minutes); what it has found so far is shown as it goes
                auto lastMod = listFile.getLastModificationTime(); auto lastMove = juce::Time::getMillisecondCounter(); bool finished = false;
                for (;;)
                {
                    if (c.waitForProcessToFinish (3000)) { finished = true; break; }
                    auto mod = listFile.getLastModificationTime();
                    if (mod != lastMod)
                    {
                        lastMod = mod; lastMove = juce::Time::getMillisecondCounter();
                        if (auto xml = juce::XmlDocument::parse (listFile)) { juce::KnownPluginList kl; kl.recreateFromXml (*xml); { std::lock_guard<std::mutex> lk (mtx); descs = kl.getTypes(); } sendList(); }
                    }
                    else if (juce::Time::getMillisecondCounter() - lastMove > 240000) break;   // four minutes without a single new plug-in: the host is stuck
                }
                if (! finished) { c.kill(); note ("the plug-in host got stuck on one plug-in and was stopped"); continue; }
                if (c.getExitCode() == 0) { hostFailed = false; break; }
                note ("the plug-in host ended with code " + juce::String ((int) c.getExitCode()));
            }
            if (auto xml = juce::XmlDocument::parse (listFile)) { juce::KnownPluginList kl; kl.recreateFromXml (*xml); std::lock_guard<std::mutex> lk (mtx); descs = kl.getTypes(); failed.clear(); failed.addLines (listFile.getSiblingFile ("scan-failed.txt").loadFileAsString()); failed.removeEmptyStrings(); }
            if (hostFailed.load()) { note ("scanning inside the engine instead"); scanLocal(); return; }
            scanning = false; sendList();
        }).detach();
    }
    // what lies in the scanned folders, by kind: counted in the background, a few levels deep, without opening plug-in bundles (a folder like /Library/Audio is huge)
    void refreshInventory()
    {
        if (inventoryBusy.exchange (true)) return;
        std::thread ([this]
        {
            juce::StringArray dirs;
            for (int f = 0; f < fm.getNumFormats(); ++f) { auto fs = locationsFor (fm.getFormat (f)); for (int i = 0; i < fs.getNumPaths(); ++i) dirs.addIfNotAlreadyThere (fs[i].getFullPathName()); }
           #if JUCE_MAC
            dirs.addIfNotAlreadyThere ("/Library/Audio/Plug-Ins/Components"); dirs.addIfNotAlreadyThere ("/Library/Audio/Plug-Ins/VST");
            dirs.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/Components").getFullPathName());
            dirs.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST").getFullPathName());
           #endif
            juce::StringArray out;
            for (const auto& d : dirs)
            {
                juce::File dir (d); if (! dir.isDirectory()) continue;
                int c[4] = { 0, 0, 0, 0 }, budget = 4000; countPlugins (dir, 0, c, budget);
                juce::String t = d + ": ";
                t << c[0] << " VST3, " << c[1] << " AU, " << c[2] << " VST2 (not supported)"; if (c[3] > 0) t << ", " << c[3] << " CLAP/AAX (not supported)"; if (budget <= 0) t << " (only part of the folder was counted)";
                out.add (t);
            }
            { std::lock_guard<std::mutex> lk (mtx); inventory = out; }
            inventoryBusy = false; sendList();
        }).detach();
    }
    static void countPlugins (const juce::File& dir, int depth, int* c, int& budget)
    {
        for (const auto& e : juce::RangedDirectoryIterator (dir, false, "*", juce::File::findFilesAndDirectories, juce::File::FollowSymlinks::no))
        {
            if (--budget <= 0) return;
            auto f = e.getFile(); auto x = f.getFileExtension().toLowerCase();
            if (x == ".vst3") ++c[0]; else if (x == ".component") ++c[1]; else if (x == ".vst" || x == ".dll") ++c[2]; else if (x == ".clap" || x == ".aaxplugin") ++c[3];
            else if (e.isDirectory() && depth < 3) countPlugins (f, depth + 1, c, budget);
        }
    }
    void note (const juce::String& t) { std::lock_guard<std::mutex> lk (mtx); diag.add (t); }
    // the folders the user added for the scan (the default VST3 / Audio Unit folders are always scanned)
    void setExtraPaths (const juce::StringArray& p) { { std::lock_guard<std::mutex> lk (mtx); extra = p; } sendList(); refreshInventory(); }
    juce::FileSearchPath locationsFor (juce::AudioPluginFormat* fmt)
    {
        juce::FileSearchPath w (fmt->getDefaultLocationsToSearch());
        std::lock_guard<std::mutex> lk (mtx); for (const auto& e : extra) w.addIfNotAlreadyThere (juce::File (e));
        return w;
    }
    void sendList()
    {
        juce::Array<juce::var> a;
        { std::lock_guard<std::mutex> lk (mtx);
          for (const auto& d : descs) { auto* o = new juce::DynamicObject(); o->setProperty ("id", d.createIdentifierString()); o->setProperty ("name", d.name); o->setProperty ("vendor", d.manufacturerName); o->setProperty ("inst", d.isInstrument); o->setProperty ("fmt", d.pluginFormatName); a.add (juce::var (o)); } }
        auto* o = new juce::DynamicObject(); o->setProperty ("t", "plugins"); o->setProperty ("scanning", scanning.load()); o->setProperty ("list", a);
        juce::Array<juce::var> where, mine, bad;   // where the scan looks: "format: folder", the folders the user added, the files that could not be read
        for (int f = 0; f < fm.getNumFormats(); ++f) { auto* fmt = fm.getFormat (f); auto fs = locationsFor (fmt); if (fs.getNumPaths() == 0) where.add (fmt->getName() + ": every installed plug-in the system lists"); for (int i = 0; i < fs.getNumPaths(); ++i) where.add (fmt->getName() + ": " + fs[i].getFullPathName() + (fs[i].isDirectory() ? "" : "  (missing)")); }
        { std::lock_guard<std::mutex> lk (mtx); for (const auto& e : extra) mine.add (e); for (const auto& e : failed) bad.add (e); }
        juce::Array<juce::var> inv, dg;   // what really lies in those folders, by kind, and what the scan itself had to say
        {
            std::lock_guard<std::mutex> lk (mtx); for (const auto& e : inventory) inv.add (e);
        }
        {
            std::lock_guard<std::mutex> lk (mtx); for (const auto& e : diag) dg.add (e);
            dg.add (juce::String ("scan host: ") + (hostExe.existsAsFile() ? hostExe.getFullPathName() : juce::String ("missing, the scan runs inside the engine")));
        }
        o->setProperty ("where", where); o->setProperty ("mine", mine); o->setProperty ("failed", bad); o->setProperty ("inv", inv); o->setProperty ("diag", dg);
        push (juce::var (o));
    }
    void openEditor (const std::string& key)
    {
        juce::MessageManager::callAsync ([this, key]
        {
            std::shared_ptr<Slot> s; { std::lock_guard<std::mutex> lk (mtx); auto it = slots.find (key); if (it != slots.end()) s = it->second; }
            if (! s) { error (key, "no such plug-in slot"); return; }
            if (s->remote) { if (s->remote->isReady()) s->remote->command (le::CmdOpenEditor); else error (key, s->remote->isDead() ? "the plug-in crashed: reload it" : "the plug-in is not loaded yet"); return; }
            auto* p = s->live.load(); if (p == nullptr) { error (key, "the plug-in is not loaded yet"); return; }
            if (s->window) { s->window->toFront (true); return; }
            if (! p->hasEditor()) { error (key, "this plug-in has no window"); return; }
            juce::Process::makeForegroundProcess();
            auto* ed = p->createEditorIfNeeded(); if (ed == nullptr) { error (key, "the plug-in window could not be made"); return; }
            s->window = std::make_unique<Win> (*this, key, p->getName(), ed);
        });
    }

private:
    struct Win : juce::DocumentWindow
    {
        Win (PluginManager& m, std::string k, const juce::String& title, juce::AudioProcessorEditor* ed)
            : juce::DocumentWindow (title, juce::Colours::black, juce::DocumentWindow::closeButton), mgr (m), key (std::move (k))
        {
            setUsingNativeTitleBar (true); setContentOwned (ed, true); setResizable (ed->isResizable(), false); centreWithSize (getWidth(), getHeight()); setVisible (true);
        }
        void closeButtonPressed() override { juce::MessageManager::callAsync ([m = &mgr, k = key] { m->closeEditor (k); }); }
        PluginManager& mgr; std::string key;
    };

    std::shared_ptr<Slot> slotFor (const std::string& id, const std::string& key, const std::string& state, bool inst, double sr, int block)
    {
        if (id.empty()) return nullptr;
        std::shared_ptr<Slot> s;
        {
            std::lock_guard<std::mutex> lk (mtx);
            auto it = slots.find (key);
            if (it != slots.end() && it->second->id == id && it->second->isInst == inst) return it->second;
            s = makeSlot(); s->id = id; s->key = key; s->state = state; s->isInst = inst; s->sr = sr; s->blockMax = block; slots[key] = s;
        }
        juce::MessageManager::callAsync ([this, s, sr, block] { load (s, sr, block); });
        return s;
    }
    void load (std::shared_ptr<Slot> s, double sr, int block)
    {
        juce::PluginDescription d; bool found = false;
        { std::lock_guard<std::mutex> lk (mtx); for (const auto& x : descs) if (x.createIdentifierString().toStdString() == s->id) { d = x; found = true; break; } }
        if (! found) { error (s->key, "this plug-in is not in the scanned list (scan again)"); return; }
        if (sandbox.load()) { loadRemote (s, d, sr, block); return; }
        fm.createPluginInstanceAsync (d, sr, block, [this, s, sr, block] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err)
        {
            if (p == nullptr) { error (s->key, err.isNotEmpty() ? err.toStdString() : std::string ("the plug-in did not load")); return; }
            configureInstance (*p, s->isInst, sr, block, s->state);
            s->name = p->getName().toStdString(); s->latency = p->getLatencySamples();
            s->owner = std::move (p); s->live.store (s->owner.get());
            auto* o = new juce::DynamicObject(); o->setProperty ("t", "plugloaded"); o->setProperty ("key", juce::String (s->key)); o->setProperty ("name", juce::String (s->name)); o->setProperty ("latency", s->latency.load()); push (juce::var (o));
        });
    }
    void loadRemote (std::shared_ptr<Slot> s, const juce::PluginDescription& d, double sr, int block)
    {
        const int g = ++s->gen; const std::weak_ptr<Slot> w = s; const std::string key = s->key; Push pu = push;
        auto send = [pu] (const char* t, const std::string& key2, const char* field, const juce::var& v) { auto* o = new juce::DynamicObject(); o->setProperty ("t", t); o->setProperty ("key", juce::String (key2)); if (field != nullptr) o->setProperty (field, v); pu (juce::var (o)); };
        RemoteProc::Events ev;
        ev.loaded = [=] (int lat, const std::string& name)
        {
            juce::MessageManager::callAsync ([=]
            {
                auto sl = w.lock(); if (! sl || sl->gen.load() != g || ! sl->remote) return;
                sl->name = name; sl->latency = lat; sl->rlive.store (sl->remote.get());
                auto* o = new juce::DynamicObject(); o->setProperty ("t", "plugloaded"); o->setProperty ("key", juce::String (key)); o->setProperty ("name", juce::String (name)); o->setProperty ("latency", lat); o->setProperty ("isolated", true); pu (juce::var (o));
            });
        };
        ev.error = [=] (const std::string& text) { juce::MessageManager::callAsync ([=] { auto sl = w.lock(); if (sl && sl->gen.load() == g) send ("plugerror", key, "error", juce::String (text)); }); };
        ev.state = [=] (const std::string& b64) { juce::MessageManager::callAsync ([=] { auto sl = w.lock(); if (! sl || sl->gen.load() != g) return; sl->state = b64; sl->lastState = b64; send ("plugstate", key, "state", juce::String (b64)); }); };
        ev.crashed = [=] { juce::MessageManager::callAsync ([=] { auto sl = w.lock(); if (! sl || sl->gen.load() != g) return; sl->rlive.store (nullptr); send ("plugcrash", key, nullptr, juce::var()); }); };
        auto r = std::make_shared<RemoteProc> (std::move (ev)); std::string err;
        if (! r->start (hostExe, d, s->state, sr, block, s->isInst, err)) { error (s->key, err); return; }
        s->remote = r;
    }
    void error (const std::string& key, const std::string& msg)
    {
        auto* o = new juce::DynamicObject(); o->setProperty ("t", "plugerror"); o->setProperty ("key", juce::String (key)); o->setProperty ("error", juce::String (msg)); push (juce::var (o));
    }
    void pushState (Slot& s)
    {
        auto* p = s.live.load(); if (p == nullptr) return;
        juce::MemoryBlock mb; p->getStateInformation (mb);
        const std::string st = mb.toBase64Encoding().toStdString();
        if (! s.baseline) { s.baseline = true; s.lastState = st; return; }
        if (st == s.lastState) return;
        s.lastState = st;
        auto* o = new juce::DynamicObject(); o->setProperty ("t", "plugstate"); o->setProperty ("key", juce::String (s.key)); o->setProperty ("state", juce::String (st)); push (juce::var (o));
    }
    void closeEditor (const std::string& key)
    {
        std::shared_ptr<Slot> s; { std::lock_guard<std::mutex> lk (mtx); auto it = slots.find (key); if (it != slots.end()) s = it->second; }
        if (! s) return;
        if (s->remote) { s->remote->command (le::CmdCloseEditor); return; }
        s->window.reset(); s->baseline = true; pushState (*s);
    }
    void closeAll()
    {
        std::vector<std::shared_ptr<Slot>> all; { std::lock_guard<std::mutex> lk (mtx); for (auto& kv : slots) all.push_back (kv.second); slots.clear(); }
        for (auto& s : all) { s->window.reset(); s->rlive.store (nullptr); if (s->remote) s->remote->stop(); for (auto& g : s->grave) g->stop(); }
    }
    void timerCallback() override   // the host processes see that the engine is alive; while an in-process plug-in window is open its state goes to the page now and then
    {
        { std::lock_guard<std::mutex> lk (mtx); for (auto& kv : slots) { if (kv.second->remote) kv.second->remote->beat(); } }
        {   // a plug-in that takes long to start: say so once, with the step the host is at
            std::vector<std::pair<std::string, std::string>> slow;
            { std::lock_guard<std::mutex> lk (mtx); for (auto& kv : slots) { auto* r = kv.second->remote.get(); if (r != nullptr && ! r->isReady() && ! r->isDead() && ! r->warned && r->ageSeconds() > 30.0) { r->warned = true; slow.emplace_back (kv.first, r->lastStep()); } } }
            for (auto& sw : slow) error (sw.first, "still loading after 30 s, the plug-in host is at: " + sw.second + " (a big plug-in such as Kontakt can take a minute; if it stays there the plug-in is stuck)");
        }
        if (++tick % 3 != 0) return;
        std::vector<std::shared_ptr<Slot>> open; { std::lock_guard<std::mutex> lk (mtx); for (auto& kv : slots) if (kv.second->window) open.push_back (kv.second); }
        for (auto& s : open) pushState (*s);
    }

    Push push; juce::AudioPluginFormatManager fm; juce::File listFile; juce::StringArray extra, failed;
    std::mutex mtx; juce::Array<juce::PluginDescription> descs; juce::StringArray diag, inventory; std::atomic<bool> hostFailed { false }, inventoryBusy { false }; std::map<std::string, std::shared_ptr<Slot>> slots; std::atomic<bool> scanning { false }; std::atomic<bool> sandbox { false }; juce::File hostExe; int tick = 0;
};
}
