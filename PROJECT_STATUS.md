# OSCIRA project status

Versions v0.1 through v0.6.1 were developed under the STRATUM name.

## v0.6 — Dark Precision production editor

- Replaced the fixed editor with a 720 × 480 to 1600 × 1050 resizable shell at a 1120 × 740 default. Added shared graphics, stepped and bipolar knob indicators, recessed value fields, and embedded Inter and IBM Plex Mono. Both OFL notices are included in the VST3 bundle.
- The synthesis page has DSP waveform and envelope plots, a draggable filter graph, and purple indicators for configured modulation ranges. The Modulation and Effects views reuse all existing controls and share the Dark Precision style.
- Preset search, categories, favourite filtering, navigation, Save and Save As use a local library. Project state embeds the parameters, preset name and category, and eight macro positions and mappings. Macro recall preserves the underlying saved parameter values without replaying gestures.
- Windows x64 Release configuration and build exited 0 with no warnings or errors. The CTest suite exited 0 (1/1). Coverage includes 69 two-way controls and balanced gestures, the filter graph, preset search and category/favourite filtering, macro and preset round-trips, v0.5 migration, all four editor pages at three logical sizes and four headless render scales, and bit-identical audio during editor open, resize, and close. Logs are under build-v06/.
- The two compiled VST3s produced a bit-identical reference MIDI render, and all 69 automation IDs match in the same order. Class IDs match v0.5. The v0.5 rollback SHA-256 remains A15D5ED6A7994369B75975BD9CA91DF07E180AC5AFF3EFE5ECF00F4E927D5AC2.
- Full-size production-editor renders are under build-v06/screenshots/. The fixture preset names and assignments shown in the images are review data.
- Deferred UI features include host-safe editor undo/redo, live phase animation, and the optional output meter. Filter response is a 48 kHz base-setting preview. Actual Windows monitor scaling and FL Studio loading, focus, gesture recording and project recall remain manual checks.

## Development roadmap — proposed, 29 November 2026

STRATUM's product direction combines sound creation, sound shaping and sound understanding. The approved Dark Precision identity and v0.6.0 production baseline remain in place. The initial FL Studio review informed this roadmap. Implementation is limited to the approved v0.6.1 usability work. The v0.6.2 technical direction is accepted for subsequent planning.

### Established requirements

- Preserve the 69 existing automation IDs and their order and the VST3 class IDs. Append parameters only when needed. Preserve project and preset migration, neutral legacy defaults and deterministic audio regressions.
- Keep v0.6.0 and earlier rollback builds. Use separate build directories for subsequent milestones.
- Maintain the 1120 × 740 Dark Precision design reference. Keep rendering and analysis work off the audio thread and ensure visuals do not change generated audio.
- Keep source private. The commercial workstream does not authorise public publishing or remote repository setup.

### v0.6.1 — Usability, accepted in FL Studio

- One proportional 1120 × 740 vector canvas, one row of eight macros, centred fitting when a host supplies a different aspect ratio, and scrollable preset and assignment lists. No saved scale selector shipped. Its host negotiation and persistence need validation before release as a feature.
- Macro buttons show counts and target-name tooltips. The assignment editor displays native-unit endpoints and supports adding, editing and removing targets without writing parameter values. Existing ranges, inverted mappings, gestures and recall are preserved. Custom macro names are deferred.
- Filter display uses the prepared host sample rate with a labelled 48 kHz fallback before preparation. Its steady-state model was compared against VoiceFilter impulses for bypass, low-pass, high-pass and band-pass at 32, 44.1, 48, 96 and 192 kHz, cutoffs from 20 Hz to 20 kHz, and Q from 0.5 to 8.
- Separate Windows x64 Release build in build-v061/ configured and built with exit 0 and no warnings or errors. CTest exited 0 (1/1), including all 69 gestures and bindings, macro and preset workflows, fitted canvas and transformed hit targets, numeric entry, filter gestures and editor lifecycle.
- Headless renders covered all four pages at 75%, 85%, 100%, 110%, 125% and 140%, and arbitrary wide/tall dimensions. Additional headless DPI renders tested 100%, 125%, 150% and 200%. Those checks were automated offscreen renders. The following bullets record the subsequent FL Studio acceptance report and its coverage boundary.
- Compiled v0.6.0 and v0.6.1 matched the reference MIDI render bit for bit. All 69 automation IDs and their order, and both VST3 class IDs, match. All five earlier rollback binary hashes match their recorded baselines. See build-v061/baseline.log.
- Production review renders are in build-v061/screenshots/. No v0.6.2 implementation or DSP expansion was started.
- **Manual FL Studio acceptance (reported 29 November 2026).** The user confirmed that proportional scaling, macro assignment, controls, and the other scenarios exercised in their acceptance run work correctly. Init is the only factory preset in v0.6.1 by design. The full factory library is planned for v0.7.
- **Coverage boundary.** The report did not enumerate every monitor/DPI combination, popup and tooltip placement, focus or automation recording scenario, or project reopen case. Treat individual cases outside the reported acceptance run as unconfirmed. The persistent scale selector remains deferred, and renamed plug-in project recall must be tested separately.
- The accepted v0.6.1 binary SHA-256 is 947C4C8A556941B8C1A039DBF2AF0E3F6DDB6CC02212119EC9E0FC86A1700FAF.

