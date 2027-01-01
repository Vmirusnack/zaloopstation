# Changelog

## 1.2.43 (2027-01-01)
- **The sound report now says what happened to each plug-in:** loaded (in its own process or in the engine), the engine's error, crashed, or not loaded, plus the scan notes. Before, it only said that the track was in the engine.
- **A plug-in that is slow to start is no longer silent.** After 30 seconds the engine tells the app which step the plug-in host is at. When the plug-in does load later, its window now opens by itself.

## 1.2.42 (2026-12-27)
- **Big plug-ins have time to load.** The app gave up on a plug-in after 6 seconds, but Kontakt 7 and similar plug-ins need much longer to start (even more while the engine is also scanning Audio Units). It now waits up to 60 seconds, the track panel says "Loading the plug-in…", and when it really fails the message says why the engine does not have the track.
- The page is no longer redrawn for every progress message of the scan (it froze with 1,000+ plug-ins); it is redrawn at most every 2.5 seconds.

## 1.2.41 (2026-12-27)
- **Fixed: the plug-in list never arrived on a Mac.** A list of hundreds of plug-ins (every Audio Unit counts) is a message of about 300 KB, and the engine sent it with a single write that the system may cut short. The app then got half a message and threw it away, so the Plugins tab stayed on "Scanning…" with an empty list. The engine now keeps writing until the whole message is out, and two messages can no longer get mixed.
- The app also no longer splits a character in two when a message arrives in several pieces.

## 1.2.40 (2026-12-26)
- **Plug-ins in their own process finally start.** The plug-in host program refused to start because of an off-by-one in its start check (it waited for nine arguments but the engine sends eight), so it ended with exit code 1 before it loaded anything. This has been wrong since plug-in isolation arrived in 1.2.28, on Windows and Mac alike. Serum, Phase Plant and others should load now.
- **Scanning shows its progress.** The plug-ins found so far appear in the list while the scan goes on, VST3 plug-ins are scanned before Audio Units (those are slow to check the first time), and a scan is only given up when it has not found anything new for four minutes. Before, the list stayed empty until the very end.
- If the engine ever sends the app a message the app cannot read, the Plugins tab says so.

## 1.2.39 (2026-12-26)
- **Plug-ins: why a plug-in could not be loaded.** When the plug-in host program dies while it loads a plug-in, the message now tells its exit code, the last step it reached (reading the description, loading the plug-in, preparing it, starting the audio thread) and, on a Mac, the key lines of the newest crash report (signal and the functions where it stopped). Before, it only said that the host stopped.

## 1.2.38 (2026-12-26)
- Plug-ins: counting what lies in the scanned folders (new in 1.2.37) now runs in the background, only a few levels deep and without opening plug-in bundles. A huge folder such as `/Library/Audio` could keep the engine busy for minutes, so it looked as if the engine did not run.
- The Plugins tab says why the engine is not running (the reason the engine gave, if any), and starts the engine by itself when it is not running.

## 1.2.37 (2026-12-26)

### Plug-ins: finding out why none are found
- **The Plugins tab now shows what the engine really sees:** every place it looks in (Audio Units are listed as "every installed plug-in the system lists"), how many VST3, AU and VST2 files lie in each of those folders (VST2 `.vst` and CLAP plug-ins are not supported, so they never appear in the list), and messages from the scan itself.
- **A plug-in that failed once is tried again** on every scan. A scan that went wrong in an older version could leave plug-ins on a hidden "failed" list for ever.
- If the plug-in host program cannot be started, the scan runs inside the engine instead of finding nothing. The host is also given permission to run on Mac, as the engine already was.

## 1.2.36 (2026-12-26)
- **Samples: a folder shows up as a tree.** One added folder is one entry in the library. Open it to see its subfolders, open those to go deeper, like a file manager. Before, every subfolder was a separate long entry. A folder's number is all the files inside it, and its ✕ removes the folder with everything in it. When you search, the matching files are shown inside their folders.

## 1.2.35 (2026-12-26)
- Plug-ins: when the engine inside the app is an old one (it does not report the folders it scans), the Plugins tab now says so, with what to do. Before, it only said "the engine did not say". Installers older than 1.2.34 carry such an engine, so they ignore the folders you add and cannot see AU plug-ins.

## 1.2.34 (2026-12-26)

