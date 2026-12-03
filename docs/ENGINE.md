# Loop Engine: native audio engine for zaloopstation

Goal: the sound quality and stability of a desktop DAW (Logic Pro, Bitwig) under the existing zaloopstation interface.
The Web Audio engine inside the HTML app stays as the fallback for the browser / artifact.

## Architecture

```
 UI (HTML in Electron, phone app, browser)
      |  JSON lines over local TCP (127.0.0.1:47821)   [commands down, position + meters up]
 LoopEngine  (own process, owns the sound card, audio thread never waits on anything)
      |  shared memory + IPC                              [stage 5]
 plugin host processes (one per third-party VST3, like Bitwig: a crashing plugin does not take the engine down)
```

* Audio thread: no locks, no allocation, double-precision summing, per-sample smoothed faders, constant-power pan (-3 dB centre, Logic default), sample-accurate note timing, output independent of the buffer size.
* The same C++ code (`engine/Source/Core.h`, `synth/Source/Dsp.h`) is used by the engine, the VST3 plugins and the tests.

## Stages

1. **Core (done in this repo)**: transport, loop, instrument tracks (Cosmix), mixer, live notes, TCP protocol, offline render and tests.
2. **Connect the UI**: Electron starts LoopEngine and sends the project; the arrange view, piano roll, mixer meters and transport show engine data. The Web Audio engine is used when no LoopEngine is running.
3. **Audio**: audio tracks and samples (sample-accurate clips, fades, time stretch), recording, sends and buses, plugin delay compensation, export.
4. **Built-in effects in C++**: EQ, compressor, OTT, reverb, delay, distortion, Key Harmonizer (already in C++), autotune.
5. **Third-party plugins**: VST3 hosting in the engine first, then in separate processes (Bitwig-style isolation with crash recovery).
6. **Automation and Android**: automation lanes in the engine; the same core as a native library on Android (built-in instruments and effects only; Android cannot host VST3).

## Protocol (one JSON object per line)

Commands to the engine: `hello`, `project`, `play`, `stop`, `seek {beats}`, `panic`, `note {track,pitch,vel,on}`, `devices`, `setDevice {name,buffer}`.

`project` carries `{bpm, master, loop:{on,start,end}, tracks:[{id,name,gain,pan,mute,solo,synth:{<Cosmix parameter id>:value},clips:[{start,len,notes:[[pitch,start,len,vel]]}]}]}`; times are in beats.

From the engine: `hello` (device, sample rate, buffer, output latency), and `state` about 30 times a second: `{playing, pos (beats), master:[l,r], tracks:[peak]}`.

Run: `LoopEngine --port 47821 --buffer 256`.

## Status (stage 3 work)

* Mixer in the engine: inserts per track and bus, sends to buses (post-fader), bus fader and pan, master fader then master inserts (`engine/Source/Core.h`).
* Built-in effects in C++ (`engine/Source/Fx.h`, tests in `engine/test/fx_test.cpp`): Channel EQ, Compressor, Echo, Limiter (look-ahead, hard ceiling), Filter, Reverb, Chorus, Phaser, Tremolo, Distortion.
* Not in C++ yet (the engine skips them and tells the page): Pro EQ, OTT, tuner, Key Harmonizer, ladder filter, compressor styles other than "clean", side-chain.
* Plugin delay compensation is not done: the limiter's look-ahead (1.5 ms) is not compensated yet.

Protocol additions: `project` now also carries `buses:[{id,name,gain,pan,mute,fx}]`, `masterFx:[...]`, and per track `fx:[{type,on,p:{...}}]`, `sends:{busId:level}`. The engine answers `{t:"unsupported",effects:[...]}` when a project uses effects it does not have.

* Instruments in C++ (`engine/Source/Inst.h`, tests in `engine/test/inst_test.cpp`): Kick Designer (synth kick, not the sample pack yet), Drum Kit (standard and hard dance), Hard Synth (unison, FM, vibrato, dive, filter envelope, sub) with the oversampled drive/clip shaper. Track JSON: `inst:{type:"kick"|"drums"|"hard",p:{...}}`.
* The page sends drums, synth kicks, Hard Synth and Cosmix tracks to the engine when it runs inside the desktop app (Appearance > Native engine, on by default). Export still renders in the page. Not native yet: Acid, Bass/Pad/Keys/Synth, Wavetable Synth, Kick Builder, Kick sample pack, FX Riser, Slicer, audio tracks. They keep playing in the page, so a project mixes both engines until those are ported.

## Cosmix (the synth)
The synth is called **Cosmix** (VST3 `Cosmix.vst3`, track type "Cosmix (native)"). Besides two wavetable oscillators it has per-oscillator warp (Sync, Bend +/-, Mirror, Quantize; ids `a_warpm`, `a_warp`, `b_warpm`, `b_warp`), FM from B to A (`fm`), a second filter in series (`f2type`, `f2cut`, `f2res`), four macros (`mac1`..`mac4`) and a third envelope (`e3a`, `e3d`, `e3s`, `e3r`). Macros and Envelope 3 are modulation sources; warp, FM and Cutoff 2 are modulation destinations.