### v0.6.1.1 — Oscira, accepted in FL Studio

- Migrated by copying project inputs to C:/Development/OSCIRA and configuring a fresh x64 Release build in build-v0611/. The pinned JUCE clone is local to OSCIRA. Generated build files contain no references to the original project path. No project-level Git history existed in the original tree.
- The OSCIRA wordmark and original Phase Cut mark retain Dark Precision typography and the proportional canvas. The public name and vendor are Oscira. The outer bundle and inner module are both Oscira.vst3. Vector marks are in Assets/Brand and production renders are in build-v0611/screenshots/.
- Both VST3 class IDs and the 69 automation IDs and their order match accepted STRATUM v0.6.1. The matched render is bit-identical. The existing Strm, St01 and com.stratum.synth identifiers, STRATUM state root, stratumPatch key and .stratum preset format are retained.
- Release configure and build exited 0 without diagnostics. CTest exited 0 (1/1), including the existing scaling, automation and regression suite. The read-only legacy fixture check loaded an actual v0.6.1 .stratum preset and verified its UUID, favourite, macro position, assignment and underlying cutoff, including portable state recall.
- The use of the old STRATUM/Presets library continues without migration. Init remains the only factory preset. Consider a branded location, .oscira export, continued .stratum import, and safe UUID-based preset/favourite migration in v0.7.
- All six recorded STRATUM rollback binary hashes match, through accepted v0.6.1. The original project stays in C:/Development/STRATUM. The bundle was not installed during automated verification.
- **Manual FL Studio acceptance, reported 29 November 2026.** The user confirmed successful acceptance of the rebranding, installation, interface and functionality exercised. Phase Cut and the OSCIRA wordmark are approved as official product branding.
- **Coverage boundary.** The report did not enumerate individual older-project recall, rescan/cache, automation, preset/favourite, macro, DPI or save/reopen cases. Results for individual scenarios outside the reported run remain unconfirmed.
- Accepted Oscira binary SHA-256: 547578E3376FFACA0E07116EB9226F680092DC213DE06643A3115F918F9CE4D0. The active project is C:/Development/OSCIRA. C:/Development/STRATUM remains the historical backup.
- The private OSCIRA source repository was established at the accepted v0.6.1.1 checkpoint.

### Private OSCIRA repository

- GitHub repository: https://github.com/DKL404/OSCIRA. Authenticated verification confirmed DKL404 ownership, Private visibility, push access and main as the default branch.
- The accepted source baseline is commit `bc8387a93b8198fe371f3b00b791b2b844a8a312`, with annotated tag `v0.6.1.1`. The branch and tag were verified on GitHub. All 52 tracked files matched the tested source export, which built the Windows x64 Release VST3 and passed CTest 1/1.
- The pinned JUCE dependency and bundled font licence notices are tracked. The six historical rollback binaries remain outside the repository. v0.6.2 has not started.

### v0.6.2 — Dark Precision Live, visual review checkpoint

- Work is isolated on feature/v0.6.2-dark-precision-live from accepted main 264cb0fcae32df9906a99cccad62e808cf047462. The Windows x64 Release candidate and logs are in build-v062/. No release tag or merge was made.
- The final output tap follows the existing ceiling and reads samples without altering the audio. Processor-owned capture holds 16,384 stereo frames and uses lock-free producer atomics. Capture is disabled without a consumer request. The 786,592-byte per-instance allocation includes per-frame timestamp, stream and session metadata. The producer does not wait or allocate while processing.
- Overflow invalidates peak, hold, RMS and plot history, with recovery after contiguous samples arrive. An overload event survives a full queue through separate per-channel atomic publication. RMS warms up over 300 ms of contiguous data and settles to minus infinity during silence. Overload measures post-ceiling sample peaks only and cannot establish whether internal stages saturated.
- The 4096-point periodic Hann spectrum applies coherent gain correction and one-sided peak-amplitude calibration. Stereo combines the mean of channel powers. Bin spacing is sample rate divided by 4096 (11.72 Hz at 48 kHz). Hann resolution is wider than one bin because the main lobe spans about four bins between its first nulls. The measured half-bin loss was 1.42 dB. The unnormalised 20 ms scope retains actual amplitude, including partial bass cycles.
- The full CTest suite passed. The compiled accepted and candidate dry and all-effects renders matched bit for bit, as did candidate renders across inactive, meter and full-analysis capture modes. The 69 compiled automation IDs retained their order and both VST3 class IDs matched. The accepted Oscira and all six STRATUM rollback binaries were preserved.
- Headless profiling used 64-sample blocks with eight voices and all four effects through note release. One 48 kHz instance measured about 25 microseconds p95 callback time in all three modes. Three 192 kHz instances measured about 25 microseconds p95 per callback and 0.55 ms p95 for a combined Live analysis tick. Nominal runs recorded zero dropped frames. The separate prototype raster snapshot measured 8.3 to 9.6 ms p95. These are harness measurements. Production editor and FL Studio performance are pending.
- Both JUCE layout prototypes are rendered at 75%, 100% and 140% in build-v062/screenshots/. Option B uses wide stacked plots and remains the recommended layout. Screenshots use labelled illustrative signals. Production Live navigation, compact meter, visibility wiring, host lifecycle tests and manual FL Studio acceptance await the visual decision.

### v0.7.0 — Accepted and released

