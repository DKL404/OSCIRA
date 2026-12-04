# OSCIRA

Oscira v0.7.1 is a Windows x64 VST3 synthesiser with two oscillators per voice and eight-note polyphony. Versions v0.1 through v0.6.1 were developed under the STRATUM name. The OSCIRA wordmark and original Phase Cut symbol debuted in v0.6.1.1. The product owner reported that all 44 manual FL Studio acceptance checks for v0.7.1 passed. See [PROJECT_STATUS.md](PROJECT_STATUS.md) for release and verification details.

## v0.8.0 Precision checkpoint

The owner reported 39 of 39 manual FL Studio checks passed on the separate **OSCIRA Precision — Experimental** instrument. Soft Clip was subsequently confirmed working after the owner’s diagnostic. The archived Windows x64 Release bundle is under Backups/v0.8.0-Precision-accepted relative to the project root. Its complete SHA-256 manifest accompanies it. The accepted production instrument remains OSCIRA v0.7.1; use Precision only as an explicitly selected, separate instrument.

Precision retains the 98 original parameter records and appends seven ordered distortion records for Algorithm, Crush Bit Depth, Pre High-pass Enable, Post Low-pass Enable, Crush Rate, Pre High-pass Cutoff and Post Low-pass Cutoff. Soft Clip and Bitcrush share a 49-sample timeline, including distortion bypass and zero mix. The pre high-pass (20–2,000 Hz, default 80 Hz) and post low-pass (500–20,000 Hz, default 12,000 Hz) default to disabled. Both passed the bounded dynamic qualification. The resulting closure recommendation is 105 parameters.

Precision uses plug-in code Pr01 and its own VST3 class IDs and library at OSCIRA Precision Experimental/Presets in user application data. Classic uses St01, its original class IDs, and STRATUM/Presets. Preset exchange is explicit and projects keep the instrument identity they saved. Install or uninstall only the Precision bundle when testing the experimental instrument. See [PROJECT_STATUS.md](PROJECT_STATUS.md) for the archived source and artifact details.


## v0.8.1 Precision parametric EQ

The owner confirmed overall FL Studio acceptance. The accepted bundle and manifest are in Backups/v0.8.1-Precision-accepted. The exact accepted source is tagged precision-v0.8.1-accepted.

Open **Effects → EQ**. Turn on EQ and enable the bands you want to use. The six slots start as High Pass 30 Hz, Low Shelf 100 Hz, Bell 350 Hz, Bell 2.2 kHz, High Shelf 6.5 kHz and Low Pass 17 kHz. Older Precision patches start with EQ off and all six bands disabled. **Reset to flat** restores these EQ defaults only.

Choose a band to see its type, frequency, gain and Q. Drag its graph node to change frequency and, where applicable, gain. Scroll over a node to adjust Q where applicable. Frequency spans 20 Hz to 20 kHz, limited below Nyquist in DSP. Gain spans -18 to +18 dB and Q spans 0.30 to 12. The shelving slope is fixed at S=1, so shelves park Q. High-pass, low-pass and notch park gain. Parked values remain stored and automatable, and are used again when an applicable type is selected. Frequency, gain and Q support macro assignments.

The amber curve shows the combined effective response and the selected band's response is purple. The optional mint **Pre-EQ spectrum** displays the stereo signal after Distortion, immediately before EQ, on a separate dBFS scale. The five Live sources and the persistent Final meter retain their original behavior.

The Precision order is **Distortion → EQ → Chorus → Delay → Reverb → Output Ceiling**. Latency remains 49 samples. The 31 appended automation records bring Precision to 136 instrument parameters. See [PROJECT_STATUS.md](PROJECT_STATUS.md) for qualification status.

## v0.8.2 Precision - Starter Factory Presets

The owner accepted the refined bundle after a 12/12 FL Studio retest. The accepted source tag is precision-v0.8.2-accepted. The bundle, manifest and source record are in Backups/v0.8.2-Precision-accepted.

**OSCIRA Foundations** includes 50 original sounds across Bass, Pads, Leads, Plucks, Keys, Textures, Rhythmic and Sound Effects. Init is separate. The [catalogue and macro mappings](FACTORY_PRESETS.md) describe each sound. Rhythmic patches use the existing tempo-synced LFOs and modulation matrix.

