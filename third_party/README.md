# Third-party code

| Folder | Source | Licence |
|---|---|---|
| nam | NeuralAmpModelerCore, parametric fork, https://github.com/yovelop/NeuralAmpModelerCore @ 894ea815e0c1c6723ff024e8228df4a0dd43c324 (forked from sdatkinson/NeuralAmpModelerCore, with HyperWaveNet / ConcatWaveNet / ConcatLSTM by Phillip Self and A2 SIMD work by DLC86) | MIT, see nam/LICENSE and nam/THIRD_PARTY |
| adt | AudioDSPTools resampler, https://github.com/sdatkinson/AudioDSPTools | MIT / iPlug2 / WDL, see headers |
| eigen | Eigen 3.4.0 headers | MPL-2.0 |
| JUCE (fetched at build time) | https://github.com/juce-framework/JUCE 8.0.15 | AGPLv3 or commercial JUCE licence |
| Resources/fonts | Barlow Semi Condensed, B612 Mono | SIL OFL 1.1 |

Left out on purpose: `nam/NAM/tcn_kan.*` (an experimental architecture whose AVX code is not guarded for older CPUs). Files that use it are reported as unsupported.

Local change: `ActivationTanh` in `nam/NAM/activations.h` uses Eigen's vectorised tanh instead of one `std::tanh` call per value. Largest difference 2.4e-7.

Local change: every file that registers a model type also defines `nk_link::keep...()`, which the plugin calls so that linkers keep the registration.