- On 29 November 2026 the product owner confirmed that all manual FL Studio tests passed. No numerical DAW measurements, hardware specifications or individual observations were supplied.
- The annotated v0.7.0 tag references exact accepted source commit abce8aa70acf35aeeeaa80ec2289ad0a66a5d0ea. This documentation-only acceptance record follows the tagged source on main.
- The full Windows x64 bundle is preserved at Backups/v0.7.0/Oscira.vst3. Its four files agree with the candidate and Backups/v0.7.0/SHA256.txt. Module SHA-256 CBFA44228BC9EE47ED65DA20ED5B1E420A7858483CB97CD976FB4ACC1BE97746. All previous recorded rollback hashes matched.
- Outstanding performance investigation: three individual callback deadline exceedances in the headless 192 kHz, 32-sample fixture. The final paired p95 gates passed. The headless outliers do not establish what happened in FL Studio.

### v0.7.0 — Expanded Waveforms and Shaping, manual acceptance checkpoint

- Oscillators A and B add Pulse, Folded Sine and Additive Organ on the existing continuous phase and ten-millisecond waveform crossfade. Legacy Sine, Saw, Square and Triangle retain exact compiled audio parity. All five Live taps, independent Final metering and Live Modulation remain available. The oscillator cycle preview uses the production renderer at 200 Hz and 48 kHz, with preview level fixed at unity. Purple Pulse width marks report the measured representative voice.
- The original 69 compiled VST3 parameter records, ordering, defaults, flags, step counts, choice texts and normalised conversions match v0.6.4. Both class IDs match. Twelve appended parameters make 81 total. Each oscillator gains expandedWave (Legacy, Pulse, Folded Sine, Additive Organ; default Legacy), pulseWidth (5–95%, default 50%), foldDrive (1–4x, default 1x) and organBlend (0–100%, default 0%). Each route gains expandedDestination (Legacy, Oscillator A Pulse Width, Oscillator B Pulse Width; default Legacy). The six continuous controls support macros and host automation.
- The unified selectors retain independent host lanes. An expanded override is audible while selected. Automation still updates the parked legacy value and resumes control when the override returns to Legacy. A selector gesture touches only changed lanes. Missing new state parameters reset to their explicit defaults on old-patch load, including over an instance using expanded waves, PWM and shape macros. The compiled host exported and restored actual v0.6.4 state and reproduced both compared renders exactly.
- PWM combines signed per-voice source contributions at the existing control cadence and interpolates at audio rate. A full route supplies 45 percentage points. Applied width remains within 5–95%. A route to an oscillator using another waveform stays configured and inactive. Phase and renderer selection never depend on telemetry. A telemetry observation point now uses its absolute sample within the split callback.
- Pulse subtracts two zero-mean Fourier-limited ramp banks, one shifted by duty. Band selection accounts for wrap and moving-edge velocity. The ramp difference applies DC correction and the duty-dependent gain bound. Band-limiting can produce expected overshoot above the mathematical step. Fold uses the triangular transfer, 129 drive slices of 512 phase points across nine harmonic bands and interpolation. Organ uses harmonics 1, 2, 3, 4, 6, 8, with soft coefficients 1/.40/.22/.10/.04/.025, bright 1/.18/.55/.32/.28/.22 and fixed normalisation 2.55. Partials taper between .405 and .46 of sample rate without renormalising.
- Static references used coherent pitches nearest 55, 440, 4186 and 8372 Hz at 44.1, 48, 96 and 192 kHz, seven shape points per waveform and independent Fourier coefficients with the documented harmonic taper. Peak pitch error used repeated waveform correlation at MIDI 33, 69, 96, 108 and 120 within valid range. Worst static residuals were -65.87/-55.80/-85.77 dBc for Pulse/Fold/Organ, partial errors .021/.230/.002 dB, pitch .056/.389/.211 cents, and worst steady DC 1.85e-9 full scale. Minimum-drive Fold peak error from sine was 4.73e-6. The 16x Fourier and low-pass reference used 30 Hz and 120 Hz moving-edge PWM, with intended sidebands retained. Residual was -57.74 dBc and the largest mean difference from that dynamic reference was 2.39e-6. Residual dBc is measured against total intended reference energy.
- Final Windows x64 Release built without compiler diagnostics. CTest passed 1/1 in 11.91 seconds. The compiled host verified dry and active effects/modulation renders, with the editor closed and attached, and all five Live selections against accepted v0.6.4. Production captures and preset, Live, telemetry, eight-voice and historical migration regressions passed. The v0.6.4/v0.6.3/v0.6.2 manifests and all older recorded rollback hashes matched.
- Paired headless profiling alternated three legacy and three expanded instances of the candidate at 48/192 kHz, 32/64/97 samples, eight voices, all four effects, long tails, Live and telemetry. The largest p95 increase was 14.1%, and p95 remained below half the block deadline in every case. There were three individual 32-sample deadline exceedances at 192 kHz and zero monitoring drops. Shared immutable tables are 2,586,624 bytes. Each oscillator object is 504 bytes, or 8,064 bytes for 16 oscillator objects per processor, including the table-plan caches. The audio callback allocates no new tables and takes no new locks. The full timing, spectral and parity logs are in build-v070.
- Production screenshots at 75/100/140%, all waveform controls, active PWM and each scoped/spectral oscillator signal are in build-v070/production-screenshots/. Original manual acceptance checklist. Exercise legacy and expanded recorded automation, simultaneous lane changes, active preset loads, macro mappings, transitions, both oscillator taps, all six scale targets and small-buffer multi-instance performance. Headless timings do not establish DAW performance.
- Deferred waveforms. Reverse Saw primarily reverses polarity while retaining saw harmonic magnitudes. Rectified Sine needs an explicit pitch convention. Digital Stepped needs a dedicated resolution and alias-control design. Fold Drive and Organ Blend matrix destinations, advanced LFO modes and v0.7.1 remain outside this release.

