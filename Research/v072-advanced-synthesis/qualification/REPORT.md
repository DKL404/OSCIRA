# OSCIRA v0.7.2 base-rate spectral qualification

The approved base-rate phase-offset renderer failed the PM spectral gate before plug-in integration. Keep production code and host parameter definitions at the accepted v0.7.1 checkpoint pending review.

## Reproduction and method

From C:/Development/OSCIRA in PowerShell, load build-v072/qualification/InteractionQualification.cs with Add-Type -LiteralPath and run [InteractionQualification]::Run(). The published CSV contains the spectral rows. analytic-check.txt contains the independent Bessel sideband cross-check.

The isolation fixture uses coherent, analytic sine A and B with 4096 base-rate frames. Carrier phase is independent of B, and the wet waveform is sin(phaseA + depthRadians * sin(phaseB)). Sine removes interpolation and waveform edge correction as possible causes. The offline reference samples the expression at 16x, then applies an ideal periodic FFT low-pass to base Nyquist and aligns by sample-zero phase. Repeat at 32x to check reference convergence. The metric is 10 log10(total complex spectral error power / intended in-band power), excluding the Nyquist bin. Intended in-band sidebands remain in the reference. No phase, delay, gain or level fitting is applied. The highest instantaneous phase-frequency column is the analytic upper bound. The sine Ring controls apply the same steady 5 Hz blocker transfer in both compared spectra, and exclude degenerate silent references.

The PM fixtures replay three coherent frequency ratios at 44.1, 48, 96 and 192 kHz with depths 0, 0.5, 1 and 2 radians. Ring has three 48 kHz sine controls, covering nondegenerate, near-equal and equal ratios. These are isolation tests. They do not qualify 49 waveform pairs or the production renderer, transitions, Real-Time CPU or the actual Ring blocker lifecycle.

## Material gate failure

At 48 kHz, A = 14,062.5 Hz, B = 3,000 Hz and depth = 2 rad, an exact sine renderer evaluated once per output sample gave -29.179 dBc. This fails both the -45 dBc steady and -35 dBc stress thresholds, although the maximum instantaneous frequency is 20,062.5 Hz, below 0.45 Fs (21,600 Hz). The fourth upper sideband at 26,062.5 Hz aliases to 21,937.5 Hz at base rate. The intended spectrum removes the out-of-band original and does not contain its aliased copy. The same fixture at 1 rad gave -52.078 dBc. The tested reversed-lookup sine fixture at depth 2 gave -42.797 dBc. The 16x vs 32x reference difference in the failing fixture was below -260 dBc. The independent J1 analytic check matched within numerical precision.

Ideal 2x and 4x resampling removed the significant residual in these sine fixtures. Ideal periodic filtering is an offline screening tool, so its residuals are not achievable real-time filter or full-waveform performance claims.

## Options for approval

1. Prototype fixed 2x oversampling local to the active PM path. Evaluate the dedicated B source and each PM A lane at the two substeps. Qualify a causal polyphase FIR and 2x or, if needed, fixed 4x against the full waveform and transition set. An illustrative 97-tap linear-phase FIR at 2x has 24 base samples of group delay. Fix passband, stopband, actual latency and CPU before selecting it. Test phase and delay alignment for partial wet, sub/noise and B summation, warming and retiring the path, and exact no-latency Off parity. If this cannot be done without changing host-visible latency or creating a transition artifact, return the trade-off for review.
2. Keep base rate and approve a deterministic, visible effective-depth limit with a sideband-aware budget. The 1 rad spot check helps size the problem. It does not establish a global cap. Full waveform qualification and a configured-versus-effective depth indication are necessary.
3. Retain the full 2 rad range at base rate by developing a different band-limited interaction renderer, with independent proof and performance measurements. A sine-only analytic sideband renderer could serve as an oracle, but the approved complex waveforms, PWM and oscillator transitions still need a general algorithm.

Ring passed these sine smoke comparisons and remains unqualified for production. A Ring-first release would require separate scope and compatibility approval. True FM and Hard Sync remain on the roadmap.