Open **Browser** to filter Factory or User presets, narrow by category, search names and tags, and mark favourites. **Load Init** remains available while filtered. The browser shows the description and marks the loaded preset. Previous and next follow the browser filters. **Save As** makes an editable user copy of a factory preset.

Factory recipes in `Assets/Foundations.xml` are embedded in the plug-in and loaded on demand using versioned metadata and stable IDs. The existing Precision directory and .stratum user files remain in use. Factory preset favourites share the existing local favourites file. Host state stores all parameter values and macro metadata independently of the embedded library.

To qualify or regenerate the audition examples, run the Windows x64 Release `STRATUM_EngineTests.exe --qualify-foundations <output-directory>`. The fixture uses fixed seeds and writes stereo WAVs, browser screenshots and a CSV-formatted metrics stream. WAVs stay outside source control. See PROJECT_STATUS.md for qualification and acceptance status.

## Synthesis

- Oscillators A and B each offer **Sine, Sawtooth, Square, Triangle, Pulse, Folded Sine and Additive Organ**, with independent octave (-3 to +3), semitone (-12 to +12), fine tuning (-100 to +100 cents) and level (0 to 100%). Init starts with A on sine at full level and B muted. Tuning and level changes are smoothed, and waveform changes crossfade while preserving phase.
- **Pulse Width** sets duty cycle from 5 to 95%. **Fold Drive** varies sine folding from 1x to 4x. **Organ Blend** moves between softer and brighter harmonic balances from 0 to 100%. These controls are independent for each oscillator and follow the selected waveform.
- The voice filter offers Bypass, Low-pass, High-pass and Band-pass, cutoff from 20 Hz to 20 kHz (limited below Nyquist) and resonance from Q 0.5 to 8. Drag the filter graph to edit cutoff and resonance. The graph uses the prepared sample rate, with a labelled 48 kHz preview before preparation.
- The amplitude ADSR shapes velocity-sensitive note volume. A separate filter ADSR shapes cutoff with a depth of -8 to +8 octaves when a filter mode is active.

## Modulation

The four-slot matrix supports signed routes from LFO 1, LFO 2, Amplitude Envelope or Filter Envelope to Filter Cutoff, Oscillator A Pitch, Oscillator B Pitch, Amplitude Level, or either oscillator's Pulse Width. A PWM route is active when the destination oscillator uses Pulse. A full-scale route can contribute up to 45 percentage points of duty cycle, with the final width limited to 5 to 95%.

Each LFO has sine, triangle, sawtooth and square waveforms, phase offset, and either free-running rate (0.01 to 30 Hz) or host tempo sync with straight, dotted and triplet divisions. **Global Depth** scales all routes fed by that LFO. A route's **Amount** scales that individual assignment.

## Effects

The fixed processing order is **Distortion → Chorus → Delay → Reverb → Output Ceiling**. Each effect has an independent enable control and wet/dry mix.

- **Distortion** uses 2x oversampling and offers Drive, Tone and Output.
- **Chorus** offers Rate, Depth and Stereo Width.
- **Delay** offers free time or host tempo sync, feedback and stereo/ping-pong operation.
- **Reverb** offers Room Size, Decay, Damping and Stereo Width.

Delay and reverb let existing tails decay when bypassed, then retire processing.

## Dark Precision editor

The editor scales a 1120 × 740 reference canvas proportionally, from 840 × 555 (75%) to 1568 × 1036 (140%) where the host permits. The canvas centres in other aspect ratios. The eight performance macros stay on one row, and preset and assignment lists retain internal scrolling. Drag rotary controls, double-click to reset, or press Enter on a focused precision rotary to edit its value. The interface uses Inter and IBM Plex Mono. Their licence notices ship in the bundle's `Contents/Resources/FontLicences` folder.

- **Macros.** Select **Assign (n)**, choose a continuous target, enter **Start** and **End** in its native units, then select **Add / Update**. Start is macro 0% and End is 100%. Reverse the range to invert it. Select an existing row to edit or remove it. Each macro supports multiple targets. Mapping edits leave the current sound unchanged, and recall restores the saved positions and values without replaying macro gestures.
- **Presets.** The browser supports search, categories and favourites. **Save As** creates a named user preset, and **Save** updates it. The header displays the category and marks unsaved changes. **Init** is separate from the factory collection. Precision uses its existing `OSCIRA Precision Experimental/Presets` folder and the `.stratum` format. Keep UUID filenames when copying presets. Favourites remain local, and project state embeds the patch and mappings independently of the library.