### v0.6.4 — Accepted and released

- On 29 November 2026 the product owner confirmed that manual FL Studio testing was complete and all tests passed. No numerical DAW measurements, hardware specifications or individual observations were supplied.
- The annotated v0.6.4 tag references the exact accepted source commit 46431f84ef76c82de399fa3012b6aca190ef2412. This documentation-only acceptance record follows the tagged source on main.
- The full Windows x64 bundle is preserved at Backups/v0.6.4/Oscira.vst3. All four files were verified against the candidate and Backups/v0.6.4/SHA256.txt. Module SHA-256 83D1FD34442236C85CAF37F77C38C16CC31805BC46E89DF59BD0AB8098BC5C1D. The v0.6.3 and v0.6.2 rollback manifests, accepted v0.6.1.1 module and six historical STRATUM modules also matched their recorded hashes.

### v0.6.4 — Advanced Signal Monitoring, manual acceptance checkpoint

- Live now selects Oscillator A, Oscillator B, Pre-FX, Post-FX or Final Output. Final Output is the default. Oscillator sources sum the existing level-adjusted mono samples across sounding voices before the filter, ADSR, velocity and amplitude matrix. Source selection is editor-local and does not change or route audible audio. Representative-voice modulation telemetry stays independent.
- Live reuses the existing waveform queue, 20 ms scope and 4096-point Hann spectrum. A source and session token rejects stale spans, and source changes immediately clear the selected history. Gap, warm-up, unavailable and valid silence remain distinct. Internal full-scale readings and plot-range exceedance are labelled without normalising capture. Internal full scale is a node reference. Final overload refers to post-ceiling sample peaks. Neither estimates true peak.
- The compact meter always measures Final Output. A separate 128-slot SPSC summary lane publishes per-channel maxima, squared energy and counts at approximately 5 ms boundaries. RMS uses 60 completed summaries, with sample-count weighting and about 300 ms history. Source changes preserve compact history. Final-selected detailed readings share the compact data. The detailed reset targets the selected source, while Return or double-click on the compact meter clears the independent Final latch.
- Against the v0.6.3 sample meter at common summary boundaries, maximum absolute linear error was 1.49e-8 for RMS and zero for peak and peak hold. At 48 kHz a transient was published at the first full 240-sample boundary (5 ms). Hold remained through 995 ms and began release after one second. Between completed summaries peak delivery can lag up to one 5 ms bucket, in addition to the editor refresh cadence.
- The four isolated oscillator waveform fixtures matched, muted oscillator monitoring yielded silence, and matched in-phase and opposite-phase voice fixtures produced peak 2.0 and 2.98e-15. Pre-FX and Post-FX matched with effects bypassed. The enabled-rack fixture showed different pre/post signals, an effects-only tail and genuine post-rack versus final ceiling differences. The spectrum cursor reads the nearest visible FFT bin without recomputing the spectrum. Optional Bands guides start off and have no patch or automation state.
- Release build in build-v064/ completed without compiler warnings. CTest passed. The compiled VST3 host verified each real selector value via Windows accessibility and confirmed exact audio parity against accepted v0.6.3 with monitoring off and for all five sources, including dry and all-effects plus active matrix fixtures. Both compiled class IDs and all 69 ordered automation IDs matched. The v0.6.3 and v0.6.2 bundle manifests, accepted v0.6.1.1 module and six historical STRATUM module hashes matched.
- At 192 kHz with three instances, 31/64/97-sample blocks, eight voices and all effects, callback p95 was 37.0 us closed, 37.4 us compact-only, 44.9 us across Pre-FX/Post-FX/Final and 45.2 us across Oscillator A/Oscillator B/Final. Mixed Live timer p95 was 1.28–1.47 ms and full-window snapshot p95 was 21.80–23.68 ms. No frames or summaries dropped. Isolated Final generation was 0.3 us p95 per 64 stereo samples. Mono tap callbacks measured 14.4 us Pre-FX and 14.5 us Oscillator A p95 with eight voices. The isolated 4096-point FFT and spectrum update took 57.3 us mono and 109.7 us stereo p95. These are headless measurements. See build-v064/production-profile.log for medians and maxima.
- Waveform capture remains 786,592 bytes per processor. The summary lane adds 7,344 bytes and oscillator scratch adds 1,024 bytes, plus small selectors and counters. The editor adds 1,584 bytes of fixed summary analysis state before controls and paint allocations. The existing FFT and waveform allocations are reused. Chunked capture metadata remains deferred.
- Production renders are in build-v064/production-screenshots/. Original manual acceptance checklist. Check all five sources, repeated active source changes, compact Final continuity, independent resets, hover and Bands readability at supported scales, project recall, long tails, sample-rate transitions, repeated editor reopening and small-buffer multi-instance playback.

### Provisional LFO trigger-mode enhancements

