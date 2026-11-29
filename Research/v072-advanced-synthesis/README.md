# v0.7.2 advanced synthesis research archive

Closed as research, with v0.7.1 remaining the accepted product. Production Ring Modulation, Phase Modulation, True FM and Hard Sync are deferred. The pitch-dependent dry fallback was not approved. The archive branch contains stand-alone fixtures and records and is outside production main and the root CMake build.

| Folder | Contents |
| --- | --- |
| qualification | Base-rate PM, analytic Bessel check and 16x/32x reference |
| pm-2x | Fixed 2x causal FIR, response, alignment, spectral matrix and managed kernel timings |
| ring-gate | Native Ring input-budget gate and high-rate references |
| ring-sidebands | Native direct synthesis, representative spectral matrix, fade and kernel timings |

PowerShell 7 compiles the two C# fixtures via Add-Type. The native folders are independently configurable CMake projects (Windows x64 Release was measured). Source files and measurement tables are retained verbatim. Historical reports mention their original build-v072 locations. Use the corresponding archive sibling folders for those files. The unversioned executable, build cache and machine-local logs are excluded. See SHA256.txt for the original copied file hashes. Timing tables measure isolated kernels under their documented conditions.

Native final Ring results retained both original sine difference tones and rejected the measured fold in the above-Nyquist fixture. All 24 sine/sine rows passed. Of 144 representative rows, 72 passed. Worst static and changing-control residuals were -9.92 and -10.60 dBc, and worst reported intended projection was -0.94 dB. Omitted intended harmonics contribute to the residual; the original sine fold-bin result measures alias rejection separately. The bound was 2560 harmonic-pair evaluations per sample, with roughly 6 KiB partial storage per instance excluding other state. The 192 kHz/32-sample native kernel measured 575.7 us p95 and missed 4096/4096 callbacks. Testing stopped at 4096 because overload was established. At 44.1 kHz/256 samples with three serial instances, p95 was 13.631 ms and misses were 128/128. These results apply to the measured kernel. Other Ring designs remain open research.
