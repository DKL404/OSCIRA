# OSCIRA v0.7.2 Ring-first qualification checkpoint

Production integration stopped at a high-tuning spectral gate. The result concerns the simultaneous requirements to limit the sum of input partial bandwidths to 0.45 Fs and preserve nondegenerate in-band Ring components within 0.5 dB of a filtered full-product reference. An explicitly bandwidth-limited artistic reference would define a different intended result. This checkpoint asks the product owner to settle that behavior.

## Reproduce

This directory contains the isolated CMake target OsciraRingBandwidthGate, an independent coherent 16x/32x spectral projection and the native Release results. Configure with Visual Studio 18 2026 and -A x64, build Release and run the executable. Exit 1 indicates a material amplitude-gate failure; exit 2 means reference nonconvergence.

The harness samples sine A and B coherently over 4096 base frames, multiplies them and filters the candidate product with a wet-only causal DC blocker: y[n] = x[n] - x[n-1] + r*y[n-1], r = exp(-2*pi*5/Fs). It warms for 750 ms before measuring. The independent references sample each product at 16x and 32x and project the intended difference bin through an ideal base-band selection, then apply the exact DC blocker transfer at that bin. In the reference, out-of-band sum terms are removed before decimation. There is no fitted level or phase correction. A nondegenerate silent output is an amplitude failure and is not reported as a passing dBc residual.

The fixture is deliberately a two-sine boundary test, not the production renderer. Equal-frequency cases test settled DC. In-budget and near-equal cases test the difference amplitude. The unrestricted product's sum/fold amplitude is diagnostic only. It is not proposed as a production fallback.

## Outcome

At 48 kHz the strict summed-input cap is 21,600 Hz. The test produces these two distinct failures:

| A Hz | B Hz | Sum Hz | In-band difference Hz | Reference peak | Strict budget peak | Unrestricted base-rate result |
| --- | --- | --- | --- | --- | --- | --- |
| 13828.125 | 9234.375 | 23062.5 | 4593.75 | 0.500163346 | 0 | Both lines are representable, but the strict cap disallows the fundamental pair |
| 15000 | 12000 | 27000 | 3000 | 0.500162948 | 0 | The difference survives and the sum folds to 21000 Hz at peak 0.500163624 |

A 15 kHz / 12 kHz pair is attainable near these values with MIDI note 105, A at +2 octaves/+1 semitone/+9.58 cents and B at +2 octaves/-3 semitones/+23.26 cents. The measured fixture uses exact coherent frequencies. Across 44.1, 48, 96 and 192 kHz there were 12 control passes and 8 high-sum amplitude failures (two per rate). The test did not relax the amplitude gate or change the wet-input cap.

At full wet, keeping both nonzero sine fundamentals already exceeds the input budget in those fixtures. Removing higher partials is ineffective because there are none. Removing either fundamental eliminates the difference. An unfiltered sampled multiply cannot distinguish an already folded sum from legitimate in-band audio. For the 15/12 kHz pair, the unwanted folded line is approximately as large as the intended difference.

## Decisions for review

1. Keep the strict input cap and explicitly approve a high-tuning, pitch-dependent taper of the Ring contribution and a corresponding band-limited reference. Decide whether full wet fades to silence or hands back to dry A at the boundary, and show this behavior in the editor. This changes the intended high-note amplitude behavior and requires approval.
2. Preserve in-band differences in the high-sum cases by separately approving an alias-safe sideband renderer. A band-limited spectral product could discard out-of-band sum terms before sampling. Its full waveform, PWM, unison and cost properties require independent qualification. This would revise the blanket input-partial budget.
3. Review local oversampling and filtering as a separate Ring design, including bypass alignment, latency and cost. No oversampling is part of the approved Ring-first design.

## Preserved Phase Modulation research

The original reports, probes and matrices remain in build-v072/qualification and build-v072/pm-2x. The original base-rate sine residual was -29.18 dBc. Fixed 2x measured -120.47 dBc against the filter-matched reference and -38.94 dBc against a flat ideal reference, with -0.012 dB intended signal power change. There were 352 steady failures among 1,176 total PM rows, affecting 44 of 49 pairs. Worst was -5.31 dBc. All 196 modelled changing-control rows passed. The FIR added 32 base samples. The isolated managed critical kernel measured 154.1 us p95, 205.6 us p99 and 2,296 misses in 100,000 callbacks. There was no matched native PM plug-in CPU result. Off parity, alignment of the delayed wet signal with the rest of the voice, and transparent switching were not demonstrated together. PM, True FM and Hard Sync remain roadmap items.

The previous 392 static Ring tests used pairs within the reference budget and remain valid for those fixtures. The current screen found the separate high-tuning boundary. Production source, host parameter state and the accepted build are unchanged. There is no v0.7.2 VST3 candidate. Full 49-pair production testing, automation, monitoring, UI screenshots, CPU and sanitizer gates remain outstanding.
