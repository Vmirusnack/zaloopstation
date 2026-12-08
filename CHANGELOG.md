# Changelog

## 1.2.11 (2026-12-08)

### Key Harmonizer
- **New "Notes from" choice: the effect can now tune itself to notes.** Three modes:
  - **Key & notes** (as before): the Key and Scale, or the notes you click on the piano (your own fixed notes).
  - **Follow track**: pick a track and the sound is pulled to the notes that track plays at that moment (the last notes stay while it is silent). Works live and in exports and bounces. Put it on the Rainbow lead and follow the lead itself, or follow a chord track.
  - **Listen**: the effect hears the sound and finds which position of the chosen Scale fits it best, then uses that key. **Listen time** sets how long it remembers (1 to 20 s); a new key has to be clearly better to take over.
- The display and the piano show the notes the effect is using right now.
- A track whose Key Harmonizer follows or listens is played by the page; the native engine still has Key & notes.

## 1.2.10 (2026-12-08)

### Sound engine
- **The Wavetable synth's own effect rack plays in the native engine** (desktop and Android). Its eight slots (Distortion, Chorus, Flanger, Phaser, Delay, Reverb, EQ, Filter), each with its own LFO (sine, triangle, saw, square; free or tempo-synced), run in the engine right after the voices, so a Wavetable track with effects no longer has to stay in the page. Each effect was compared with the page's own Web Audio nodes in Chromium: EQ, Filter, Delay (also ping-pong and its feedback loop timing), Reverb, Phaser and Flanger match to better than -45 dB, Chorus and Distortion to about -30 dB; the saw and square LFO shapes follow Chromium's band-limited oscillators.
- **A track whose rack has an active Compressor slot still plays in the page** (the page's compressor is a Web Audio node with no exact twin yet). On an older engine any active slot keeps the track in the page, as before.
- The convolution reverb code is shared between Rumble and the rack's Reverb.

## 1.2.9 (2026-12-07)

### Page freezes
- **Tracks the native engine plays no longer build their inserts in the page.** Opening a project or pressing Play used to set up every reverb convolver and compressor worklet in the page as well as in the engine, which froze the page for several hundred milliseconds on a phone. Now those inserts are built only if the page has to play the track itself (engine off, an older engine, a track the engine cannot take); that happens by itself.
- **The insert chains that remain are rebuilt one at a time**, a few milliseconds per turn, instead of all at once.
- **Reverbs share their impulse response** (one noise tail per length), so a project with several reverbs does not generate one for each.

## 1.2.8 (2026-12-07)

### Sound engine
- **Automation plays in the native engine** (desktop and Android). Fader, pan and plug-in knob curves (Key Harmonizer, OTT) are sent to the engine with the track and followed while the song plays, so an automated track no longer has to stay in the page. A curve being recorded (Touch, Latch, Write) stays with the live fader. The song is not re-sent to the engine each time the fader moves along its curve.
- **Kick Builder plays in the native engine.** The page renders the kick for each note's pitch class once and sends it; the engine plays it with the choke and volume as the page does. A key played live sends its kick first.
- **Acid synth (a Wavetable track with the Acid 303 sound)** was already native with the Wavetable synth in 1.2.2.

## 1.2.7 (2026-12-06)

### Sound engine
- **Kicks from the sample pack (the Zaag kicks) play in the native engine** (desktop and Android). This is the kick used by the Rumble Techno, Rawphoric and the other hard dance templates, so those projects no longer keep their main kick in the page. The page sends each decoded sample to the engine once; the engine plays it pitched from the sample's key, with the length limit, the fade at the end, the choke by the next hit and the drive/clip stage, as the page does.
- A pack kick whose sample is not decoded yet still plays in the page.

## 1.2.6 (2026-12-06)

### Sound engine
- **Key Harmonizer runs in the native engine** (desktop and Android). It is a port of the page's phase-vocoder worklet and matches it sample for sample (both Fast and High quality, custom scales included).
- **Plug-in delay compensation in the engine.** Inserts with latency (Key Harmonizer 21 or 43 ms, the limiter's look-ahead, Harmonic Distortion) no longer shift their track against the others: every native track is delayed to line up with the slowest, and the engine also lines up with the latency of inserts that run in the page.

## 1.2.5 (2026-12-06)

### Fixes
- **Automation is no longer lost in the native engine.** A track with automation lanes (volume, pan, plug-in knobs), a track sent to a bus whose lanes are automated, or any automation on the master now stays in the page, which plays the automation. The native engine has no automation yet, so before this such tracks played flat.

## 1.2.4 (2026-12-06)

### Sound engine
- **Pro EQ runs in the native engine**: up to 8 bands (bell, low/high shelf, notch, low/high cut at 12, 24 and 48 dB per octave) and the output gain. The filters match the page's own EQ sample for sample (checked against Chromium's biquads to better than -83 dB).
- Low-pass and high-pass filters now use Web Audio's exact resonance mapping (Q in dB), measured against Chromium. This slightly corrects the filter resonance of the native Synth, Bass, Pad, Keys, FX and Rumble so they sound closer to the page.

## 1.2.3 (2026-12-06)

### Sound engine
- **The Rumble insert now runs in the native engine** (desktop and Android): noise-reverb convolution (zero-latency head plus FFT partitions, so a 4 s decay stays cheap), low cut, tuned resonance, low-pass, saturation and the compressor that ducks the rumble on every kick. The wet level matches Web Audio's ConvolverNode (within about 1 dB). When you change Decay, the new reverb is built a few blocks at a time in the background and swapped in, so the audio never stalls.
- Rumble tracks stay in the multi-core engine path instead of falling back to the page.

## 1.2.2 (2026-12-05)

### Sound engine
- **The Wavetable synth plays in the native engine** (desktop and Android): both oscillators with unison, the sub and noise, the filter, the three envelopes and three LFOs, the modulation matrix, glide and accent, and the drive/clip stage. It is a port of the page's worklet and matches it sample for sample. The page sends each wavetable to the engine once and again when it changes.
- A Wavetable track whose own FX rack (the 8 slots inside the synth) has an active effect still stays in the page, with its full sound.

## 1.2.1 (2026-12-05)

### Sound engine
- **Harmonic Distortion now runs in the native engine** (desktop and Android). It is a port of the page's own worklet and matches it to 1e-7.
- **FX Riser, Downlifter, Noise sweep and Impact play in the engine.** The engine now knows how long a note is, so the sweep ends exactly with the note. Levels match Web Audio renders.
- **External sidechain in the engine.** A compressor on a track, a bus or the master can listen to another track (for example the kick ducking a bass). Tracks that listen to each other are rendered in the right order and the result is identical on any number of threads.
- Tracks tied together by a sidechain stay on the same side (engine or page) so the key signal is never missing.

## 1.2.0 (2026-12-05)

### Sound engine
- **Synth, Bass, Pad and Keys now play in the native engine** (desktop and Android). They are ports of the page's instruments, checked against Web Audio renders of the same note (levels agree within about 2 %). Projects with these tracks keep the native multi-core path instead of keeping them in the page.
- The engine now tells the page which instrument types it can play, so an older engine never silently drops a track: the track stays in the page.

## 1.1.0 (2026-12-04)

### Sound engine
- **Native multi-core engine.** Loop Engine renders tracks on several CPU cores (a worker pool next to the audio thread). The result is sample-for-sample identical to the single-thread render. `--threads N` sets the number of workers.
- **Android native engine.** The same engine runs in the Android app (`libloopengine.so`, AAudio output). Its audio and worker threads are pinned to the fast CPU cores, with denormals flushed to zero. If it cannot start, the app falls back to the browser engine and says why in *Sound health*.
- New native effects: **OTT** and **Moog Ladder**. The engine tells the page which effects it has; a track that uses an effect the engine lacks (Harmonic Distortion, Rumble, Key Harmonizer, Autotune, Pro EQ) stays in the page with its full sound.
- The engine starts as soon as the project has a track it plays, not at the first play.

### Phone performance (browser engine)
- Voice limit based on the real cost (oscillators), not the number of voices. Drum hits are no longer counted as heavy voices or cut by the limit.
- The app lowers unison by itself when the sound falls behind, and raises it again when things are calm.
- *Sound health* ignores false "audio late" and "page froze" values caused by the page being suspended, and shows the native engine status, the load and the heaviest tracks.

### App
- Renamed to **zaloopstation**, new logo and icons for Windows, macOS and Android.
- Neon style is the default; themes and new-project settings moved to *Appearance*. Neon level meters, LUFS readout on the master strip, Cosmix phone layout, Library with Project audio and collapsible categories, 17 fonts.
- Freeze and Bounce in Place.

## 1.0.0
First installable build: Windows, macOS and Android apps.
