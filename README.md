# OSCIRA

Oscira is a Windows x64 VST3 synthesiser. v0.6.1.1 introduces the OSCIRA wordmark and Phase Cut symbol. Versions v0.1 through v0.6.1 were developed under the STRATUM name.

## Oscillator controls

Each oscillator offers sine, sawtooth, square and triangle, with octave (Ã¢Ë†â€™3 to +3), semitone (Ã¢Ë†â€™12 to +12) and fine tuning (Ã¢Ë†â€™100 to +100 cents). The mixer has separate 0Ã¢â‚¬â€œ100% volume controls. A starts on sine at full volume. Raise B's volume from zero to layer the oscillators.

Tuning and volume ramp over 15 ms, and waveform changes crossfade over 10 ms. Oscillator phase continues through those changes. PolyBLEP and polyBLAMP corrections reduce aliasing at waveform edges. A soft limiter handles summed peaks above Ã¢Ë†â€™1.94 dBFS.

## Filter and envelopes

- Choose Bypass, Low-pass, High-pass or Band-pass. Cutoff is 20 HzÃ¢â‚¬â€œ20 kHz, capped internally below Nyquist, and resonance is Q 0.5Ã¢â‚¬â€œ8. The filter crossfades modes and smooths cutoff and resonance changes.
- Use the amplitude ADSR to shape note volume. Attack, decay and release range from 2Ã¢â‚¬â€œ5,000 ms, and sustain from 0Ã¢â‚¬â€œ100%. Velocity still scales the note's volume.
- Use the filter ADSR with depth from Ã¢Ë†â€™8 to +8 octaves to move cutoff independently. Both envelopes follow note-on and note-off. The filter envelope is audible only when the filter is engaged and depth is nonzero.

All 69 controls support automation and are saved with the plug-in state. v0.2 presets retain their oscillator values and load with filter bypass, 5 ms amplitude attack, full sustain and 30 ms amplitude release.

## Modulation

Open the **Modulation** tab to configure either LFO and assign routes. Sine, triangle, sawtooth and square are available. **Global Depth** scales every route fed by that LFO. A route's **Amount** affects only that assignment and can be positive or negative.

- **Free (Hz)** uses a continuously running rate from 0.01 to 30 Hz. **Host Sync** uses tempo and the selected straight, dotted or triplet division from whole notes to sixteenths.
- Phase sets the offset in degrees. Notes, transport starts and seeks do not reset LFO phase. Sync uses the latest valid host BPM, or 120 BPM before one is available.
- Choose LFO 1, LFO 2, Amplitude Envelope or Filter Envelope as a source. Destinations are Filter Cutoff, Oscillator A Pitch, Oscillator B Pitch and Amplitude Level.
- At 100% amount, a full-scale source contributes four octaves of cutoff offset, 12 semitones of pitch offset, or one unit of gain above or below unity. Routes sum before limits of Ã‚Â±8 cutoff octaves, Ã‚Â±24 pitch semitones and 0Ã¢â‚¬â€œ2Ãƒâ€” gain. The dedicated filter-envelope depth still applies.
- v0.3 presets load with all four routes Off. v0.4 saves LFO settings and route assignments. Sample-and-hold is deferred.

## Effects

Open the **Effects** tab. Each stage has its own Enable control and wet/dry mix. Signal order is Distortion â†’ Chorus â†’ Delay â†’ Reverb â†’ Output Ceiling.

- **Distortion** uses 2Ã— oversampling with a half-band FIR filter. Adjust Drive (0â€“36 dB), Tone, Mix and Output (âˆ’24 to +12 dB). The active wet/dry paths are aligned locally. Enabling the effect introduces a short internal delay, while fully bypassed audio remains sample-identical.
- **Chorus** uses a modulated 12 ms base delay with Rate (0.05â€“5 Hz), Depth (0â€“8 ms), Stereo Width and Mix. Mono uses the centre modulation phase.
- **Delay** offers 1â€“2,000 ms in Free mode or 15 straight, dotted and triplet divisions in Host Sync. Sync uses the last usable host BPM and starts at 120 BPM if tempo is unavailable. Sync delay is capped at 4 seconds, and Feedback at 85%. Ping-pong alternates centred input between channels in stereo. Mono uses a single feedback path.
- **Reverb** offers Room Size, Decay (0.15â€“12 s nominal RT60), Damping, Stereo Width and Mix. Damping controls how quickly high frequencies decay. Mono preserves the wet centre.

Bypassing delay or reverb fades its input send and lets existing tails decay. The stage stops processing once its tail is inaudible. v0.4 presets load with all effects bypassed.

## Dark Precision editor

