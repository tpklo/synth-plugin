# DuoSynth — Design Spec

**Date:** 2026-06-17
**Status:** Approved (design), pre-implementation
**Project dir:** `~/synth-plugin`

## Summary

A polyphonic subtractive synth plugin: 2 oscillators, a resonant low-pass
filter with a dedicated cutoff (filter) envelope, and per-voice unison.
Built with JUCE via CMake. Targets VST3, AU, and Standalone.

Approach: **A** — use `juce::Synthesiser` + `juce::dsp` modules
(`Oscillator`, `LadderFilter`, `ADSR`). Idiomatic, least code, battle-tested
DSP. Saw/square use the naive `juce::dsp::Oscillator` in v1; upgrade to
PolyBLEP later if aliasing is audible.

## Architecture

```
PluginProcessor (AudioProcessor)
 ├─ AudioProcessorValueTreeState (APVTS)   all params, automatable, preset-ready
 ├─ juce::Synthesiser  (8 voices, 1 SynthSound)
 │   └─ SynthVoice ×8
 │        ├─ Osc1, Osc2  (each: unison cluster of 1–7 detuned juce::dsp::Oscillator)
 │        ├─ juce::dsp::LadderFilter (LPF24)
 │        ├─ filterEnv : juce::ADSR   → modulates cutoff (bipolar amount)
 │        └─ ampEnv    : juce::ADSR   → VCA
 └─ processBlock: pull MIDI → Synthesiser.renderNextBlock → master gain
```

### Per-voice signal flow

1. For each note, both oscillators run as a **unison cluster**: `N` (1–7)
   copies spread by `detune` cents around center, panned across stereo by
   `width`. Cluster output is summed (and normalized by √N to keep level
   roughly constant as N changes).
2. Osc1 and Osc2 are mixed by their `level` params, with per-osc pitch
   offset (octave + semitone + fine cents).
3. Mixed oscillators → `LadderFilter` (LPF24). Cutoff =
   `baseCutoff * 2^(envAmount * filterEnv)` (envelope modulates in octaves),
   clamped to 20 Hz–20 kHz. Resonance and drive applied.
4. Filtered signal × `ampEnv` × note velocity → voice output.
5. Voice frees itself when `ampEnv` finishes its release.

### Unison cost

Worst case 8 voices × 7 unison × 2 osc = **112 oscillators**. Each is a cheap
phase-accumulator lookup — well within budget for a desktop plugin.

## Parameters (APVTS)

| ID | Name | Range / values | Default |
|----|------|----------------|---------|
| `osc1_wave` | Osc1 Wave | Saw / Square / Triangle / Sine | Saw |
| `osc1_oct` | Osc1 Octave | -2…+2 | 0 |
| `osc1_semi` | Osc1 Semi | -12…+12 | 0 |
| `osc1_fine` | Osc1 Fine | -100…+100 cents | 0 |
| `osc1_level` | Osc1 Level | 0…1 | 0.8 |
| `osc2_wave` | Osc2 Wave | Saw / Square / Triangle / Sine | Saw |
| `osc2_oct` | Osc2 Octave | -2…+2 | 0 |
| `osc2_semi` | Osc2 Semi | -12…+12 | 0 |
| `osc2_fine` | Osc2 Fine | -100…+100 cents | +7 |
| `osc2_level` | Osc2 Level | 0…1 | 0.5 |
| `uni_voices` | Unison Voices | 1…7 | 1 |
| `uni_detune` | Unison Detune | 0…100 cents | 20 |
| `uni_width` | Unison Width | 0…1 | 0.5 |
| `flt_cutoff` | Cutoff | 20…20000 Hz (log skew) | 1200 |
| `flt_reso` | Resonance | 0…1 | 0.3 |
| `flt_drive` | Drive | 1…10 | 1 |
| `flt_env_amt` | Filter Env Amount | -4…+4 octaves | +2 |
| `fenv_a` | Filter Env Attack | 1 ms…5 s (skew) | 5 ms |
| `fenv_d` | Filter Env Decay | 1 ms…5 s | 300 ms |
| `fenv_s` | Filter Env Sustain | 0…1 | 0.3 |
| `fenv_r` | Filter Env Release | 1 ms…5 s | 300 ms |
| `aenv_a` | Amp Env Attack | 1 ms…5 s (skew) | 5 ms |
| `aenv_d` | Amp Env Decay | 1 ms…5 s | 200 ms |
| `aenv_s` | Amp Env Sustain | 0…1 | 0.8 |
| `aenv_r` | Amp Env Release | 1 ms…5 s | 400 ms |
| `master_gain` | Master | -60…+6 dB | -6 dB |

