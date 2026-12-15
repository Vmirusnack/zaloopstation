// What both the engine (plug-ins inside it) and the plug-in host process (plug-ins outside it) do to a freshly made plug-in instance.
#pragma once
#include <string>
#include <juce_audio_processors/juce_audio_processors.h>

namespace lej
{
// stereo in and out (an instrument has no input), the rate and the block size, and the state the page saved (base64, may be empty)
inline void configureInstance (juce::AudioPluginInstance& p, bool isInst, double sr, int block, const std::string& stateB64)
{
    auto lay = p.getBusesLayout();
    if (! lay.inputBuses.isEmpty()) lay.inputBuses.getReference (0) = isInst ? juce::AudioChannelSet::disabled() : juce::AudioChannelSet::stereo();
    if (! lay.outputBuses.isEmpty()) lay.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    if (p.checkBusesLayoutSupported (lay)) p.setBusesLayout (lay);
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
    if (! stateB64.empty()) { juce::MemoryBlock mb; if (mb.fromBase64Encoding (stateB64)) p.setStateInformation (mb.getData(), (int) mb.getSize()); }
}
inline std::string stateOf (juce::AudioPluginInstance& p) { juce::MemoryBlock mb; p.getStateInformation (mb); return mb.toBase64Encoding().toStdString(); }
}