Existing LFO animations continue with no notes because the LFOs run globally and continuously. Preserve that behaviour. Future planning may consider a free-running mode retaining current behaviour, note retrigger, per-voice LFOs, transport phase synchronisation and one-shot operation. Assess architecture, compatibility and version allocation independently. These are outside v0.6.4.

### v0.6.3 — Accepted and released

- On 29 November 2026 the product owner confirmed readiness to proceed. This records overall manual FL Studio acceptance of Dark Precision Live Modulation. Individual checklist results and numerical DAW performance measurements were not reported.
- The annotated v0.6.3 tag references the exact accepted source commit eed906f1edf5bbee9b5ce70eb9d60bf120015a27. This documentation-only acceptance record follows the tagged source on main.
- The complete Windows x64 candidate is preserved at Backups/v0.6.3/Oscira.vst3. Its four files were verified against both the candidate and Backups/v0.6.3/SHA256.txt. Module SHA-256 5C3ECCF0969481F3056037D4D91C9559F70BC9B5964D486E2C67FB1E13851F5A. The v0.6.2 rollback manifest, accepted v0.6.1.1 module and six historical STRATUM modules also matched their recorded hashes.

### v0.6.3 — Dark Precision Live Modulation, manual acceptance checkpoint

- Live modulation overlays follow the selected render sample. The newest active trigger is representative, with hold through release, generation changes on retrigger or voice reuse, and fallback to the newest remaining voice. Note name and MIDI number are visible. Mint remains editable, subdued purple shows configured range, and solid purple shows effective values. Unavailable telemetry is distinct from a measured zero or idle voice.
- LFO phase, rate and output come from the DSP. Unrouted previews evaluate the copied phase, blend, edge and depth on the message thread. Matrix activity reports source-to-destination contributions before destination clamping. Duplicate or smoothing groups show one Shared reading and Linked followers. The applied cutoff, pitch and amplitude readings include destination combination, clamping and smoothing.
- Filter overlays use the applied coefficient, damping and mode blend. A frozen impulse test across four sample rates, three cutoff points, three damping values and four mode/mix cases measured a maximum absolute amplitude error of 2.45e-7. A live test verified simultaneous low-pass and high-pass weights during a mode transition.
- The 8-entry SPSC queue costs 3,392 bytes per processor, including producer staging. Eight observed voice records add 1,216 bytes of fixed payload, with small additional counters and envelope metadata. Snapshot size is 368 bytes. Editor fixed payload is approximately 1 KiB, including a displayed snapshot, coefficient cache and envelope readings, before text and paint scratch. No additional audio capture buffer is used.
- Display-only audio-thread work is limited to trigger and envelope-ramp metadata, demand and sample counters, sampling observed data at the eligible control tick and selecting the representative from eight voice records. Unrouted preview evaluation and filter curve work run on the message thread. The main curve reports frozen coefficients of a time-varying filter. At roughly 30 FPS a fast phase or brief stage can pass between observed points.
- Windows x64 Release in build-v063/ built without compiler warnings and passed CTest 1/1 in 10.19 seconds total. Compiled v0.6.2 and v0.6.3 renders matched bit for bit with dry output and with all effects plus active matrix routes, with the candidate editor closed and attached. The processor fixtures also compared requested versus disabled telemetry while changing active routes. Both compiled VST3 class IDs and the ordered 69 automation IDs match. Earlier rollback hashes and the v0.6.2 rollback manifest match.
- Two headless runs at 96 kHz and 64 samples used three simultaneous editors on Live, Synthesis and Modulation, eight voices and all four effects per instance. Per-callback median 27.2–27.3 us, p95 29.6–47.6 us and worst observed 511.3 us. Combined timer p95 was 0.78–1.01 ms and combined full-window snapshot p95 was 22.82–25.84 ms. No audio frames or telemetry snapshots dropped. Timers include JUCE and patch work, and raster snapshots include allocation. This does not establish FL Studio CPU or underrun performance.
- Production screenshots driven by rendered audio are in build-v063/production-screenshots/. Original manual acceptance checklist. Check existing v0.6.2 session recall, tempo and transport, chords, releases, retriggers, shared routing, active automation and filter gestures, Live monitoring, editor lifecycle, common scales and multiple-editor CPU. Keep main on accepted v0.6.2 and defer merging and release tagging.

### Proposed expanded roadmap

These allocations are provisional and supersede earlier proposals where they overlap. Only v0.6.3 work is in scope for this branch.