## Live Signal Analysis and Live Modulation

The Live page includes a scope, spectrum, peak, peak hold and RMS. Select any of these five sources without changing what is heard:

| Source | Analysis point |
| --- | --- |
| Oscillator A | Level-adjusted A summed across sounding voices before filter, envelopes and velocity |
| Oscillator B | Level-adjusted B summed across sounding voices before filter, envelopes and velocity |
| Pre-FX | Summed voice output immediately before the rack |
| Post-FX | Rack output before the output ceiling |
| Final Output | Post-ceiling signal and the default selection |

Optional frequency-band guides mark illustrative ranges on the spectrum. The compact meter always shows Final Output. Internal readings use the selected node's full-scale reference. Final overload uses post-ceiling sample peaks. The meters do not estimate true peak.

Live Modulation displays LFO phase and representative-voice modulation, including applied Pulse Width when relevant. Purple configured-range markings show assignments. Live readings show the measured modulation. Oscillator audio taps sum all sounding voices independently of the representative voice used for telemetry.

## Automation and compatibility

The v0.7.0 baseline introduced **81 automatable VST3 parameters**. The original 69 remain in their original order. Twelve appended parameters provide two waveform overrides, six shaping controls and four route destination overrides for PWM. Expanded waveform and destination choices preserve the original automation lanes. Returning an override to Legacy resumes the parked legacy value.

Classic retains both accepted VST3 class IDs, manufacturer code `Strm`, plug-in code `St01`, bundle identifier `com.stratum.synth`, `STRATUM` state root and `stratumPatch` metadata key remain unchanged. Compatible old patch data loads with added controls at their defaults. Precision has distinct class IDs and bundle identifier com.oscira.precision.experimental.

## Build and test on Windows

Use a C++17-capable MSVC x64 toolset, a Windows SDK, Git and CMake 3.22 or newer. The commands below use the Visual Studio 18 2026 generator, which requires CMake 4.2 or newer. The accepted build used Visual Studio Community 2026, MSVC 19.52.37029, Windows SDK 10.0.28000.0 and CMake 4.3.1. The first configuration fetches JUCE 8.0.12 at pinned commit `29396c22c93392d6738e021b83196283d6e4d850`.

```powershell
Set-Location 'C:\Development\OSCIRA\build-precision\source'
cmake -S . -B ../build-precision-repro -G 'Visual Studio 18 2026' -A x64
cmake --build ../build-precision-repro --config Release --target STRATUM_VST3 STRATUM_EngineTests --parallel
ctest --test-dir ../build-precision-repro -C Release --output-on-failure
```

Use a fresh build directory to preserve accepted bundles. If the tools are outside PATH, invoke the CMake and CTest executables by their full paths. A local checkout of the exact pinned JUCE commit can be supplied with `-DFETCHCONTENT_SOURCE_DIR_JUCE=C:/Development/OSCIRA/Dependencies/JUCE`.

The commands above build Precision from the experimental worktree. To build Classic, check out its accepted tag in a separate worktree. Use the verified rollback artifact when the exact tested binary is required.

## Install accepted Classic in FL Studio

1. Close FL Studio. Copy the complete `Oscira.vst3` directory from `build-v071/STRATUM_artefacts/Release/VST3/` to `C:/Program Files/Common Files/VST3/`. The accepted release is kept locally at `Backups/v0.7.1/Oscira.vst3`. Keep one installed bundle with these class IDs across scanned directories.
2. Open **Options > Manage plugins**, enable **Verify plugins**, and scan. Add **Oscira** as an instrument and trigger notes from the Piano Roll.
3. Before migrating a project, make a copy. Check playback, automation, macro and preset recall, then save under a new project name and reopen it. If the host cannot resolve the plug-in, record the FL Studio version, scanner result and bundle path.
4. To roll back, close FL Studio, replace the installed bundle with the complete prior accepted bundle, rescan and open the pre-upgrade project copy. Do not change the saved rollback source. See [PROJECT_STATUS.md](PROJECT_STATUS.md) for accepted versions and hashes.

## Unison, sub oscillator and noise

Build v0.7.1 in `build-v071`. Keep rollback bundles outside the host scan paths.