### Every plug-in editor is a window you can resize
- **The 808 editor and Cosmix are no longer full screen.** They open as windows: drag the header to move them, drag an edge or a corner to change the size (the 808 editor keeps its proportions and scales its whole design; Cosmix re-flows its panels).
- **The same for the other editors:** Pro EQ and the Compressor draw their graphs larger when you make the window larger; Wavetable, Kick Builder, Harmonic Distortion, Clipper, Imager, the effect window and the MIDI keyboard can be resized too.
- Each window remembers its size and place. The 808 window no longer dims or blocks the rest of the app, so you can keep working in the arrangement while it is open.

## 1.2.33 (2026-12-25)

### Plug-ins: where they are found
- **Mac: Audio Units (AU) are scanned as well as VST3.** Before, only the two VST3 folders were looked at, so plug-ins in other places were never seen. Audio Unit plug-ins show their format in the list.
- **Your own plug-in folders:** press **Folder…** in the Plugins tab, choose the folder where your plug-ins live, and the engine scans it too. The list shows every place that is scanned, your folders (with ✕ to remove one) and the files that could not be loaded.
- Plug-ins are a desktop feature (Windows and Mac). The Android app has no plug-in list, as plug-ins cannot be installed there.

### Samples: add a whole folder
- **Folder…** in the Samples tab adds every audio file in a folder and its subfolders (wav, mp3, ogg, flac, m4a, aac, aif). You can also **drop a folder** on the list.
- Each folder gets its own group in the library with a ✕ to remove the whole folder. Files that are already there are skipped. Works on Windows, Mac and Android (Android uses the system folder picker).
- Removing a sample now also frees its stored data.

## 1.2.32 (2026-12-23)

### The 808 editor
- **A full editor window for the 808 Bass / Kick** (button "Open the 808 editor" in its inspector): sound source with a live waveform and shape buttons, glide with three curves and a glide mode, a visualiser that moves with the track's level, ADSR faders, tune, fine tune and keytrack, the overload section (Tube, Clip, Tape, Fold and a list with the other curves) with Drive, Crush, Warmth, Mix and Clip, the three low-end boosts, the filter with Resonance and 12 or 24 dB, a clipper with Soft, Hard and Ceiling, a preset browser (‹ name ›) with a style tag, Mono / Legato / Glide, Bass / Kick, Octave, an output level with a meter and a playable keyboard.
- **Kick duck:** pick a kick track and the 808 ducks to it (Duck, Threshold, Release). It keeps one compressor insert with a sidechain on the track, so it works in the page and in the engine, in the bounce and in the export.
- Four new presets: Heavy Drill 808, Clean Sub, Tape 808 and Punchy 808.
- Drag a knob up or down, double-click to reset, Shift for fine steps, the wheel works too. Escape closes the window; undo and redo update it.

## 1.2.31 (2026-12-23)

### 808 Bass / Kick: a deeper sound (page and engine)
- **New sound controls** for the 808 (the editor window for them follows in the next version): waveform **Sine / Triangle / Hybrid / Saturated**, **Noise** layer, amp **Attack**, **Fine** tune in cents, **Keytrack** off (every note plays one pitch), **Octave**, **pitch attack**, three **glide curves** (exponential, linear, S-curve) and a **voice mode** (Mono without glide, Legato glide on overlapping notes, Glide on every note).
- **Overload:** new **Tape** curve, plus **Crush** (steps after the curve), **Warmth** (even harmonics) and **Mix** (dry against shaped), and a **Clipper** after the filter with **Soft** and **Hard** clip and a **Ceiling**, and an **Output** level.
- **Tone:** filter **Resonance**, a **12 or 24 dB** slope and three low-end boosts at **40 Hz (Sub), 80 Hz (Punch) and 150 Hz (Body)**.
- The native engine plays all of it and matches the page: a new test renders 25 settings in the page's Web Audio and compares the engine's output with them (within about 1 %), and it runs in the engine build.
- Sounds saved with 1.2.29 and 1.2.30 play exactly as before (the new controls start neutral).

## 1.2.30 (2026-12-22)

### 808 Bass / Kick plays in the native engine
- **The 808 instrument now runs in the audio engine** (Windows and Mac app, and Android), like Hard Synth and the kicks: no crackle from the page, with the track's meter, inserts and bounce as before. Bass and Kick modes, glide, the pitch drop, the click and all seven overload curves are in the engine, tuned to sound like the page's version (the level matches).
- The overload curves Tube, Fuzz, Bit crush and Rectify were added to the engine's shared shaper next to Soft, Hard and Fold; the old instruments are unchanged.
- An older engine that does not know the 808 yet leaves the track in the page, so nothing goes silent while the app is being updated (the 808 appears in the engine after the app update brings the new engine).
- Tests: pitch, the pitch drop of the kick, glide, release, every overload curve, the DC filter, and a project with an 808 track sent as the page sends it.

