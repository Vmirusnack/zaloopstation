// Plug-ins from other makers (VST3) for the desktop engine, on top of JUCE. The renderer asks this class (through le::PluginHost) for the effect or instrument of a slot;
// the plug-in itself is created on the message thread, so until it is there the slot passes the sound through (effect) or is silent (instrument).
#pragma once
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
};

inline std::shared_ptr<Slot> makeSlot() { return std::shared_ptr<Slot> (new Slot, [] (Slot* s) { juce::MessageManager::callAsync ([s] { s->live.store (nullptr); delete s; }); }); }

class PluginFx : public le::Fx
{
public:
    PluginFx (std::shared_ptr<Slot> sl, int mb) : s (std::move (sl)), maxBlock (std::max (64, mb)) {}
    int latency() const override { return s->latency.load(); }
    void process (float* L, float* R, int n, const le::FxSpec&) override
    {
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
    std::shared_ptr<Slot> s; int maxBlock; std::vector<Ev> pend; juce::AudioBuffer<float> buf; juce::MidiBuffer midi;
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
        startTimer (1500);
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
    void scan()
    {
        if (scanning.exchange (true)) return;
        sendList();
        std::thread ([this]
        {
            juce::KnownPluginList found;
            for (int f = 0; f < fm.getNumFormats(); ++f)
            {
                auto* fmt = fm.getFormat (f);
                juce::PluginDirectoryScanner sc (found, *fmt, fmt->getDefaultLocationsToSearch(), true, listFile.getSiblingFile ("scan-crashed.txt"), false);
                juce::String name;
                while (sc.scanNextFile (true, name)) {}
            }
            { std::lock_guard<std::mutex> lk (mtx); descs = found.getTypes(); }
            listFile.getParentDirectory().createDirectory();
            if (auto xml = found.createXml()) xml->writeTo (listFile);
            scanning = false; sendList();
        }).detach();
    }
    void sendList()
    {
        juce::Array<juce::var> a;
        { std::lock_guard<std::mutex> lk (mtx);
          for (const auto& d : descs) { auto* o = new juce::DynamicObject(); o->setProperty ("id", d.createIdentifierString()); o->setProperty ("name", d.name); o->setProperty ("vendor", d.manufacturerName); o->setProperty ("inst", d.isInstrument); o->setProperty ("fmt", d.pluginFormatName); a.add (juce::var (o)); } }
        auto* o = new juce::DynamicObject(); o->setProperty ("t", "plugins"); o->setProperty ("scanning", scanning.load()); o->setProperty ("list", a); push (juce::var (o));
    }
    void openEditor (const std::string& key)
    {
        juce::MessageManager::callAsync ([this, key]
        {
            std::shared_ptr<Slot> s; { std::lock_guard<std::mutex> lk (mtx); auto it = slots.find (key); if (it != slots.end()) s = it->second; }
            if (! s) { error (key, "no such plug-in slot"); return; }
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
            s = makeSlot(); s->id = id; s->key = key; s->state = state; s->isInst = inst; slots[key] = s;
        }
        juce::MessageManager::callAsync ([this, s, sr, block] { load (s, sr, block); });
        return s;
    }
    void load (std::shared_ptr<Slot> s, double sr, int block)
    {
        juce::PluginDescription d; bool found = false;
        { std::lock_guard<std::mutex> lk (mtx); for (const auto& x : descs) if (x.createIdentifierString().toStdString() == s->id) { d = x; found = true; break; } }
        if (! found) { error (s->key, "this plug-in is not in the scanned list (scan again)"); return; }
        fm.createPluginInstanceAsync (d, sr, block, [this, s, sr, block] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err)
        {
            if (p == nullptr) { error (s->key, err.isNotEmpty() ? err.toStdString() : std::string ("the plug-in did not load")); return; }
            auto lay = p->getBusesLayout();
            if (! lay.inputBuses.isEmpty()) lay.inputBuses.getReference (0) = s->isInst ? juce::AudioChannelSet::disabled() : juce::AudioChannelSet::stereo();
            if (! lay.outputBuses.isEmpty()) lay.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            if (p->checkBusesLayoutSupported (lay)) p->setBusesLayout (lay);
            p->setRateAndBufferSizeDetails (sr, block);
            p->prepareToPlay (sr, block);
            if (! s->state.empty()) { juce::MemoryBlock mb; if (mb.fromBase64Encoding (s->state)) p->setStateInformation (mb.getData(), (int) mb.getSize()); }
            s->name = p->getName().toStdString(); s->latency = p->getLatencySamples();
            s->owner = std::move (p); s->live.store (s->owner.get());
            auto* o = new juce::DynamicObject(); o->setProperty ("t", "plugloaded"); o->setProperty ("key", juce::String (s->key)); o->setProperty ("name", juce::String (s->name)); o->setProperty ("latency", s->latency.load()); push (juce::var (o));
        });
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
        s->window.reset(); s->baseline = true; pushState (*s);
    }
    void closeAll()
    {
        std::vector<std::shared_ptr<Slot>> all; { std::lock_guard<std::mutex> lk (mtx); for (auto& kv : slots) all.push_back (kv.second); slots.clear(); }
        for (auto& s : all) s->window.reset();
    }
    void timerCallback() override   // while a plug-in window is open its state is sent to the page now and then, so the project keeps what you changed
    {
        std::vector<std::shared_ptr<Slot>> open; { std::lock_guard<std::mutex> lk (mtx); for (auto& kv : slots) if (kv.second->window) open.push_back (kv.second); }
        for (auto& s : open) pushState (*s);
    }

    Push push; juce::AudioPluginFormatManager fm; juce::File listFile;
    std::mutex mtx; juce::Array<juce::PluginDescription> descs; std::map<std::string, std::shared_ptr<Slot>> slots; std::atomic<bool> scanning { false };
};
}