- **Voice** retains the oscillator waveform and shaping controls, filter and envelopes. **Layers** adds separate unison banks for A and B, a centred sub oscillator and centred White or Pink noise. The layer diagrams show configured detune and pan positions.
- Unison supports all seven waveforms. PWM width is shared within a MIDI voice and each layer uses its own pitch and band-limiting step. An odd layer count shares the centre oscillator with the primary. Even counts use symmetric pairs and can mix in a dry primary at intermediate blend. Detune is symmetric, equal-power panning is centre-normalised, and the bank is averaged. Decorrelated layers can sound quieter than a single oscillator.
- Detune, spread, blend and auxiliary levels smooth over 15 ms. Count changes keep matched layer phases and fade arrivals and retirements. Starting phase and randomisation affect new notes and layers. Count one uses the original oscillator renderer without unison shaping. MIDI polyphony remains eight notes.
- The sub follows the played MIDI note independently of oscillator A. It offers Sine, Triangle and band-limited Square and restarts at a deterministic phase. Noise instances and note triggers use independent streams. A reopened noise-enabled preset reproduces its settings, with a fresh noise stream. Both sources enter the existing filter and amplitude envelope. Unison widens the voice before independent left and right filter states, with shared coefficient calculations. Mono hosts use the average of the lanes.
- Live A/B taps report the level-adjusted, panned oscillator banks before the other generators, filter, envelopes and velocity. A centred oscillator is mono. A stereo oscillator uses L/R capture and resets analysis history when the channel layout changes. The other three signal sources and independent Final meter remain available.

| Appended IDs | Native range | Default |
| --- | --- | --- |
| `oscA.unisonCount`, `oscB.unisonCount` | 1, 2, 3, 4 | 1 |
| `oscA.unisonDetune`, `oscB.unisonDetune` | 0 to 50 cents | 12 |
| `oscA.unisonSpread`, `oscB.unisonSpread` | 0 to 100% | 70% |
| `oscA.unisonBlend`, `oscB.unisonBlend` | 0 to 100% | 100% |
| `oscA.unisonPhase`, `oscB.unisonPhase` | 0 to 360 degrees | 0 |
| `oscA.unisonRandom`, `oscB.unisonRandom` | 0 to 100% | 0% |
| `sub.waveform` | Sine, Triangle, Square | Sine |
| `sub.octave` | -2, -1, 0 | -1 |
| `sub.level` | 0 to 100% | 0% |
| `noise.type` | White, Pink | White |
| `noise.level` | 0 to 100% | 0% |

v0.7.1 exposes 98 host parameters. It keeps the 81 v0.7.0 records and appends the 17 above in groups for A, B, Sub and Noise. Unison count maps to normalised values `0, 1/3, 2/3, 1` for counts `1, 2, 3, 4`. Higher counts require a backwards-compatible parameter strategy. Older patches load with one layer per oscillator and the sub and noise muted. Continuous targets are available to macros, with phase controls taking effect on new notes and layers. Matrix destinations are unchanged.

## Source layout and roadmap

v0.7.2 closed as experimental research. Phase Modulation, Ring Modulation, True FM and Hard Sync remain deferred. v0.7.1 remains the accepted production version. The [private research archive](https://github.com/DKL404/OSCIRA/tree/ce6d9c64cdeb89c58cef5f3f417de99c6d801ed5/Research/v072-advanced-synthesis) preserves the fixtures and measurements. The v0.8.0 Precision checkpoint is archived. The v0.8.1 interactive EQ design awaits approval. The proposed sequence after EQ is Starter Factory Presets (v0.8.2), Wavetable Synthesis (v0.8.3), Complete Factory Library (v0.9.0), Optimisation and Refinement (v0.9.1), and Commercial Release (v1.0). Multiband distortion and deferred synthesis research remain in the future backlog.

- `Source/PluginProcessor.*` and `Source/Parameters.*` handle the host and automation. `Source/SynthVoice.*`, `Source/Oscillator.*`, `Source/VoiceFilter.*`, `Source/Envelope.*`, `Source/Lfo.*`, `Source/Modulation.*` and `Source/Effects*` contain synthesis and effects logic.
- The editor, analysis, telemetry and preset code live in `Source/`. Portable state and local preset I/O are in `Source/PatchState.*`. Automated regressions are in `Tests/`, and the Phase Cut vectors are in `Assets/Brand/`.

Further factory collections, branded user storage and any new preset format are future work. Current release and planning records are in [PROJECT_STATUS.md](PROJECT_STATUS.md).
