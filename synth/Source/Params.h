#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
struct Def { const char* id; const char* name; const char* group; };

inline const juce::StringArray& tableNames() { static const juce::StringArray n { "Saw - Square", "Sine - Saw", "Zaag Formant", "Digital", "User 1", "User 2", "User 3", "User 4" }; return n; }
inline const juce::StringArray& lfoShapes()  { static const juce::StringArray n { "Sine", "Triangle", "Saw", "Square", "Sample & hold", "Custom" }; return n; }
inline const juce::StringArray& lfoDivs()    { static const juce::StringArray n { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32" }; return n; }
inline const juce::StringArray& modSources() { static const juce::StringArray n { "-", "LFO 1", "LFO 2", "LFO 3", "Filter env", "Amp env", "Velocity", "Key", "Mod wheel", "Random", "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Envelope 3" }; return n; }
inline const juce::StringArray& modDests()   { static const juce::StringArray n { "-", "A position", "B position", "A pitch", "B pitch", "Pitch (all)", "Cutoff", "Resonance", "A level", "B level", "Sub level", "A warp", "B warp", "FM amount", "Cutoff 2", "C position", "C pitch", "C level", "C warp", "Noise level" }; return n; }
inline const juce::StringArray& warpModes()  { static const juce::StringArray n { "Off", "Sync", "Bend +", "Bend -", "Mirror", "Quantize" }; return n; }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using APF = juce::AudioParameterFloat;
    using API = juce::AudioParameterInt;
    using APC = juce::AudioParameterChoice;
    using APB = juce::AudioParameterBool;
    using PID = juce::ParameterID;
    using NR = juce::NormalisableRange<float>;

    juce::AudioProcessorValueTreeState::ParameterLayout l;
    const juce::StringArray tables = tableNames();

    auto osc = [&] (const juce::String& p, const juce::String& n, float level)
    {
        l.add (std::make_unique<APC> (PID { p + "_table", 1 }, n + " Table", tables, 0));
        l.add (std::make_unique<APF> (PID { p + "_pos", 1 }, n + " Position", NR (0.f, 1.f), 0.f));
        l.add (std::make_unique<API> (PID { p + "_oct", 1 }, n + " Octave", -3, 3, 0));
        l.add (std::make_unique<APF> (PID { p + "_fine", 1 }, n + " Fine", NR (-100.f, 100.f, 0.01f), 0.f));
        l.add (std::make_unique<APF> (PID { p + "_level", 1 }, n + " Level", NR (0.f, 1.f), level));
        l.add (std::make_unique<API> (PID { p + "_uni", 1 }, n + " Unison", 1, 7, 1));
        l.add (std::make_unique<APF> (PID { p + "_det", 1 }, n + " Detune", NR (0.f, 1.f), 0.25f));
        l.add (std::make_unique<APF> (PID { p + "_spread", 1 }, n + " Spread", NR (0.f, 1.f), 0.6f));
        l.add (std::make_unique<APC> (PID { p + "_warpm", 1 }, n + " Warp mode", warpModes(), 0));
        l.add (std::make_unique<APF> (PID { p + "_warp", 1 }, n + " Warp", NR (0.f, 1.f), 0.f));
    };
    osc ("a", "A", 1.0f);
    osc ("b", "B", 0.0f);
    osc ("c", "C", 0.0f);

    l.add (std::make_unique<APF> (PID { "fm", 1 }, "FM B to A", NR (0.f, 1.f), 0.f));
    l.add (std::make_unique<APF> (PID { "sub", 1 }, "Sub", NR (0.f, 1.f), 0.f));
    l.add (std::make_unique<APC> (PID { "subshape", 1 }, "Sub shape", juce::StringArray { "Sine", "Triangle", "Saw", "Square" }, 0));
    l.add (std::make_unique<APC> (PID { "suboct", 1 }, "Sub octave", juce::StringArray { "-1", "-2" }, 0));
    l.add (std::make_unique<APF> (PID { "noise", 1 }, "Noise", NR (0.f, 1.f), 0.f));
    l.add (std::make_unique<APC> (PID { "ntype", 1 }, "Noise type", juce::StringArray { "White", "Pink", "Brown" }, 0));
    l.add (std::make_unique<APF> (PID { "ntone", 1 }, "Noise tone", NR (40.f, 20000.f, 0.f, 0.3f), 20000.f));
    l.add (std::make_unique<APF> (PID { "nwidth", 1 }, "Noise width", NR (0.f, 1.f), 1.f));
    l.add (std::make_unique<APF> (PID { "rnd", 1 }, "Random phase", NR (0.f, 1.f), 0.f));

    l.add (std::make_unique<APC> (PID { "ftype", 1 }, "Filter type", juce::StringArray { "Ladder 24", "Ladder 12", "Band", "High" }, 0));
    l.add (std::make_unique<APF> (PID { "cut", 1 }, "Cutoff", NR (20.f, 20000.f, 0.f, 0.3f), 20000.f));
    l.add (std::make_unique<APF> (PID { "res", 1 }, "Resonance", NR (0.f, 1.f), 0.f));
    l.add (std::make_unique<APF> (PID { "fdrive", 1 }, "Filter drive", NR (1.f, 4.f), 1.f));
    l.add (std::make_unique<APF> (PID { "fenv", 1 }, "Filter env amount", NR (-1.f, 1.f), 0.f));
    l.add (std::make_unique<APF> (PID { "fkey", 1 }, "Key tracking", NR (0.f, 1.f), 0.f));

    l.add (std::make_unique<APC> (PID { "f2type", 1 }, "Filter 2 type", juce::StringArray { "Off", "Ladder 24", "Ladder 12", "Band", "High" }, 0));
    l.add (std::make_unique<APF> (PID { "f2cut", 1 }, "Filter 2 cutoff", NR (20.f, 20000.f, 0.f, 0.3f), 2000.f));
    l.add (std::make_unique<APF> (PID { "f2res", 1 }, "Filter 2 resonance", NR (0.f, 1.f), 0.f));

    auto time = [&] (const char* id, const char* nm, float def)
    {
        l.add (std::make_unique<APF> (PID { id, 1 }, nm, NR (0.001f, 10.f, 0.f, 0.3f), def));
    };
    time ("fa", "Filter attack", 0.005f); time ("fd", "Filter decay", 0.3f);
    l.add (std::make_unique<APF> (PID { "fs", 1 }, "Filter sustain", NR (0.f, 1.f), 0.5f));
    time ("fr", "Filter release", 0.2f);
    time ("aa", "Amp attack", 0.003f); time ("ad", "Amp decay", 0.3f);
    l.add (std::make_unique<APF> (PID { "as", 1 }, "Amp sustain", NR (0.f, 1.f), 0.8f));
    time ("ar", "Amp release", 0.15f);
    time ("e3a", "Env 3 attack", 0.005f); time ("e3d", "Env 3 decay", 0.4f);
    l.add (std::make_unique<APF> (PID { "e3s", 1 }, "Env 3 sustain", NR (0.f, 1.f), 0.f));
    time ("e3r", "Env 3 release", 0.3f);
    for (int i = 1; i <= 4; ++i)
        l.add (std::make_unique<APF> (PID { "mac" + juce::String (i), 1 }, "Macro " + juce::String (i), NR (0.f, 1.f), 0.f));

    l.add (std::make_unique<APF> (PID { "poslenv", 1 }, "Position by filter env", NR (-1.f, 1.f), 0.f));
    l.add (std::make_unique<APB> (PID { "mono", 1 }, "Mono", false));
    l.add (std::make_unique<APF> (PID { "glide", 1 }, "Glide", NR (0.f, 2.f, 0.f, 0.4f), 0.f));
    l.add (std::make_unique<API> (PID { "bend", 1 }, "Bend range", 0, 24, 2));
    l.add (std::make_unique<APF> (PID { "vel", 1 }, "Velocity sensitivity", NR (0.f, 1.f), 0.6f));

    {
        juce::StringArray names; for (int t = 0; t < ls::kRackTypes; ++t) names.add (ls::rackDef (t).name);
        for (int i = 1; i <= ls::kRackSlots; ++i)
        {
            const juce::String pre = "fx" + juce::String (i) + "_";
            l.add (std::make_unique<APC> (PID { pre + "type", 1 }, "FX " + juce::String (i) + " type", names, 0));
            for (int k = 1; k <= 4; ++k) l.add (std::make_unique<APF> (PID { pre + "p" + juce::String (k), 1 }, "FX " + juce::String (i) + " knob " + juce::String (k), NR (0.f, 1.f), 0.5f));
        }
    }
    l.add (std::make_unique<APC> (PID { "dtype", 1 }, "Distortion type", juce::StringArray { "Soft", "Hard", "Fold" }, 0));
    l.add (std::make_unique<APF> (PID { "dist", 1 }, "Distortion", NR (0.f, 1.f), 0.f));
    l.add (std::make_unique<APF> (PID { "master", 1 }, "Master", NR (0.f, 1.f), 0.7f));

    for (int i = 1; i <= 3; ++i)
    {
        const juce::String p = "l" + juce::String (i) + "_", n = "LFO " + juce::String (i) + " ";
        l.add (std::make_unique<APC> (PID { p + "shape", 1 }, n + "shape", lfoShapes(), 0));
        l.add (std::make_unique<APF> (PID { p + "rate", 1 }, n + "rate", NR (0.02f, 40.f, 0.f, 0.35f), 2.f));
        l.add (std::make_unique<APB> (PID { p + "sync", 1 }, n + "tempo sync", false));
        l.add (std::make_unique<APC> (PID { p + "div", 1 }, n + "division", lfoDivs(), 4));
        for (int k = 1; k <= ls::kLfoPts; ++k)
            l.add (std::make_unique<APF> (PID { p + "s" + juce::String (k), 1 }, n + "point " + juce::String (k), NR (-1.f, 1.f), (float) std::sin (2.0 * 3.14159265358979 * (k - 1) / ls::kLfoPts)));
    }
    for (int i = 1; i <= 8; ++i)
    {
        const juce::String p = "m" + juce::String (i) + "_", n = "Mod " + juce::String (i) + " ";
        l.add (std::make_unique<APC> (PID { p + "src", 1 }, n + "source", modSources(), 0));
        l.add (std::make_unique<APC> (PID { p + "dst", 1 }, n + "destination", modDests(), 0));
        l.add (std::make_unique<APF> (PID { p + "amt", 1 }, n + "amount", NR (-1.f, 1.f), 0.f));
    }
    return l;
}
}
