# OSCIRA Ring sideband feasibility checkpoint

Recommendation B. Defer Ring from v0.7.2 alongside Phase Modulation, True FM and Hard Sync. The exact sine solution works. The bounded complex-wave prototype fails residual and native kernel time gates. Retain option C for a separately scoped future research milestone. No production or published parameter changes were made.

## Evidence retained

The previous Ring native screen had 12 control passes and 8 high-tuning failures across 44.1, 48, 96 and 192 kHz. Its independent 16x and 32x references agreed. The prior 392 in-budget modelled static passes stand for their existing reference conditions. See build-v072/ring-gate, build-v072/qualification and build-v072/pm-2x. The strict summed-input cap can suppress a valid difference when both fundamentals alone exceed the input budget. Removing either fundamental removes that difference.

## Reproduce

This directory contains the isolated native CMake project. Configure with Visual Studio 18 2026 and -A x64, then build Release. Invoke OsciraRingSidebands.exe with no arguments for the spectral CSV, --timing for the native timings, or --transitions for the static sine fade fixture. The earlier wider transition trial is preserved in wide-taper-spectrum.csv; the current source uses the narrower taper.

## Architecture and references

Derive the two branches from instantaneous real carrier and shared modulator phase trajectories. Sine uses one pair. Complex inputs use up to eight positive-frequency partials per oscillator and complex powers of each phase. Each pair contributes to the real difference and sum separately. The renderer applies a smoothstep gain from unity at 0.49 Fs to zero at 0.50 Fs to each candidate product frequency, using signed local unwrapped phase increments. Input harmonics have an independent taper from 0.42 Fs to 0.45 Fs in both reference and prototype. Dynamic trajectories use coherent sinusoidal pitch modulation, moving Pulse duty, and a periodic saw-to-sine coefficient crossfade. Step estimation is centred on the known fixture trajectory. Native accumulator integration, causal control interpolation, arbitrary automation and the real oscillator renderer remain unverified.

Independent sample-rate references multiply the real Fourier waveforms with up to 64 source harmonics per input at 16x and select the coherent base-band bins before decimation. Repeat the original above-Nyquist fixture at 32x. The reference retains legitimate in-band sum and difference terms. Apply the same exact steady-state 5 Hz DC-blocker transfer to the two spectra. The residual is total complex in-band error normalised by intended reference power. It includes intended energy omitted by the harmonic cap as well as alias-related error. The intended projection column measures the component of output aligned with the reference, separately from this residual. The original above-Nyquist sine fixture has a known isolated folded bin and permits a direct alias measurement. No adaptive reduction in layer count, production oversampling or added host latency.

A hybrid could bypass pair expansion where an input's occupied spectrum is independently proven safe, with headroom for moving edges and controls. One future model is a safe base-rate product plus correction only for risky sum pairs, with explicit bounded counts and control-transition testing; that model has not been validated. Existing in-budget multiplication with a stricter input cap must retain its explicitly documented reference rather than being scored as a full product.

## Results

At 48 kHz, 13828.125/9234.375 Hz retained its 4593.75 Hz difference at 0.500163346 peak and the 23062.5 Hz sum. The wider 0.45-0.50 Fs product taper attenuated the legitimate sum and failed at -6.60 dBc. The 0.49-0.50 Fs taper passed after retaining the sum. At 15000/12000 Hz, the 3000 Hz difference remained 0.500162948 peak and the 27000 Hz sum did not fold back to 21000 Hz. Measured fold-bin amplitude was 1.53e-14 FS, at the numerical floor for this fixture. Both difference amplitudes match their reference well within 0.5 dB. The 16x and 32x reference checks agree for the reported high fixture.

Six ordered representative pairs, four rates, three tunings and two control conditions yielded 144 rows. All 24 sine/sine rows passed. Overall 72 rows passed and 72 failed (40 steady, 32 dynamic failures). The worst steady row was Pulse/Square at 44100 Hz, 172.266/118.433 Hz, -9.920 dBc and -0.942 dB intended projection. The worst dynamic row was the same pair and rate at -10.604 dBc and -0.800 dB intended projection. Failures include harmonics lost by the eight-partial cap. The test is not an independent qualification of the actual waveform tables, clipping/bounds, production PWM or the full 49-pair matrix.

The isolated 15 ms sine activation and retirement fade had peak residual 4.23e-14 FS against an analytic causal one-pole reference. Its direct dry samples matched in 1877/1877 comparisons in the harness. This does not validate bit parity of compiled plug-ins, stereo/editor lifecycles or arbitrary note, patch, unison and waveform transitions.

## Native screen and footprint

The fixed bound is 64 harmonic interactions or 128 sum/difference contributions per carrier lane and sample. With up to four A layers plus a primary, eight notes and one shared B per note, that is 2560 pair products per sample before skipping zero terms. One B and up to five carrier phase evaluations per voice/sample feed compact harmonic powers. Partial generation adds further work, particularly moving Pulse coefficients. Coefficients and layers are prepared or held in bounded state, and the dry route can skip the wet kernel in an eventual integration. The harness uses a 65-entry complex-double scratch container per operand to share code with the offline reference (about 1 KiB per operand). A native production sketch with 8 complex-double slots per A/B stream is 768 bytes per voice or 6 KiB across eight voices, plus blocker histories, optional table and phase state. No allocation occurs inside the measured kernel; no memory claim is made for a production plug-in. The timing costs cover the active kernel. Empty activation/retirement dispatch and integration cost have not been separately measured.

| Fixture | Individual median / p95 / p99 / max (us) | Misses | Serial p95 |
| --- | --- | --- | --- |
| 44.1 kHz/256, 3 instances | 4346.2 / 4549.5 / 4850.3 / 5874.4 | 1/384 | 13630.9 us, 128/128 misses |
| 192 kHz/32, 1 instance | 558.6 / 575.7 / 618.2 / 981.0 | 4096/4096 | 575.7 us |

These native Release timings are for the isolated moving Pulse/Square kernel across eight notes, four layers plus an anchor, stereo weighting and one shared B per voice. They omit the actual effects, monitoring and accepted plug-in overhead. At critical settings kernel p95 alone is 345% of the nominal deadline and exceeds the 80% integrated budget. The 44.1 kHz individual p95 is 78.4%, above the 65% gate. This is an early 4096-callback critical run at a demonstrated overload, not the full production 100000-callback benchmark, and is not a measurement of an optimized hybrid or FL Studio.

## Decision

A. Seek explicit approval for a deterministic bandwidth-limited wet taper returning to dry A. It preserves notes but gives up affected difference tones and changes what configured full wet means. A separate reference must specify the taper and scope of affected contributions. UI status should indicate that some voices/layers were limited, or an actually measured range, rather than showing one global effective mix. This alternative was not evaluated.

B. Defer Ring, PM, True FM and Hard Sync without changing automation, latency or legacy audio. Recommended given the unresolved complex-wave quality and measured native cost.

C. Reopen separately, with a bounded correction-only or harmonic convolution design and explicit quality and callback gates.

Local branch and main remain at 1412136ef8b2863d7e3c6a1b62872f2ea7a4feb4. The accepted v0.7.1 tag still resolves to 981c9322d830a88ea6e70bb29909572cd075a6bb. No candidate was integrated, published, merged or tagged.