## 1.2.29 (2026-12-22)

### 808 Bass / Kick instrument
- **New instrument 808 Bass / Kick** (Add track menu, Library → Instruments). A sine sub with a pitch drop, a little triangle, a click and a tone filter, through the oversampled shaper of the track.
- **Two modes in one plug-in.** **Bass** holds the note, the 808 decays by itself, the end of the note releases it, and **Glide** slides from the previous note when the notes overlap. **Kick** plays a one-shot kick whatever the note length, so a kick can sit right in the sequencer of this track (tune it by the note, C2 is a good start).
- **Seven overload modes:** Soft clip, Hard clip, Wave fold, Tube (warm), Fuzz, Bit crush and Rectify (octave up), with Overload and Clip amounts. A DC filter after the shaper keeps the asymmetric curves clean.
- **14 presets:** 808 Classic, Trap sub, Slide 808, Distorted, Fuzz, Fold, Tube, Crushed, Growl, 808 Kick, Boom kick, Hard 808 kick, Gabber 808 kick, Fold kick.
- The sound is made in the page for now (also in the export and the bounce); the native engine does not play this instrument yet.

## 1.2.28 (2026-12-15)

### Third-party VST3 plug-ins in their own processes, like Bitwig (stage 3)
- **Every plug-in runs in a program of its own** (`LoopPluginHost`, next to the engine). The engine and the host exchange the audio and the MIDI notes over shared memory (one block at a time, a short wait with a time limit), and the plug-in's window lives in the host process.
- **A plug-in that crashes no longer stops the engine, the song or the page.** The engine keeps playing (an instrument goes silent, an effect passes the sound), the page says so and shows **Reload plug-in**, which starts the plug-in again with the last state the page got from it. A plug-in that is too slow only loses the blocks it is late for.
- **Scanning for plug-ins is also done in the host**, so a plug-in that crashes while it is scanned is skipped (and remembered) instead of taking the engine down.
- Library → VST3 plugins has a switch **Run plug-ins in separate processes (safer)**. It is on by default; off puts new plug-ins inside the engine again (a little less CPU, no protection). The choice is kept on this computer. If the host program is missing from the engine build, the plug-ins run inside the engine as before.
- If the engine process itself ends, the hosts end by themselves after about 10 seconds.
- This is the first version of the separate-process path and it is not tested against real plug-ins yet (the shared-memory channel is tested without one). If a plug-in does not load in its own process, switch the option off and tell me what the report says.

## 1.2.27 (2026-12-14)

### CPU meter, loudness and bus meters for the native engine
- **CPU indicator** in the top bar (when the native engine runs): `CPU 42%` is the busiest audio callback as a share of the time the buffer lasts (over 100% means dropouts), and next to it one bar per engine thread: the audio thread first, then the worker threads that share the tracks between the CPU cores. The tooltip lists each thread in percent. Green below 60%, amber below 85%, red above.
- **Loudness (LUFS)** of the master now works with the native engine: the engine measures the K-weighted level of its own master (ITU-R BS.1770) and the page turns it into momentary and short-term LUFS (a full-scale 997 Hz stereo sine reads 0.0 LUFS in the engine test).
- **Bus meters** show the levels of the buses that the engine mixes.
- Engine: new `ks` (K-weighted mean square), `buses` and `cpu` fields in the state message, on the desktop and the Android engine.
- The bars show engine threads, not the physical cores of the computer: the operating system decides which core runs a thread.

## 1.2.26 (2026-12-14)

### Fix: level meters of the tracks and the master did not move for tracks played by the native engine
- **The cause.** The meters next to the faders listen to the page's own audio. A Cosmix track (and every track the native engine plays: kicks, synths, Kick Builder…) does not pass through the page, so its meter and the master meter stayed dark. They only moved after Freeze or a render, because then the page played the sound.
- **Now** the engine reports the level of every track and of the master about 30 times a second, and the meters use it (when the page also plays something, the two are added as power). A meter whose engine messages stop falls back to the page's reading.
- Not yet done: the loudness (LUFS) readout of the master and the meters of buses still read the page only.

## 1.2.25 (2026-12-14)