- **v0.6.4, Advanced Signal Monitoring.** Reuse the analysis infrastructure for individual oscillator sources, pre-FX and post-FX monitoring, source selection and frequency-band guides.
- **v0.7.0, Expanded Waveforms.** Investigate variable-width pulse, reverse saw, folded and rectified sine, additive organ-style and digital stepped waveforms, adjustable shaping and pulse-width modulation. Preserve legacy selections, IDs and sounds.
- **v0.7.1, Unison and Oscillator Expansion.** Investigate configurable unison count, detune, spread, phase distribution, sub oscillator and white and pink noise. Prefer reusable unison to separate Super Saw and Super Square algorithms where practical. Assess stereo design, gain normalisation, CPU and polyphony.
- **v0.7.2, Advanced Synthesis.** Independently assess FM, phase modulation, hard sync and ring modulation.
- **v0.8.0, Advanced Distortion.** Product-owner priority. Retain soft clip and investigate tube and tape saturation, hard clipping, wavefolding and bitcrushing, with drive, tone, bias, mix and output, pre/post filtering, algorithm-appropriate visuals, oversampling and alias control.
- **v0.8.1, Interactive Parametric EQ.** Investigate six bands, frequency, gain and Q, multiple filter types, response nodes and a spectrum overlay.
- **v0.8.2, Multiband Processing.** Investigate a three-band crossover, independent distortion, per-band drive, mix and gain, solo, mute and bypass, and phase and reconstruction accuracy.
- **v0.8.3, Wavetable Synthesis.** Plan independently. Investigate built-in collections, band-limited playback, smooth interpolation, position modulation, 2D and 3D visuals and possible user imports or creation.
- **v0.9.0, Factory Preset Library.** Schedule the comprehensive library after the major sound-engine expansions. A starter collection may be considered sooner. Retain read-only factory presets and Save As.
- **v0.9.1, Optimisation and Refinement.** CPU and memory, capture metadata, multi-instance performance, advanced analysis, interface usability, stability, compatibility and commercial readiness.
- **v1.0, Commercial Release.** Installer, distribution, documentation, licensing and trademark review, release QA and commercial packaging.

### v0.6.2 — Accepted and released

- The product owner reported manual FL Studio acceptance on 29 November 2026 and approved progression. The report did not enumerate individual host scenarios, hardware, CPU values or numeric measurements. The detailed manual checklist below remains the original acceptance plan, with individual results unreported.
- The accepted source is commit `c7f4d352b51f97e8d8b8c454e741bd5dca0ba01f` on feature/v0.6.2-dark-precision-live and is tagged `v0.6.2`. The acceptance record is a documentation-only commit after the tagged source.
- The complete accepted Windows x64 VST3 bundle is preserved at Backups/v0.6.2/Oscira.vst3, with per-file hashes in Backups/v0.6.2/SHA256.txt. The module SHA-256 is `0F8EE59DB4898F6C126D9AF4035150C34CE12AD27302090BA74EE2406CAAABF7`. All four bundle files match the validated build copy. The accepted v0.6.1.1 module and six earlier STRATUM rollback modules also matched their recorded hashes.

### v0.6.2 — Production integration and manual FL Studio acceptance checkpoint

- Option B is in the production editor. The Live tab shows an unnormalised, triggered 20 ms stereo scope above the taller 4096-point spectrum, with a shared vertical peak, 300 ms RMS and hold meter. Live identifies Final Output / Post-Ceiling and distinguishes waiting, RMS warm-up, gap recovery, valid silence and monitoring. Sample overload is latched by channel and can be reset from the Live page.
- The compact meter shares the same message-thread analysis results on every page. It skips scope and FFT calculations outside Live. Hiding or closing the editor releases capture demand. Switching pages clears the plot history, and a stopped stream invalidates displays instead of holding old measurements. Ancestor visibility is also checked by the existing 5 Hz editor timer.
- Build-v062 Windows x64 Release configured, built without compiler warnings, and passed CTest 1/1 (10.48 s total). The production tests exercised actual JUCE editor peers, tab transitions, hide/show, reopen, overload reset and sample-rate transitions. The compiled candidate and accepted v0.6.1.1 produced exact dry and all-effects render matches. Production monitoring and the headless analysis modes also produced exact sample-bit matches. Both VST3 class IDs and all 69 automation IDs in order match. The accepted Oscira and six STRATUM rollback hashes were verified.
- FFT fixtures measured -6.02 dBFS for a 0.5-amplitude bin-centred mono or anti-phase stereo sine, -9.03 dBFS for a tone on one stereo channel, and -7.44 dBFS for the half-bin case. The 0.5/0.25 constant stereo RMS fixture measured -6.02 and -12.04 dBFS. DC, Nyquist, silence, drop recovery, bass scope behaviour and 44.1 to 192 kHz fixtures passed. Overload is a post-ceiling sample-peak check. It does not measure inter-sample peaks or certify upstream headroom.
- The queue holds 131,072 bytes of audio and 655,360 bytes of per-frame metadata and padding, plus 160 bytes of cursors and queue state, for 786,592 bytes per processor. Typical analysis buffers account for roughly 232 KiB at 48 kHz or 628 KiB at 192 kHz per active editor, before FFT backend, component and rendering overhead. These estimates use vector element counts and exclude allocator overhead and retained capacity.
- A future sample ring plus bounded chunk-descriptor ring could carry sequence, stream, demand session, rate and channel layout once per contiguous span. Short or variable buffers could exhaust descriptors before sample slots. Publication would need to cover sample wrap, drops, session changes and stream resets coherently under concurrent reads. Retain the verified per-frame queue for this release. Revisit descriptor sizing and publication tests if dense-project memory warrants it.
- Two production-editor harness runs covered editor closed, compact meter and Live, using 64-sample blocks with eight voices, all four effects and long tail settings. At 48 kHz, one Live editor measured 36.5–43.1 us p95 per callback, 0.45–0.51 ms for timer dispatch and 5.40–6.13 ms for a Live region snapshot. At 192 kHz, three Live editors measured 42.6 us p95 per callback, 1.31–1.43 ms for the combined timer dispatch and 15.93–17.67 ms for all three region snapshots. No frames dropped. Timer dispatch includes JUCE overhead and can include the patch timer. Snapshot time includes raster allocation. See build-v062/production-profile.log for both runs and all medians and maxima. In-host FL Studio performance remains untested.
- Production screenshots in build-v062/production-screenshots/ use captured oscillator and effects output. Live is rendered at 75%, 100% and 140%, and the compact meter is shown on Synthesis, Modulation, Effects and Browser.
- Original manual acceptance checklist. Check existing project recall and automation, all editor tabs and the compact meter, DPI and host-imposed resizing, stopping and restarting audio, hide/reopen, multiple instances, and FL Studio CPU and underruns at small buffers. Preserve main and defer the release tag until acceptance.