- Use **Synthesis**, **Modulation**, and **Effects** to access the 69 host controls. The filter graph edits cutoff and resonance. The filter graph uses the prepared host sample rate, with a labelled 48 kHz preview before audio preparation. Purple MOD labels describe configured routing rather than live motion.
- The editor scales one 1120 × 740 reference canvas uniformly. Resize the window from 840 × 555 (75%) to 1568 × 1036 (140%) where the host permits. The macro strip stays on one row. Preset and assignment lists retain internal scrolling. A saved scale selector is deferred pending host validation.
- Drag knobs, double-click to reset to default, or enter a value directly. On precision rotaries, press Enter while focused to edit the readout.
- Select **Assign (n)** under a macro. Choose a continuous **Target**, enter **Start** and **End** in the target's own units, then select **Add / Update**. Start corresponds to the macro's 0% position and End to 100%. Reverse them for an inverted mapping. To edit or remove a mapping, select its row, change the range and select **Add / Update**, or choose **Remove**. Mapping edits leave the current sound unchanged. Project and preset recall restores underlying values without replaying macro gestures.
- Use **Browser** to search, filter by category, load **Init**, and browse favourites. **Save As** creates a named preset with a category, and **Save** updates an existing user preset. The header shows the category and marks unsaved changes with an asterisk. Presets live under the user application data folder in `STRATUM/Presets`. Keep a preset's UUID filename when copying it into another installation's library. Project state embeds the patch and mappings independently of local preset files. Favourite records remain local.

The bundled Inter and IBM Plex Mono licence notices ship in the VST3's `Contents/Resources/FontLicences` folder.

## Source layout

- `Source/PluginProcessor.*` handles host audio and MIDI and serialises state.
- `Source/Parameters.*` defines the automatable controls and reads their values once per audio block.
- `Source/SynthVoice.*` mixes both oscillators and applies the voice filter and envelopes.
- `Source/VoiceFilter.*` provides the shared-state multimode filter.
- `Source/Envelope.*` implements the reusable ADSR.
- `Source/Lfo.*` generates the shared LFO signals. `Source/Modulation.*` smooths routes and shares control frames with voices.
- `Source/ModulationPanel.*` contains the Modulation tab.
- `Source/Effects.*`, `Source/EffectsCommon.h`, and `Source/EffectsTime.*` define the rack and effects DSP. `Source/EffectsPanel.*` contains the Effects tab.
- `Source/Oscillator.*` implements waveform generation and tuning.
- `Source/PluginEditor.*` owns the editor shell and macro UI. `Source/DarkPrecision.h` shares styling and vector controls, and `Source/SynthesisPanel.*` provides synthesis graphs and attachments.
- `Source/PatchState.*` and `Source/PresetBrowser.*` handle portable patch metadata and the local preset library.
- `Tests/EngineTests.cpp` exercises DSP, MIDI, polyphony, state recall and compiled VST3 parameter metadata. `Tests/VoiceTests.cpp` exercises the filter, envelopes and v0.2 migration. `Tests/ModulationTests.cpp` covers LFO timing, routes, eight-voice rendering and v0.3 migration. `Tests/EffectsTests.cpp` covers effects DSP, tail retirement, stereo and mono, v0.4 migration and headless performance.

## Build and test on Windows

Use Visual Studio Community 2026 with MSVC x64, a Windows SDK, Git and CMake with the Visual Studio 18 generator. The first configuration fetches JUCE 8.0.12 from GitHub at commit `29396c22c93392d6738e021b83196283d6e4d850`.

```powershell
Set-Location 'C:\Development\OSCIRA'
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
& $cmake -S . -B build-v0611 -G 'Visual Studio 18 2026' -A x64
& $cmake --build build-v0611 --config Release --target STRATUM_EngineTests --parallel
& $ctest --test-dir build-v0611 -C Release --output-on-failure
```

Use build-v0611/ for Oscira. The accepted STRATUM v0.6.1 bundle and older rollback builds remain in C:/Development/STRATUM. This build can use the copied pinned checkout by adding -DFETCHCONTENT_SOURCE_DIR_JUCE=C:/Development/OSCIRA/Dependencies/JUCE to configuration.

## Test Oscira in FL Studio

1. Close FL Studio. Preserve the installed STRATUM bundle outside the scanned VST3 directories. Copy the entire build-v0611/STRATUM_artefacts/Release/VST3/Oscira.vst3 bundle into C:/Program Files/Common Files/VST3. Keep only one installed bundle with these VST3 class IDs.
2. Open **Options > Manage plugins**, enable **Verify plugins**, and rescan. Confirm the instrument appears as **Oscira**.
3. Open a copy of an existing STRATUM project. Verify playback, automation, macro positions and assignments, preset and favourite visibility, and display scaling. Save under a new project name, close it, then verify recall.
4. If existing projects fail to resolve Oscira, record the FL Studio version, scanner result, project error and bundle path. Investigate the outer folder, inner module filename and display metadata separately before testing the legacy filename fallback.
5. To roll back, close FL Studio, remove the Oscira candidate from the scan paths, restore the complete STRATUM.vst3 bundle from C:/Development/STRATUM/build-v061/STRATUM_artefacts/Release/VST3/, and rescan. Use the pre-upgrade project copies.

The two VST3 class IDs, 69 automation IDs, manufacturer code Strm, plug-in code St01 and bundle identifier com.stratum.synth are preserved. Equal IDs are necessary for recall. FL Studio may also track cached names or module paths, so testing existing projects remains a release gate.

## Presets and compatibility

The STRATUM state root, stratumPatch key, .stratum extension and user application-data STRATUM/Presets location are retained. User presets, UUIDs, favourites and macros need no migration. Init is the sole factory preset.

In v0.7, consider a branded Oscira preset folder, an .oscira export format and continued .stratum import. Use a copy-first migration that preserves UUIDs and merges favourites, leaving conflicting files untouched.

The vector Phase Cut marks are under Assets/Brand. Font licence notices ship in the VST3 resources.