# OSCIRA Precision v0.8.3 wavetable feasibility

This is a standalone Windows x64 Release research target. It does not link the plug-in or change its parameter layout, audio path, UI or installed bundle. The parent is the v0.8.2 acceptance documentation commit. The exact accepted audio module is tagged precision-v0.8.2-accepted.

## Proposed production scope

Provide an independent wavetable mode on each oscillator with six original procedural banks, position, existing oscillator tuning and gain, four existing modulation routes, the existing unison layer count, and macro support. Retain the 49-sample latency, both Precision class IDs and the 136 existing instrument parameter records. User import, editing, extra warps, FM, ring, sync, more unison and broader effects changes remain out of scope.

### Parameter contract proposal

Append the following records in order with a new version hint. Existing integer and choice ranges are frozen.

| # | Proposed ID | Type and mapping | Default |
|---:|---|---|---|
| 137 | oscA.wavetableMode | Bool, existing waveforms or wavetable | Off |
| 138 | oscA.wavetableBank | Choice in published bank order | Copper Morph |
| 139 | oscA.wavetablePosition | Continuous linear 0–100% | 0% |
| 140 | oscB.wavetableMode | Bool, existing waveforms or wavetable | Off |
| 141 | oscB.wavetableBank | Choice in published bank order | Copper Morph |
| 142 | oscB.wavetablePosition | Continuous linear 0–100% | 0% |
| 143–146 | route1.wavetableDestination through route4.wavetableDestination | Inherit, Oscillator A Position, Oscillator B Position | Inherit |

Bank order is Copper Morph, Prismatic Steps, Hollow Glass, Vowel Current, Alloy Shimmer, Cloud Fold. Do not add choices to a released bank parameter in place. Extend later through a versioned selector if necessary. On recall, explicitly fill missing fields with these defaults even into an edited instance. An explicit route choice supersedes the retained legacy or PWM destination. Route destinations and waveform settings are parked when the target uses the other mode. Macro position eligibility applies only to the continuous position parameters.

Use the current signed amount and source conventions, with ±100% amount initially scaled to ±50 percentage points of position before summing and clamping. LFOs retain their existing polarity. Envelopes retain the existing unipolar shape and signed route amount. Smooth the effective position at audio rate between modulation updates. A short 2–5 ms ramp is a proposal requiring a modulation bandwidth check. The base position can be a macro target. Use the existing representative-voice telemetry for applied position, independent of configured range markers.

### DSP integration

Reuse the oscillator phase accumulator and existing pitch and gain trajectories for legacy and wavetable readers. The settled mode-off path should use the existing legacy branch without extra lookup or state changes. The unison satellites share immutable cycle tables and retain independent phase, detune and stereo weight. Position is computed per voice and oscillator and shared among its satellites. Select tiers from the actual pitch-adjusted phase advance, with a conservative upper bound over each transition segment. Use a bounded phase-coherent output fade for bank and mode changes, with at most two active readers and a coalesced pending target. A harder integration case is a rapid upward pitch step that makes a previous tier unsafe. Qualify its transition and bound frequency movement rather than keeping a dangerously bright old tier.

Generate zero-DC periodic cycles from original complex harmonic recipes at build time or off the audio thread. Align the fundamental phase and retain deliberately moved upper-partial phases. Taper upper partials for each tier. The prototype uses 14 roughly half-octave tiers and interpolates adjacent safe tiers below 0.45 times sample rate, with a fade approaching the fundamental limit. Use a single peak trim per family, preserving gain trajectories between frames. Immutable table bytes can be shared across plug-in instances. Production should retain only the cycle payload and metadata, leaving the analytic spectra and generator out of the render process. The prototype models one audio thread and preallocated per-lane states. Production state size and sharing lifetime still need a compiled audit.

The oscillator tap should continue to report the actual oscillator output before filter, envelope and velocity. Sub, noise, EQ, Pre-EQ and the final meter retain existing signal locations. A local selector can switch between legacy controls and wavetable selection, position, stacked frames and a current cycle. Cache projected stack paths by bank, sample-rate preview and scale. Repaint only the current cycle and applied marker at a bounded UI rate. The concept shows actual cycle samples exported from the prototype. Production hit targets, keyboard access and transforms need checks at all six scales.

## Reproduction

From this directory, configure CMake with Visual Studio 18 2026 and `-A x64`. Build Release. Run `WavetableFeasibility.exe <output-directory>` and redirect standard output to an external CSV. The executable compares 256, 512, 1024 and 2048 maximum cycle sizes and linear and cubic phase reads, with shorter power-of-two cycles at lower tiers. Frame read interpolates linearly between stored cycles. The independent reference sums the complex partials directly instead of using table generation or phase interpolation. Coherent spectral probes quantise frequency to a whole number of cycles, while the waveform-error sweep uses the exact listed MIDI pitches. An additional 4x analytic reference uses a centred Blackman-windowed sinc to decimate. That residual includes the reference response near Nyquist and should not be read as isolated alias power.

Run `RenderConcept.ps1 -Frames <output-directory>/frames.csv -Output <local-html>` for the interactive view. WAVs cover six banks with static positions, slow morphs, fast modulation, chords and stereo unison. They use a common render gain. Generated WAVs, frame CSV and timing logs stay outside Git.