### Fix: the export and the bounce were mono and distorted
- **Mono.** The compressor (Comp insert) was declared with a misspelled audio option, so its output was a single channel: everything that went through it lost its stereo (unison width of the synths, reverb tails of the bus), in the export, in bounces and in playback by the page. Now it is stereo again; a render of the Rumble Techno template went from a side signal of about 1% to about 60% of the mid.
- **Distortion in bounces.** Bounce in Place, Freeze and Stems were written as 16-bit files, so any peak above 0 dBFS (a hot kick is 1.1 before the master) was cut off flat, and the cut-off file came back after reopening the project. They are now 32-bit float files (no level change, no clipping). The mix export keeps 16-bit and lowers the level when it would clip, as before.
- **Bounce in Place, Freeze and Stems no longer pass through the master.** They went through the glue compressor and the master fader, and then through them again on playback, so the bounced track sounded different from the track it replaced. Now they are the track alone.
- After a render the glue compressor button works on the live mix again (it kept pointing at the render's graph).

## 1.2.24 (2026-12-13)

### Third-party VST3 plug-ins in the app (stage 2: Library, tracks, inserts, project)
- **Library → Plugins → VST3 plugins** lists what the engine found on this computer (Serum, EQs…), with a **Scan** button. Double-click a plug-in: an instrument makes a new **VST3 Instrument** track, an effect goes on the selected track as an insert (or on the strip you drop it on).
- Plug-ins also appear in the **＋ add track** menu and in every **＋ insert** menu (tracks, buses, master).
- **Open plug-in window** is in the track inspector and in the insert's panel (click the insert). The plug-in's own window opens from the engine. Its state (presets, knob positions) is read back while the window is open and when it is closed, and **saved in the project**, so a song opens with the same sound.
- A plug-in that is not installed on this computer plays silence (instrument) or passes the sound through (effect); the panel says so.
- The plug-ins run inside the engine of the Windows and Mac app (needs engine 1.2.23). In the browser, on Android and in the page's export (WAV/MP3) a VST3 insert passes the sound through and a VST3 instrument is silent for now. Plug-in latency compensation and running each plug-in in its own process come later.

## 1.2.23 (2026-12-13)

### Third-party VST3 plug-ins in the desktop engine (stage 1: the engine side)
- **The Windows and Mac engine can now host VST3 plug-ins**: it scans the standard VST3 folders in the background (the list is cached, so the next start is quick), loads a plug-in as an instrument (MIDI from the track's notes) or as an insert effect, restores its saved state and opens its own window on request.
- New engine commands `plugscan` and `plugeditor`, new instrument type `vsti` and effect type `vst`. The page side (Library list, adding a plug-in to a track, saving its state in the project) follows in the next version.
- A missing plug-in does not break the project: an instrument plays silence, an effect passes the sound through.
- The plug-ins run inside the engine process for now. Running each one in its own process (so a crashing plug-in cannot take the app down) is planned as a later stage.
- Not yet tested against real plug-ins on a computer: the first Serum or EQ test is the next step.

## 1.2.22 (2026-12-13)

### Key Harmonizer "Follow track" runs in the native engine
- **A Key Harmonizer that follows another track no longer keeps its track in the page.** The engine knows the notes of every MIDI track, so it works out which notes the followed track sounds, half an analysis frame ago, and moves the sound onto them. When the followed track is silent the last notes stay, as in the page. Checked in the engine tests: the result is sample for sample the same as a scale made of just those notes.
- The followed track and the follower are in the engine together (like a sidechain pair). **Listen** mode, and a Key Harmonizer on a bus or the master that follows a track, are still played by the page, and the sound report says so.
- This is what kept a whole chain of tracks in the page when one of them followed another: tracks that duck from the kick had to stay with the kick, so a Mac report showed 3 of 9 tracks in the engine.

## 1.2.21 (2026-12-12)

### The sound report says why a track stays in the page; Kick Builder sends no longer freeze the page
- **"Tracks kept in the page" now gives the real reason** for each track: an effect the engine lacks, a Key Harmonizer in Follow or Listen mode (played by the page), a sidechain key that is not a plain track, an instrument or sample that is not ready, or "tied by sidechain to <track> (reason)". Tracks that duck from a kick are in the engine together with the kick or not at all, so one page-only track in that chain keeps the whole chain in the page. That is what made only 3 of 9 tracks play in the engine in a Mac report.
- **Turning a Kick Builder knob** rendered the kick and sent it to the engine for every step (7471 samples in one report, with page freezes). Now it is sent at most every 400 ms and the last state always follows. A live key on a Kick Builder track that the engine does not play no longer sends a sample at all.

## 1.2.20 (2026-12-12)

### Fix: kicks from the sample pack, Kick Builder and Wavetable tracks were silent in the Windows and Mac apps
- **The cause.** The desktop engine did not take the samples and wavetables the page sends (only the Android engine did). A track that plays from a sample (the pack kicks of the templates, Kick Builder) or from a wavetable got no sound, while Freeze played because then the page renders it. Unfreezing made it silent again.
- **The fix.** The desktop engine now accepts `sample` and `wttable` like the Android one.
- **One reader for the project.** The desktop engine now reads the project with the same code as the Android engine (Host.h). Before, it had its own shorter reader that skipped automation curves, Pro EQ bands, Wavetable configs and the delay compensation; now both engines understand every field, and a new one is added in one place.
- The page sends the samples and tables before every project it sends (they used to go only at a few moments), and shows a message if the engine refuses a sample.

## 1.2.19 (2026-12-12)

### Live Imager scope and Clipper level in the native engine
- **The Imager vectorscope and the Clipper level display now work when the track plays in the native engine.** While the window is open the page asks the engine to watch that one insert; the engine keeps the last samples going in and coming out and sends them with its state (about 30 times a second). Nothing is captured while no window is open, so it costs the sound nothing.
- Works for track, bus and master inserts. When the track is played by the page instead, the page's own analysers are used as before.
- The picture only moves while the song is playing, so a stopped engine does not leave a frozen scope that looks alive.
- The engine's own tests cover the capture ring and the new `probe` command and state line.
- The three crossover knobs of the Imager are labelled "Split 1/2/3" so the names do not run into each other.

## 1.2.18 (2026-12-12)

### Imager: stereo width in four bands, like Ozone Imager
- **A new insert, Imager** (Library, Stereo). The spectrum is split into four bands with Linkwitz-Riley crossovers (120 Hz, 1 kHz and 5 kHz to start with). Each band has its own **width**: -100 % is mono, 0 leaves it as it is, +100 % doubles the side signal. The four bands add up flat, so with every width at 0 the sound does not change.
- **The window.** On the left a graph of the four bands: drag a band up to widen it or down towards mono, drag the dashed lines to move the crossovers, double-click a band to reset it. On the right a **vectorscope** (mid up, side across) with a **correlation bar** and the side-to-mid level while the track plays. Seven presets.
- **Stereoize** adds a decorrelated copy of the mono signal (five all-passes and a 6.5 ms delay) to one side and takes it from the other, so a mono source gets width and the mono sum does not change.
- Runs in the native engine as well as in the page. Checked against Chromium's Web Audio graph sample by sample: they agree to about -100 dB. Nine engine tests added.
- The live vectorscope was shown only while the track plays in the page audio (1.2.19 adds it for the native engine).

## 1.2.17 (2026-12-12)

### Kicks follow the tempo
- **Zaag kicks no longer end too early at a slower tempo.** The samples were made at 155 BPM. Kick Designer (sample pack) and Kick Builder now have **Follow tempo** (on by default) and **Original tempo** (155 BPM): the kick is time-stretched by original tempo / project tempo, so at 115 BPM it lasts 35 % longer and at 175 BPM it is 11 % shorter, and the pitch does not change (WSOLA stretch, then the usual tuning to the note). Switch it off for the old fixed length.
- In Kick Builder the length, the punch, tail and rumble layers and any sample layers are scaled; click, transient and crunch stay as short as they were.
- It works in the native engine too (the page sends the stretched sample), and in the export. The first hits after a tempo change use the plain sample for a moment while the stretched one is made.

## 1.2.16 (2026-12-11)

### A real Clipper, in the native engine
- **A FabFilter-style Clipper window.** Click the Clipper insert (or its curve picture) to open it. On the left a level display: while the track plays it scrolls (grey = the signal after Drive, colour = what comes out, red = what was clipped away), otherwise it shows a test sine through the curve. **Drag the dashed line to set the Ceiling.** On the right the transfer curve in dB: **drag the round handle** (sideways = Drive, up and down = Ceiling). Readouts show the peak in, the peak out and how many dB were clipped off.
- **New controls.** Four modes: Classic (the old Clipper, so older projects sound the same), Hard with an adjustable knee, Soft (tanh) and Cubic. Symmetry (an uneven ceiling for even harmonics), a DC filter, Oversampling (off or 4x), Output gain and eight presets.
- **It runs in the native engine now.** A track with a Clipper no longer has to stay in the page audio. The page and the engine build the same curve; without oversampling they match to -139 dB, with 4x oversampling to about -31 dB (the same as the other shaper ports), and the wet path is delayed like the page's WaveShaper so Mix below 100 % sounds the same. Six engine tests added.
- A new Clipper starts as a hard clip with a small knee; the templates keep their Classic setting.
- Ukrainian translation updated. When a track plays in the native engine the live level is not shown in the window (the curves are the same).

## 1.2.15 (2026-12-11)

### The canvas no longer runs out, and it stretches
- **The arrange canvas grows.** The ruler and the lanes used to stop after bar 64, even when regions went further. The length now follows the project (last region + 16 bars), the playhead and the scrolling: scroll to the end or let the playhead run past it and more bars appear.
- **Zoom much wider.** Horizontal zoom goes from 2 to 160 pixels per beat (it was 10 to 90), so a whole long song fits on the screen. **Ctrl/Cmd + wheel** zooms around the pointer (the beat under the pointer stays put), **Z** fits the project, and on a phone or tablet you can **pinch** the canvas: sideways to zoom in time, up and down to change the track height.
- **Track height.** **Alt + wheel** over the canvas makes the tracks taller or shorter.
- The sound report now lists the tracks that play in the native engine, how many commands the page sent to it, and the loudest level the engine ever produced, so a silent instrument can be traced to the page or to the engine.

## 1.2.14 (2026-12-10)

### Fewer page freezes with long samples
- The stretch and pitch renderer now works in small slices on long files, so the page does not freeze for hundreds of milliseconds while it renders (the longest block on a 3-minute sample fell from 131 ms to 30 ms in a test). The sound report also shows, next to each freeze, whether a stretch render was running and which action was done just before it.

## 1.2.13 (2026-12-10)

### More sample work
- **Sample Editor.** Double-click a sample (or right-click, Sample Editor…): a waveform with draggable start and end handles that snap to zero crossings (Shift = free), wheel zoom, Zoom to region / Show all, Normalize, Reverse and a button to send the sample to a Slicer track.
- **Convert to Slicer Track.** In the right-click menu of a sample: the part of the sample the region plays becomes a new Slicer track, cut into 16 slices, ready to chop.
- **MIDI regions stretch too.** Alt-drag the right edge of a MIDI region, or use the Stretch Tool, and its notes are stretched with it (×0.25 to ×4).
- Ukrainian translation and Help updated.

## 1.2.12 (2026-12-08)

### Samples in the arranger, the Logic way
- **Right-click a sample (audio region) for a full menu.** Split (here, at the playhead, every bar, 2 beats, beat or ½ beat), Glue with next, Cut / Copy / Paste / Duplicate / Delete, Mute, Rename, Move to playhead, Loop (and loop length), **Time Stretch** (Off, Follow tempo, Speed, match the project tempo by detecting the BPM, sample BPM ×2 and ÷2, fit the sample to 1 to 16 bars, fit the region to the sample), **Pitch** (±1 and ±12 semitones, reset), **Gain** (Normalize, ±3 dB, reset), Fade in and Fade out presets, **Reverse** (a new clip is made, the original file stays) and Bounce / Freeze. The menu has fly-out submenus and closes with Esc.
- **Right-click an empty lane** to paste a region there, import an audio file (audio tracks) or add a region (instrument tracks), and to freeze, bounce, duplicate or delete the track. MIDI regions get the same menu with Transpose and Open in Piano Roll.
- **A finer grid step.** The Snap box now has Bar, ½ bar, Beat, ½ beat, ¼ beat, ⅛ beat and Off. It sets the step for moving, resizing and stretching. **Hold Shift while dragging for no snap.** Regions can be made shorter than a beat, and a label next to the pointer shows the length while you drag.
- **Time-stretch by dragging.** Hold **Alt** (Option on a Mac) and drag the right edge of a sample: the sample is stretched or squeezed to the new length (×0.25 to ×4), the pitch stays, and the sample's BPM in the Region inspector follows. A label shows the length, the ratio and the new BPM. The sound is rendered in the background as soon as you let go. The right edge lights up while Alt is held. Alt-drag on the body of a region still duplicates it.
- **New Stretch Tool** (key 7, in the tool menu) for phones and tablets: drag an audio region left or right to stretch it, no keyboard needed.
- The menu code supports submenus, separators, shortcut hints and greyed-out items for every menu in the app. Ukrainian translation and a new Help row are included.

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