## Files

```
CMakeLists.txt                 FetchContent JUCE, juce_add_plugin (VST3/AU/Standalone)
Source/Params.h                param IDs + createParameterLayout()
Source/PluginProcessor.{h,cpp} APVTS, Synthesiser setup, processBlock, state save/load
Source/SynthSound.h            trivial SynthesiserSound (appliesToNote = true)
Source/SynthVoice.h            header-only: 2 osc + unison + filter + 2 env
Source/PluginEditor.{h,cpp}    custom rotary LookAndFeel + sectioned knob layout
```

Param IDs live in one place (`Params.h`) so processor and editor never drift.

## UI

- Custom `LookAndFeel_V4` subclass drawing rotary knobs.
- Sections, each a labelled group of knobs: **OSC1**, **OSC2**, **UNISON**,
  **FILTER**, **FILTER ENV**, **AMP ENV**, **MASTER**. Wave selectors are
  combo boxes; everything else is a rotary slider.
- Each control bound to APVTS via `SliderAttachment` / `ComboBoxAttachment`.
- Fixed window size (e.g. 760×440), no resize in v1.

## Build & toolchain

- macOS, Apple clang 17 (CommandLineTools), CMake 4.3.
- JUCE fetched at configure time via `FetchContent` (no manual install).
- **VST3** builds with CommandLineTools. **AU** may require full Xcode; if the
  AU target fails to build/validate, fall back to VST3 + Standalone and note it.
- `juce_add_plugin` config: `COMPANY_NAME "Home"`, `PLUGIN_MANUFACTURER_CODE
  Home`, `PLUGIN_CODE Dsy1`, `IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT TRUE`,
  `FORMATS VST3 AU Standalone`. Name shown in DAW: **DuoSynth** (renamable).

## Verification

1. **Manual:** run the Standalone build, play notes via its on-screen / computer
   keyboard. Confirm: two oscillators audible, unison thickens the sound,
   filter env sweeps the cutoff (clear "wah" on each note with high env amount).
2. **Automated (one check):** an offline render test that instantiates the
   processor, sends a MIDI note-on, renders ~0.5 s of blocks, and asserts:
   - output RMS > 0 (not silent), and
   - with `flt_env_amt` high and short decay, the spectral centroid (or simple
     high-band energy) at note start is higher than after decay — proving the
     cutoff envelope actually modulates the filter.
   Runs headless via a tiny test target or `pluginval` if installed.

## Out of scope (v1, YAGNI — add later)

LFO, glide/portamento, FX (reverb/delay/chorus), wavetables, pulse-width mod,
oscillator sync, preset browser, MPE, oversampling, GUI resize.

## Open defaults (chosen, override if wanted)

- Project dir name: `synth-plugin`; plugin display name: `DuoSynth`.
- Voice count fixed at 8; unison max 7.

## Implementation refinements (locked in the plan, same features)

Decided while writing `docs/superpowers/plans/2026-06-17-duosynth.md`:

- **Oscillators**: lightweight manual phase-accumulator instead of
  `juce::dsp::Oscillator` — far less code for the 7-voice unison cluster.
- **Filter**: `juce::dsp::StateVariableTPTFilter` (TPT SVF, 12 dB/oct LPF)
  instead of `LadderFilter`, because it supports cheap **per-sample**
  cutoff modulation — exactly what the cutoff envelope needs. `flt_drive`
  becomes a `tanh` pre-gain (SVF has no drive); `flt_reso` 0–1 maps to SVF
  resonance 0.707–10.

Both are faithful to approach A and change no features.