### v0.6.2 — Approved direction and future monitoring scope

- Start with final stereo output meters, oscilloscope capture and FFT spectrum. Use demand-gated, preallocated audio capture, bounded analysis outside the audio callback, and cached plots at about 30 FPS. Publish compact phase and voice snapshots for the modulation layer.
- Investigate 4096 samples as the initial spectrum mode with labelled dBFS, log frequency, Nyquist-aware limits, time-based smoothing and measured calibration. Peak hold and band shading are follow-on UI options.
- Define final output after the ceiling, post-effects before the ceiling, and pre-effects as the summed voice output. Only add voice-source taps after profiling. Oscillator A, B and combined sources would sum contributions across active voices before filtering and voice gain, with explicit level labelling.
- Proposed modulation display: shared phase per LFO and a labelled representative voice for ADSR and live cutoff, with stable voice-selection and tail rules. Distinguish base setting, configured range and observed value. Retain the static DSP waveform as a display mode.
- Exploratory: live oscillator and harmonic modes, per-voice ranges, larger FFTs for low frequencies, optional 60 FPS, and phase-scope visualisation. Check closed, hidden and visible editor costs before expanding.

### v0.7 — Factory presets, proposed

- Build an original read-only library across Bass, Sub Bass, Leads, Pads, Keys, Plucks, Arpeggio-ready, Atmospheres, Textures, Sound Effects and Experimental. Give musical patches intentional performance macro assignments and allow Save As to create independent user presets.
- Review and expand the library after the v0.8 engine work.

### v0.8 — Advanced sound shaping, exploratory scope

- Preserve legacy distortion and investigate distinct clipping, tube/tape, foldback, wavefolding, bitcrushing, rectification and fuzz algorithms. Design an accurate transfer-curve display where meaningful. Characterise aliasing, oversampling latency, DC, level matching and legacy bypass before adding automation.
- Evaluate a genuine six-band parametric EQ with independent band state, frequency, gain and Q, bell/shelf/pass modes, a combined response graph and optional spectrum overlay. Compare chain placement and test bypass identity, filter response and automation.
- Treat optional three-band distortion as a separate follow-on until crossover reconstruction, phase, latency, gain staging and worst-case CPU have been measured.

### v0.9 — Analysis workspace, exploratory scope

- Evaluate a dedicated Analysis tab using the shared capture and plotting infrastructure. Candidate views include spectrum, oscilloscope, stereo field and correlation, band energy, and peak/RMS meters.
- Require CPU and memory profiling, stability and cross-DAW checks before release.

### Commercial readiness — parallel planning

- Plan a private GitHub repository and source backup, versioned releases, dependency and licence audit, JUCE commercial terms verification and STRATUM trademark availability investigation.
- Plan an original preset library, Windows installer, code signing, user documentation, demo, independent beta testing and commercial release preparation. No public repo or source publication is authorised.

## v0.5 — Effects engine

- Added Distortion, Chorus, Delay and Reverb in a fixed rack before the existing output ceiling. Each effect owns its DSP state and its parameter IDs so stage order can change in a future release. The Effects tab uses amber controls with independent enable and mix.
- Distortion uses 2× FIR oversampling with locally aligned wet and dry paths. At 48 kHz, a 9 kHz sine driven at 30 dB produced a 21 kHz alias 21.6 dB lower than base-rate saturation, relative to the fundamental. Output trim, tone and partial mix passed automated checks.
- Delay uses the shared host tempo, interpolated taps, crossfaded time changes and feedback capped at 85%. Reverb uses a damped eight-line feedback network with independent room size and decay. Delay and reverb bypass fades their input sends, lets existing tails decay, and retires inaudible tails.
- Windows x64 CMake configuration and Release build exited 0 with MSVC 19.52.37029 and Windows SDK 10.0.28000.0. Final logs contain no warnings or errors. The produced VST3 has an AMD64 binary and v0.5.0 manifest. See build-v05/configure.log and build-v05/release.log.
- CTest exited 0 (1/1). Coverage includes mono and stereo behavior, chorus width and modulation rate, delay timing and feedback, synced BPM changes and fallback, reverb room size, damping and decay at 32, 44.1, 48 and 96 kHz, tail continuation and retirement, automation smoothing, state recall, and existing synthesis and modulation regressions. See build-v05/test.log.
- The compiled VST3 exposes 69 automatable parameters. All 46 v0.4 automation IDs retained their order, and both VST3 class IDs match v0.4. The compiled v0.4 and bypassed v0.5 bundles rendered the same eight-note MIDI sequence bit for bit. v0.4 states recall with all effects bypassed in fresh and previously edited instances. See build-v05/baseline.log.
- At 48 kHz, eight sustained voices rendered 8 seconds in 0.079 seconds bypassed and 0.153 seconds with the full rack enabled. A further 4 seconds after note-off took 0.0013 seconds bypassed and 0.035 seconds with long effects tails. The rack test used 1.6 s delay, 85% feedback and 12 s reverb. These are headless timing measurements.
- The v0.4 rollback bundle remains in build-v04/. Its binary SHA-256 matches the pre-change baseline. The user reported that v0.5.0 passed all 26 FL Studio validation checks.