For the accepted baseline, use the existing v0.8.2 Windows test executable with `--eq-bench <accepted-module> 2 single`, `serial`, `variable` and `memory`. Its full plug-in processing includes the effect rack and Live monitoring. The research benchmark separately renders 64 wavetable lanes (two oscillators by eight notes by four unison layers), stereo weights, modulated position and small pitch changes. Mode 1 uses a single bank per oscillator and mode 2 evaluates simultaneous bank transitions. The baseline uses its existing documented fixture, so the timings are separate measurements rather than a measured end-to-end change.

## Proposed integration gates

- At least -70 dBr worst-case stationary waveform null and -70 dBc coherent off-harmonic bins on the published matrix. This bounds lookup images and limits a single concentrated interpolation error to a small fraction of the intended signal. Require absolute DC below 1e-5 FS, less than 0.1 cent measured pitch error and less than 0.1 dB error on significant harmonic amplitudes. Compare to the intended tapered spectra. Positions need to sound musically useful and remain finite independently of a mathematical recipe fit.
- At least -65 dBr against a band-matched oversampled reference in high-rate motion tests. Separately report base-rate phase/position interpolation error and off-band energy. Intended modulation sidebands belong in the reference. Maintain continuity at tier, mode, bank and recall boundaries. Stress stealing, retrigger, active recall, independent unison and mono fold-down in the integrated host.
- Match the accepted compiled instrument with wavetable modes off, including sample-exact deterministic audio, old normalised automation, all 136 records, state, maps and original latency. Use fixed-seed diagnostic noise for parity and preserve normal release seeding.
- Retain the current +10% relative p95 legacy bound, the current active callback budgets of 65% at 44.1/48 kHz and 80% at 96/192 kHz for the qualified host fixtures, and report individual and serial-group misses. Run maximum unison, both oscillators, effects, all routes and monitoring together in the next integration gate. Record runtime shared and private memory as well as mapped data. Hold the integrated candidate if the gates fail.

## Measured results and recommendation

The final Windows x64 Release research build succeeded with no compiler warnings. The 2048-sample maximum with cubic phase interpolation was the first tested option to pass the proposed stationary gates. The worst table-read residual over four rates and MIDI 28/60/84/108/120 was -73.25 dBr. The 1024 cubic variant reached -53.84 dBr and 2048 linear reached -44.92 dBr in the same worst-case sweep. Maximum cubic DC at the selected size was 2.74e-9 FS and the worst peak was 0.90065 FS. Coherent off-harmonic energy reached -74.08 dBc and the worst fundamental amplitude error was 1.03e-5 dB. The tier-boundary delta was 7.61e-11 FS for the tested neighbouring pitches. The worst 4x-reference motion residual was -82.91 dBr. The four-rate tests include a 440 Hz stress trajectory beyond the current host LFO range.

Seventeen frames are adequate to present the author-defined keyframes in the prototype. The smooth continuous recipe comparison is separate from reader error. Prismatic Steps measured -19.91 dBr at 17 frames and -28.10 at 33, and Alloy Shimmer measured -27.54 and -37.26. Listen before freezing their timing and consider fewer rapid recipe changes or a denser frame layout for those banks only. The six-table, 17-frame 2048 configuration uses 3,342,336 bytes of shared cycle payload. The benchmark uses a fixed 64-lane state per isolated instance and allocates no cycle data inside its render loop. The separate accepted compiled host measured 154,247,168 bytes of warm private process memory. That is a process baseline, and integrated wavetable private memory is unmeasured.

| Workload | Isolated cubic p95 | Isolated cubic bank-change p95 | Accepted v0.8.2 full-host p95 |
|---|---:|---:|---:|
| 44.1 kHz / 256, one instance | 512.0 µs | 1047.3 µs | 380.1 µs |
| 44.1 kHz / 256, three serial instances | 1477.1 µs | 3028.4 µs | 1138.6 µs |
| 48 kHz / 64, one instance | 128.1 µs | 165.7 µs | 94.1 µs |
| 48 kHz / 97, one instance | 196.9 µs | 249.9 µs | 135.3 µs |
| 96 kHz / 64, one instance | 119.8 µs | 178.2 µs | 95.2 µs |
| 192 kHz / 32, one instance | 30.4 µs | 64.0 µs | 50.5 µs |

The isolated cubic run missed 1/3000 deadlines at 96 kHz/64 and 2/5000 at 192 kHz/32. The accepted full-host baseline missed 19/100,000 at 192 kHz/32. The separate three-instance groups recorded no misses in either fixture. The isolated prototype replaces no legacy DSP and includes neither effects nor plug-in monitoring in its callback, so the two columns cannot establish an incremental CPU cost. Keep the legacy extreme-buffer investigation on the v0.9.1 backlog and investigate any additional misses under the same compiled workloads.

Recommend advancing only to a bounded opt-in integration candidate after review. Use the 2048 cubic bank, sparse per-oscillator transitions, and a shared position trajectory across unison satellites. At the next checkpoint, qualify full-host performance, sample-identical legacy-off renders, MIDI pitch error, independent harmonic amplitudes, voice stealing, retriggering, active patch recall, mono fold-down and six-scale interaction. No production parameter, UI or rendering changes were made during feasibility.
