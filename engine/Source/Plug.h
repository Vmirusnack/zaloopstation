// Plug-ins from other makers (VST3). The engine core does not know how to load one: the platform layer (Main.cpp, JUCE) fills in a PluginHost,
// and the renderer asks it for the effect or instrument of a slot. The host keeps one instance per key, so a plug-in keeps its state while the project changes.
#pragma once
#include <memory>
#include <string>
#include "Fx.h"
#include "Inst.h"

namespace le
{
struct PluginHost
{
    virtual ~PluginHost() = default;
    // id: the plug-in's identifier from the scan; key: the slot ("f1_12_0" = track 12, insert 0; "i12" = the instrument of track 12); state: the saved state (base64) the page keeps
    virtual std::shared_ptr<Fx> effect (const std::string& id, const std::string& key, const std::string& state, double sampleRate, int maxBlock) = 0;
    virtual std::shared_ptr<Inst> instrument (const std::string& id, const std::string& key, const std::string& state, double sampleRate, int maxBlock) = 0;
};
// what a plug-in instrument slot plays while its plug-in is not there (no host, or it did not load): nothing
class SilentInst : public Inst
{
public:
    void noteOn (int, float, const InstSpec&) override {}
    void noteOff (int) override {}
    void allOff() override {}
    void render (float* L, float* R, int n, const InstSpec&) override { std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f); }
};
inline PluginHost*& pluginHost() { static PluginHost* h = nullptr; return h; }
}
