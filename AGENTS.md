# OSCIRA development instructions

- Target the Windows x64 VST3 instrument with C++17, CMake and JUCE.
- Keep host integration in PluginProcessor, parameter definitions in Parameters, voice envelopes and mixing in SynthVoice, waveform DSP in Oscillator, filter DSP in VoiceFilter, ADSR DSP in Envelope, LFOs in Lfo, routing in Modulation, rack DSP in Effects and EffectsTime, and editor rendering in PluginEditor, DarkPrecision, SynthesisPanel, ModulationPanel, EffectsPanel and PresetBrowser. Keep patch metadata and local preset I/O in PatchState.
- Keep audio rendering free of allocations, file I/O, logging and new blocking operations. Read cached parameter atomics once per audio block.
- Preserve both VST3 class identifiers, the 98 accepted v0.7.1 automation IDs and their order (including the 81 accepted v0.7.0 records), and the legacy STRATUM state root, stratumPatch key and .stratum format for compatibility.
- Keep JUCE pinned to a full upstream commit and record the release in README.md.
- Use a fresh build directory for each milestone. Preserve accepted Oscira bundles in Backups/ and historical STRATUM bundles in C:/Development/STRATUM. Build STRATUM_VST3, run STRATUM_EngineTests via CTest, and record results in PROJECT_STATUS.md. The CMake target names remain internal.
- Save first-party Markdown as UTF-8 without BOM. When scripting edits in PowerShell, specify UTF-8 explicitly for both reading and writing. Preserve third-party notices verbatim.
- Base approved v0.8.0 work on v0.7.1. Keep the closed v0.7.2 synthesis fixtures on the archive branch outside the production build. Phase Modulation, Ring Modulation, True FM and Hard Sync remain deferred.