## v0.4 — Modulation engine

- Added two shared LFOs with sine, triangle, sawtooth and square, independently adjustable rate, global depth and phase, plus Free and Host Sync clocks. Host Sync uses 15 straight, dotted and triplet divisions and handles missing BPM without resetting phase. Sample-and-hold is deferred.
- Added four signed routes from either LFO or either ADSR to cutoff, either oscillator's pitch or amplitude. Route weights crossfade and destination values interpolate between control ticks. The graphite-and-mint Modulation tab shows waveform previews with purple accents and separates LFO Global Depth from each Route Amount.
- The processor generates shared LFO data on an eight-sample grid using fixed storage. Voices use independent envelope values. Pitch modulation changes the oscillator's phase increment without resetting phase and keeps the existing anti-aliasing path.
- Windows x64 CMake configuration and Release build both exited 0 with MSVC 19.52.37029 and Windows SDK 10.0.28000.0. Final logs contain no warnings or errors. See build-v04/configure.log and build-v04/release.log.
- CTest exited 0 (1/1). The full suite checked all four routes with eight voices at 32, 44.1, 48 and 96 kHz, block size and MIDI timing, LFO shape/rate/phase, beat divisions, mock host tempo changes and fallback, automation smoothing, signed routing, state recall and editor bindings. The oscillator, filter, ADSR and MIDI regressions passed. In a headless run at 48 kHz, eight seconds of audio rendered in 0.108 seconds. See build-v04/test.log.
- The compiled VST3 exposes all 46 automatable controls. The v0.3 baseline comparison exited 0 and verified the original 22 VST3 automation IDs in the same order. v0.3 presets load with routes off, and the disabled matrix matched the v0.3 signal path sample for sample in the automated reference render. Class IDs match across versions. See build-v04/baseline.log.
- Verified the AMD64 v0.4.0 bundle in build-v04/. The v0.3.0 bundle in build-v03/ is available for rollback and its binary SHA-256 matches the pre-change baseline.
- The user reported that v0.4.0 passed all 16 FL Studio validation checks.

## v0.3 — Filters and envelopes

- Added a per-voice state-variable filter with bypass, low-pass, high-pass, band-pass, cutoff, resonance, and bipolar filter-envelope depth. Filter drive is deferred.
- Added independent amplitude and filter ADSRs to the eight dual-oscillator voices. The graphite-and-mint editor now has filter and envelope panels. All 22 controls support automation and state recall.
- v0.2 preset migration restores oscillator settings and defaults to filter bypass and the original amplitude contour. Automated tests matched the original signal path after recall into fresh and previously edited instances.
- Windows x64 CMake configuration and Release build both exited 0 with MSVC 19.52.37029 and Windows SDK 10.0.28000.0. No warnings or errors were reported. See build-v03/configure.log and build-v03/release.log.
- CTest exited 0 (1/1). Coverage includes filter response and resonance sweeps at 32, 44.1, 48 and 96 kHz, ADSR timing and early note-off, overlapping and eight-voice playback, editor controls, state migration and recall, the original oscillator regressions, and automation flags for all 22 controls. See build-v03/test.log.
- Loaded both compiled modules and matched the ten oscillator VST3 automation IDs. The bundle class IDs also match. See build-v03/baseline.log.
- Verified the separate AMD64 v0.3.0 bundle in build-v03/. The v0.2.0 bundle in build/ remains available for rollback, and its binary SHA-256 matched the pre-change baseline.
- The user reported that v0.3.0 passed all ten FL Studio validation tests.

## v0.2 — Dual oscillators

- Two phase-continuous oscillators per voice, each with sine, sawtooth, square and triangle, plus octave, semitone, fine tune and volume.
- Ten automatable controls with state recall and a graphite-and-mint editor with a dedicated mixer.
- Eight MIDI voices, velocity response, attack and release, and the original VST3 identifiers retained. A defaults to full-level sine and B defaults to muted.
- CMake x64 configuration exited 0 with MSVC 19.52.37029 and Windows SDK 10.0.28000.0. See build/configure-v02.log.
- The Release build exited 0. The final log contains no compiler warnings or errors. The bundle contains an AMD64 binary and a v0.2.0 manifest. See build/release-v02.log.
- CTest exited 0 (1/1). Checks covered all waveform shapes, attenuation of a folded harmonic, pitch calculations, ramping, MIDI timing, velocity, eight simultaneous notes, stereo output, release, two-oscillator mixing and parameter state recall. The test loaded the compiled VST3 and verified the MIDI input bus and the ten controls' automation flags, step counts and defaults. See build/test-v02.log.
- FL Studio v0.2 scanning, editor appearance in the host, host automation, older session loading and listening tests are pending.

## Previous milestone

The Windows x64 Release VST3 built successfully. The user confirmed FL Studio loading, Piano Roll MIDI and audible polyphonic sine output.
