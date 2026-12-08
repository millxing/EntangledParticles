# Fourier: user manual

Fourier is an additive oscillator for VCV Rack 2. It is part of the Entangled Particles plugin.

<p align="center"><img src="screenshots/Fourier.png" alt="Fourier panel" height="420"></p>

[← Back to the manual of all modules](../README.md)

**Contents**

1. [What Fourier does](#1-what-fourier-does)
2. [How additive synthesis works](#2-how-additive-synthesis-works)
3. [Quick start](#3-quick-start)
4. [Panel overview](#4-panel-overview)
5. [Pitch and FM](#5-pitch-and-fm)
6. [Spectrum: PARTIALS, TILT, TENSION](#6-spectrum-partials-tilt-tension)
7. [Comb: DENSITY, WARP, PEAKING](#7-comb-density-warp-peaking)
8. [Banks: BANK and FACTOR](#8-banks-bank-and-factor)
9. [Voices: VOICES, SPREAD, CHORD](#9-voices-voices-spread-chord)
10. [Phase and SYNC](#10-phase-and-sync)
11. [Outputs and level](#11-outputs-and-level)
12. [Display](#12-display)
13. [CV inputs: reference](#13-cv-inputs-reference)
14. [Right-click menu](#14-right-click-menu)
15. [Patch ideas](#15-patch-ideas)
16. [Problems and solutions](#16-problems-and-solutions)
17. [Specifications](#17-specifications)
18. [Formulas](#18-formulas)

---

## 1. What Fourier does

Fourier adds sine waves to make a sound. Each sine wave is a **partial**. Each voice has up to 512 partials. Fourier has 1 to 5 voices.

The knobs do not change a waveform directly. They change three things:

- The number of partials.
- The level of each partial.
- The frequency of each partial.

Fourier has two main outputs, `ODD` and `EVEN`. You can send different partials to each output.

Fourier does not have a filter. To make the sound darker, you remove partials or make them quieter. The result is similar to a filter, but the sound stays clean at all settings.

**Credit:** Fourier is inspired by the XAOC Devices [Odessa](https://xaocdevices.com/main/odessa/), a hardware harmonic-cluster oscillator. The design follows the published Odessa manual. Fourier is not a copy: the code and the control curves are new, so the sound is similar but not the same. Fourier is not connected with or endorsed by XAOC Devices.

**A similar VCV Rack module:** [Bogaudio Additator](https://library.vcvrack.com/Bogaudio/Bogaudio-Additator) by Matt Demanett (a free module in the Bogaudio plugin). It is an additive oscillator, but it is not inspired by Odessa. Fourier is a separate design and does not use its code.

---

## 2. How additive synthesis works

Each musical sound is a sum of sine waves. The lowest sine wave is the **fundamental**. It sets the pitch that you hear. The other sine waves are above the fundamental. They set the tone colour (the timbre).

In many instruments, the partials are at whole-number multiples of the fundamental. For a fundamental of 100 Hz, the partials are at 100, 200, 300, 400 Hz, and so on. These are **harmonics**. Partial number k is at k times the fundamental.

The level of each partial sets the waveform:

| Partials | Levels | Waveform |
|---|---|---|
| Only partial 1 | – | Sine |
| All partials | Partial k at 1/k | Sawtooth |
| Only odd partials (1, 3, 5 ...) | Partial k at 1/k | Square |
| Only odd partials | Partial k at 1/k² | Triangle (approximately) |

When the partials are not at whole-number multiples, the sound is **inharmonic**. Bells, metal plates, and gongs have inharmonic partials.

Fourier gives you control of all partials together. You do not set each partial. Each knob changes a rule for all partials.

---

## 3. Quick start

1. Connect `ODD` to your mixer or audio output. You hear a sawtooth wave at C4 (261.6 Hz).
2. Connect a pitch voltage (1 V/oct) to `V/OCT`.
3. Turn `PARTIALS` counter-clockwise. The sound becomes darker. At the minimum, you hear only a sine wave.
4. Set `PARTIALS` to the maximum again. Turn `DENSITY` slowly to the maximum. The sawtooth changes to a square wave.
5. Set `DENSITY` to 0. Turn `TENSION` clockwise. The sound becomes metallic, like a bell.
6. Turn `TENSION` counter-clockwise. The sound becomes a dense, noisy cluster.
7. Push the `VOICES` button one time. The light becomes orange (3 voices). Turn `SPREAD` up a little. The sound becomes wide and chorused.

To get the default settings again, right-click the panel and select **Initialize**.

---

## 4. Panel overview

The panel has a display at the top, three groups of knobs, and two rows of jacks.

| Area | Controls | Function |
|---|---|---|
| Left group | `COARSE`, `FINE`, `SPREAD`, `VOICES`, `EXP FM`, `LIN FM` | Pitch, voices, and FM depth |
| Centre group | `PARTIALS`, `TILT`, `TENSION`, `BANK`, `FACTOR` | The spectrum and the banks |
| Right group | `DENSITY`, `WARP`, `PEAKING`, `DENS CV`, `WARP CV` | The comb |
| Jack row 1 | `V/OCT`, `EXP`, `LIN`, `CHORD`, `SYNC`, `SPRD` | Pitch, FM, chord, sync, spread CV |
| Jack row 1 (grey plate) | `ODD`, `EVEN`, `FUND` | Outputs |
| Jack row 2 | `PART`, `TILT`, `TENS`, `BANK`, `FACT`, `DENS`, `WARP`, `PEAK` | CV inputs for the knobs |

When you hold the mouse pointer on a knob, Rack shows its value. Some knobs also show a short description.

When a cable is connected to a CV input, a blue arc around the knob shows the value in use (knob + CV).

---

## 5. Pitch and FM

### COARSE and FINE

`COARSE` sets the frequency in a range of ±5 octaves. The centre is C4 (261.6 Hz). The range is 8.2 Hz to 8.4 kHz.

`FINE` sets the frequency in a range of ±100 cents (±1 semitone).

### V/OCT input

`V/OCT` adds to `COARSE` and `FINE`, at 1 V per octave. The input range is −5 V to +10 V. The frequency of the fundamental is always between 0.5 Hz and 21 kHz.

### EXP input and EXP FM knob

`EXP` is exponential FM. The `EXP FM` knob sets its depth. At 100 %, 1 V changes the pitch by one octave, the same as `V/OCT`.

Use `EXP` for vibrato and for pitch modulation from an LFO or an envelope.

**Note:** the default of `EXP FM` is 0 %. Turn it up, or the `EXP` input has no effect.

### LIN input and LIN FM knob

`LIN` is linear FM, through zero. The `LIN FM` knob sets its depth. At 100 %, 1 V changes the frequency by 100 % of the fundamental. For example, with a fundamental of 200 Hz, +1 V gives 400 Hz and −1 V gives 0 Hz.

When the frequency goes below 0 Hz, the sine waves turn backwards. The pitch does not stop at zero. This is "through-zero" FM. It gives clean FM sounds that stay in tune.

The `LIN` input removes frequencies below 20 Hz (it is AC-coupled). Use it with audio-rate signals. A slow LFO into `LIN` has almost no effect. Use `EXP` for slow modulation.

**Note:** the default of `LIN FM` is 0 %. Turn it up, or the `LIN` input has no effect. When you do not use `LIN`, set `LIN FM` to 0 %, or disconnect the cable.

---

## 6. Spectrum: PARTIALS, TILT, TENSION

### PARTIALS

`PARTIALS` sets the number of partials in each voice, from 1 to 512.

The knob is exponential. Each part of the travel has the same musical effect. The centre is about 23 partials.

| Knob position | Partials |
|---|---|
| Minimum | 1 (a sine wave) |
| 25 % | about 5 |
| 50 % | about 23 |
| 75 % | about 108 |
| Maximum | 512 |

The highest partial fades in and out smoothly. So a CV on `PARTIALS` gives a smooth change, with no steps. Below 10 partials, the tooltip and the display show one decimal (for example 3.5). The value 3.5 means: partials 1, 2, and 3 at full level, and partial 4 at half level.

Fourier does not make partials above 21 kHz. At high pitches, fewer partials play than the knob shows. Example: at 2 kHz, only 10 partials are below 21 kHz.

You cannot remove the fundamental. To remove it, see [Patch ideas](#15-patch-ideas).

### TILT

`TILT` sets how fast the level falls for higher partials. It is the "brightness" of the sound.

| TILT | Level of partial k | Slope | Sound |
|---|---|---|---|
| −100 % | 1/k³ | −18 dB per octave | Dull, nearly a sine |
| −50 % | 1/k² | −12 dB per octave | Soft, like a triangle |
| 0 % (default) | 1/k | −6 dB per octave | Sawtooth |
| +50 % | 1/√k | −3 dB per octave | Bright |
| +100 % | 1 | 0 dB per octave | All partials at the same level. Very bright, like a buzz or a pulse |

`TILT` and `PARTIALS` work together. With `TILT` at +100 % and 512 partials, the sound is very bright and sharp. With `TILT` at −100 %, `PARTIALS` has only a small effect.

### TENSION

`TENSION` moves the partials away from whole-number multiples. The fundamental does not move.

| TENSION | Effect | Sound |
|---|---|---|
| 0 % (centre) | Partials at exact multiples (harmonics) | Normal waveforms |
| Up (+) | Partials spread apart. Higher partials move more. | Metallic, like a piano string, a bell, or a metal bar |
| Down (−) | Partials come nearer together | Dense, noisy, a cluster |
| Near −100 % | The series turns back. Some partials go below the fundamental. | Chaotic, a noisy cluster around low frequencies |

The centre has a small dead zone (±4 %). In the dead zone, the partials are exact harmonics. This makes it easy to return to a normal waveform.

Examples for positive `TENSION` (the frequency of a partial as a multiple of the fundamental):

| TENSION (display T) | Partial 2 | Partial 3 | Partial 5 | Partial 10 |
|---|---|---|---|---|
| 0 % | 2 | 3 | 5 | 10 |
| +50 % | 2.02 | 3.07 | 5.36 | 12.7 |
| +100 % | 2.14 | 3.55 | 7.42 | 24.4 |

For negative `TENSION`, the partials come together. At −100 %, partials 25 and 26 are the highest (at about 13 times the fundamental). Partials above 25 go down again. Partial 51 is at 0 Hz. Partials above 51 go up again, with inverted phase. The higher partials start to turn back at about −40 %, when many partials play.

**Note:** when you change `TENSION` and then go back to the centre, the waveform can look different. The sound is the same, but the phases of the partials have moved. See [Phase and SYNC](#10-phase-and-sync).

---

## 7. Comb: DENSITY, WARP, PEAKING

The comb removes some partials and keeps others. It has **notches** (places where partials are removed) and **peaks** (places where partials stay). The result is similar to a comb filter, a phaser, or a flanger.

The comb works on the partial numbers, not on fixed frequencies. So the comb moves with the pitch. A note one octave higher has the same timbre.

The fundamental is always on a peak. The comb does not remove it.

### DENSITY

`DENSITY` sets the number of notches across the 512 partial positions, from 0 to 256.

- At 0, the comb is off.
- At 256, every even partial is removed. A sawtooth becomes a square wave.
- At 128, partials 3, 7, 11, 15 ... are removed.

The distance between two notches is 512 / `DENSITY` partials. Example: with `DENSITY` 16, there is one notch each 32 partials.

**Note:** the comb is spread over all 512 partial positions, not over the partials that play. When `PARTIALS` is low, you hear only the first part of the comb. Example: with 20 partials and `DENSITY` 8, the first notch is at partial 33, so you do not hear it. With few partials, use a higher `DENSITY`.

### WARP

`WARP` changes the distances between the notches.

- At 0 %, the notches have equal distances (a comb filter or flanger sound).
- When you turn it up, the notches come nearer together at the bottom of the spectrum, and move apart at the top. This gives the sound of a phaser.

A slow LFO on `WARP` gives a sweeping phaser sound.

### PEAKING

`PEAKING` sets the shape of the comb.

| PEAKING | Shape | Sound |
|---|---|---|
| 0 % | Narrow notches. Most partials stay. | A small effect |
| 50 % (default) | Notches and peaks of equal width | A normal comb |
| 100 % | Wide notches and narrow peaks. Only the partials near a peak stay. | Resonant, vocal, like a band of filters |

### DENS CV and WARP CV

These two small knobs set the depth of the `DENS` and `WARP` inputs. The default is 100 %. At 0 %, the input has no effect. They let you set the depth of an LFO or an envelope without an attenuator module.

---

## 8. Banks: BANK and FACTOR

Fourier has two outputs, `ODD` and `EVEN`. `BANK` sets which partials go to which output. `FACTOR` changes the frequencies of the partials of one output.

### BANK

When `BANK` is 0, `ODD` and `EVEN` give the same signal, with all partials.

When `BANK` is not 0, the partials from partial 2 up go in groups. The size of each group is the value of `BANK`, without the sign. The groups go to `EVEN` and `ODD` in turn. The first group goes to `EVEN`. The fundamental (partial 1) is on both outputs.

| BANK | ODD has partials | EVEN has partials |
|---|---|---|
| 0 | all | all |
| ±1 | 1, 3, 5, 7, 9 ... | 1, 2, 4, 6, 8 ... |
| ±2 | 1, 4, 5, 8, 9 ... | 1, 2, 3, 6, 7 ... |
| ±3 | 1, 5, 6, 7, 11, 12, 13 ... | 1, 2, 3, 4, 8, 9, 10 ... |
| ±8 | 1, 10 to 17, 26 to 33 ... | 1, 2 to 9, 18 to 25 ... |

With `BANK` ±1, `ODD` is a square wave and `EVEN` is a sawtooth one octave up (plus the fundamental).

Each output keeps its own level (see [Outputs and level](#11-outputs-and-level)).

### FACTOR

`FACTOR` multiplies the frequencies of the partials of one bank. The steps are 1:8, 1:7 ... 1:2, x1, x2 ... x8. The default is x1 (no change). The fundamental never changes.

The sign of `BANK` selects the bank that `FACTOR` changes:

| BANK | FACTOR changes |
|---|---|
| Positive (+1 to +8) | The partials of `EVEN` |
| Negative (−1 to −8) | The partials of `ODD` |
| 0 | All partials (both outputs) |

Examples:

- `BANK` +3, `FACTOR` x2: the partials of `EVEN` (but not the fundamental) are at twice their frequency. `ODD` does not change.
- `BANK` 0, `FACTOR` x2: partial 2 is at 4 times the fundamental, partial 3 at 6 times, and so on. You hear the fundamental and a sound one octave up.
- `BANK` 0, `FACTOR` 1:2: partial 2 is at the fundamental, partial 3 at 1.5 times, and so on. This adds partials between the harmonics.
- `FACTOR` x3, x5, x7: these give the intervals of a fifth or a third above the octaves. The sound becomes a chord.

`FACTOR` works on the partials after `TENSION`. You can use the two together.

---

## 9. Voices: VOICES, SPREAD, CHORD

Fourier can play 1 to 5 copies of the full spectrum (voices). Each voice has the same timbre. The voices can have different pitches.

### VOICES button

Push `VOICES` to select 1, 3, or 5 voices. The light shows the number of voices:

| Light | Voices |
|---|---|
| Green | 1 |
| Yellow-green | 2 (only from `CHORD`) |
| Orange | 3 |
| Dark orange | 4 (only from `CHORD`) |
| Red | 5 |

Each push also restarts all sine waves at phase 0 (see [Phase and SYNC](#10-phase-and-sync)). To change the number of voices without a restart, use the right-click menu.

### SPREAD

`SPREAD` detunes the voices. With 1 voice, it has no effect.

Voice 1 stays at the pitch. Voices 2 and 4 go down. Voices 3 and 5 go up. With 5 voices, voices 2 and 3 get half the detune of voices 4 and 5.

The knob is not linear. The start of the travel gives small detune (chorus and beating). The end gives musical intervals.

| SPREAD | Largest detune | 3 voices | 5 voices |
|---|---|---|---|
| 0 % | 0 | 0, 0, 0 | 0, 0, 0, 0, 0 |
| 25 % | 19 cents | −19, 0, +19 cents | −19, −9, 0, +9, +19 cents |
| 50 % | 1.5 semitones | −1.5, 0, +1.5 | −1.5, −0.75, 0, +0.75, +1.5 |
| 75 % | 5.1 semitones | about a fourth down and up | |
| 84 % | 7 semitones | a fifth down and up | |
| 100 % | 12 semitones | an octave down and up | −12, −6, 0, +6, +12 |

**Note:** with 3 or 5 voices and `SPREAD` at 0 %, all voices are the same. The sound is the same as 1 voice, but Fourier uses more CPU.

### CHORD input

`CHORD` is a polyphonic input. Each channel sets the pitch of one voice, at 1 V/oct, relative to the module pitch. Channel 1 is voice 1. Fourier rounds each channel to the nearest semitone.

While a cable is connected to `CHORD`:

- The number of channels (1 to 5) sets the number of voices. Channels above 5 have no effect.
- The `VOICES` button does not change the number of voices. It still restarts the phases.
- `SPREAD` still detunes the voices. Set it to 0 % for exact intervals.

Example: a major chord. Send 3 channels: 0 V, 0.333 V (4 semitones), and 0.583 V (7 semitones). Use a module that makes a polyphonic cable from constant voltages (for example VCV Merge with three constant voltage sources).

`CHORD` does not make Fourier polyphonic in the normal Rack way. All voices share one spectrum, one output, and one envelope. To play independent notes, use more than one Fourier.

---

## 10. Phase and SYNC

Each partial is a sine wave with its own phase. When all partials are at exact harmonics (`TENSION` at the centre, `FACTOR` x1), the phases stay in the same relation. The waveform keeps its shape.

When `TENSION` is not at the centre, or `FACTOR` is not x1, the partials are not at exact multiples. Their phases move apart. When you go back to the centre, the waveform does not return to its first shape. The sound is almost the same, because the ear does not hear phase in a steady sound. But an oscilloscope shows a different shape, and the peak level can be different.

To get the first shape again, restart all sine waves at phase 0. There are three ways:

- Send a trigger to `SYNC`.
- Push `VOICES` (three times, to keep the same number of voices).
- Select **Resync phases** in the right-click menu.

A restart can make a small click.

### SYNC input

A rising edge above 1 V at `SYNC` restarts all sine waves of all voices at phase 0. This is "hard sync" for all partials together.

Uses:

- A clock or a gate into `SYNC` makes each note start in the same way. This is useful with detuned voices: each note starts with all voices in phase.
- An audio-rate signal into `SYNC` gives a hard-sync sound. The pitch of the sync signal becomes the pitch that you hear.

---

## 11. Outputs and level

### ODD and EVEN

`ODD` and `EVEN` are the main outputs. When `BANK` is 0, they give the same signal. See [Banks](#8-banks-bank-and-factor).

The outputs are monophonic. All voices are mixed into each output.

### FUND

`FUND` gives the fundamental of voice 1, at ±3 V. The right-click menu selects a sine or a square wave.

`FUND` does not change with the spectrum controls. Use it:

- As a sub signal, or to add a clean fundamental.
- To sync another oscillator.
- As a pitch reference for a tuner.

The `FUND` sine has the same phase as the fundamental in `ODD` and `EVEN`.

### Level

A sum of many sine waves can be much louder than one sine wave. Fourier keeps the level of each output about the same for all spectra (about 2.5 V RMS). When you add partials, the lower partials become quieter, so the total stays the same.

| Signal | Approximate peak level |
|---|---|
| Sine (1 partial) | ±3.5 V |
| Sawtooth | ±4.5 V |
| Square (DENSITY 256) | ±2.7 V |
| Very bright spectra (TILT near +100 %) | up to ±10 V |

A soft limit starts at ±8 V. It keeps the output below ±10 V. With very bright spectra, the limit can add a small amount of distortion.

Detuned voices add as noise does, so Fourier makes each voice quieter by 1/√(number of voices). Voices without detune add in phase, so Fourier makes each voice quieter by 1/(number of voices). The level of the output stays about the same in both cases.

---

## 12. Display

The top line shows:

| Field | Meaning |
|---|---|
| Frequency | The frequency of voice 1 (with `V/OCT`, `EXP`, and `CHORD` channel 1) |
| `P` | Number of partials in use (knob + CV) |
| `V` | Number of voices |
| `T` | Tension in use (knob + CV, after the dead zone) |
| `BANK` | Bank length in use |
| `F` | Harmonic factor in use |

The bars show the spectrum of voice 1 in 12 bands. Each band is about 0.8 octave wide. The number below a bar is the centre of its band in Hz.

- Each segment is 6 dB. The bar has 8 segments (48 dB).
- The top segment is the level of a 5 V sine wave.
- The colour goes from blue (quiet) through green, yellow, and orange to red (loud).

The bars show the partials after all spectrum controls (`PARTIALS`, `TILT`, `TENSION`, comb, `FACTOR`). They do not show the effect of `LIN` FM or of the other voices.

---

## 13. CV inputs: reference

All CV inputs add to their knob. The sum stays in the range of the knob.

| Input | Knob | 1 V gives | 10 V gives |
|---|---|---|---|
| `SPRD` | `SPREAD` | +10 % | the full range |
| `PART` | `PARTIALS` | about ×1.87 partials (1.1 V doubles the partials) | 1 to 512 |
| `TILT` | `TILT` | +20 % | −100 % to +100 % |
| `TENS` | `TENSION` | +20 % | −100 % to +100 % |
| `BANK` | `BANK` | +1.6 steps | −8 to +8 |
| `FACT` | `FACTOR` | +1.4 steps | 1:8 to x8 |
| `DENS` | `DENSITY` | +25.6 notches (× `DENS CV`) | 0 to 256 |
| `WARP` | `WARP` | +10 % (× `WARP CV`) | 0 to 100 % |
| `PEAK` | `PEAKING` | +10 % | 0 to 100 % |

Rule: 10 V moves the value through the full range of the knob. Negative voltages move the value down.

`BANK` and `FACTOR` change in steps. A smooth CV gives a stepped change.

Fourier reads the CV inputs and knobs each 32 samples (about 0.7 ms at 48 kHz). The levels of the partials change smoothly between two reads, so a fast CV does not make clicks. Very fast audio-rate modulation of these inputs is smoothed.

All inputs are monophonic, except `CHORD`. On a polyphonic cable, Fourier uses only channel 1.

---

## 14. Right-click menu

| Item | Function |
|---|---|
| **Voices (when CHORD has no cable)** | 1, 3, or 5 voices. The same as the `VOICES` button, but it does not restart the phases. |
| **FUND output** | Sine or Square. |
| **Resync phases** | Restarts all sine waves at phase 0. |

The patch saves the number of voices and the `FUND` shape.

---

## 15. Patch ideas

### Filter sweep without a filter

1. Connect an envelope to `PART`.
2. Set `PARTIALS` to about 25 %.
3. Each note starts bright and becomes darker. The sound stays clean at all settings.

Add the same envelope to `TILT` for a stronger effect.

### Phaser

1. Set `DENSITY` to about 10 to 20 % (25 to 50 notches).
2. Set `WARP` to 50 %.
3. Connect a slow LFO (0.1 to 0.5 Hz) to `WARP`. Set `WARP CV` to about 30 %.

For a flanger sound, set `WARP` to 0 % and modulate `DENS` instead.

### Bells and metal

1. Set `TENSION` to +40 % to +70 %.
2. Set `TILT` to −30 %.
3. Connect `ODD` to a VCA with a short envelope (fast attack, long decay).
4. Connect a gate to `SYNC`, so each note starts in the same way.

### Wide stereo

1. Set `BANK` to +1 or +3.
2. Connect `ODD` to the left channel and `EVEN` to the right channel.
3. Turn `FACTOR` to x2 or x3 for a wider, more complex image.

### Large unison sound

1. Push `VOICES` until the light is red (5 voices).
2. Set `SPREAD` to 25 % to 35 %.
3. Set `TILT` to 0 % for a sawtooth, or `DENSITY` to 256 for a square wave.

### Organ chord

1. Set `PARTIALS` to about 40 %, and `TILT` to −40 %.
2. Send a chord to `CHORD` (see [CHORD input](#chord-input)).
3. Set `SPREAD` to 0 %, or to about 10 % for a slow beating.

### Through-zero FM

1. Connect a second oscillator (a sine wave) to `LIN`.
2. Tune the second oscillator to the same pitch as Fourier, or to a whole-number multiple.
3. Turn `LIN FM` up slowly. Low `PARTIALS` values give the classic FM sound. High values give very dense sounds.

### Sub oscillator and sync

- Connect `FUND` (square) to the sync input of another oscillator. The other oscillator follows the pitch of Fourier.
- Connect `FUND` to a mixer for a clean fundamental below a thin `ODD` spectrum.

### Remove the fundamental

You cannot turn off the fundamental, but you can cancel it:

1. Set `FUND` to Sine (right-click menu).
2. Mix `ODD` and `FUND` with a mixer that can invert a channel.
3. Invert `FUND`. Adjust its level until the fundamental is gone.

The level of the fundamental in `ODD` changes with the spectrum controls. So you must adjust the mix again when you change `PARTIALS`, `TILT`, or the comb. This works best with 1 voice.

---

## 16. Problems and solutions

| Problem | Cause and solution |
|---|---|
| The `EXP` or `LIN` input has no effect. | The `EXP FM` or `LIN FM` knob is at 0 %. Turn it up. |
| A slow LFO into `LIN` has no effect. | `LIN` removes frequencies below 20 Hz. Use `EXP` for slow modulation. |
| The sound becomes quieter at the bottom when I add partials. | This is correct. Fourier keeps the total level the same (see [Level](#11-outputs-and-level)). |
| The waveform on the scope looks different after I moved `TENSION`. | The phases of the partials moved. Send a trigger to `SYNC`, or use **Resync phases**. |
| A click when I push `VOICES`. | Each push restarts the phases. Use the right-click menu to change the voices without a restart. |
| 3 or 5 voices sound the same as 1 voice. | `SPREAD` is at 0 % and `CHORD` has no cable. Turn `SPREAD` up. |
| `VOICES` does not change the number of voices. | A cable is connected to `CHORD`. The channels of `CHORD` set the voices. |
| `FACTOR` has no effect on `ODD`. | `BANK` is positive, so `FACTOR` changes `EVEN`. Set `BANK` to a negative value. |
| The comb has no effect. | `PARTIALS` is low and `DENSITY` is low, so the first notch is above the last partial. Turn up `DENSITY`. |
| High notes sound thin. | Fourier does not make partials above 21 kHz. A high note has few partials below 21 kHz. This prevents aliasing. |
| The display bars do not move with FM. | The display does not show `LIN` FM. It shows the spectrum without FM. |
| Fourier uses much CPU. | Use fewer voices or fewer partials. CPU use is highest at low pitches with 5 voices and 512 partials. |

---

## 17. Specifications

| Item | Value |
|---|---|
| Width | 24 HP |
| Partials | 1 to 512 per voice |
| Voices | 1 to 5 |
| Frequency range | 0.5 Hz to 21 kHz (fundamental) |
| Highest partial | 21 kHz (at sample rates below 45.6 kHz: 0.46 × the sample rate) |
| Anti-aliasing | Each partial fades out just below the highest frequency, at each sample. This also works during FM. |
| Control rate | Knobs and CV are read each 32 samples. The levels of the partials change smoothly between reads. |
| Outputs | `ODD`, `EVEN` (about 2.5 V RMS, limit ±10 V), `FUND` (±3 V) |
| Polyphony | Monophonic outputs. `CHORD` input: 1 to 5 channels. |
| CPU | About 9 % of one CPU core with 5 voices and 512 partials at a low pitch (Apple M4 Max, 48 kHz). Less at higher pitches and with fewer voices or partials. |

---

## 18. Formulas

This section is for users who want the exact rules. k is the partial number (1 to 512). The fundamental is partial 1.

**Level of partial k** (before the level correction):

    level(k) = fade(k) × k^(−γ) × comb(k)

- `fade(k)` is 1 for partials below `PARTIALS`, a fraction for the last partial, and 0 above.
- γ comes from `TILT`: γ = 3 at −100 %, 1 at 0 %, 0 at +100 % (linear between these points).

**Frequency of partial k** (as a multiple of the fundamental), with u = `TENSION` after the dead zone (−1 to +1):

    u = 0:  k
    u > 0:  k × √(1 + B(k² − 1)),   B = 0.05 u³
    u < 0:  k × (1 − C(k − 1)),     C = 0.02 |u|³

Then `FACTOR` multiplies this value for the partials of the selected bank (never for partial 1).

**Comb** (D = `DENSITY` 0 to 256, w = `WARP` 0 to 1, p = `PEAKING` 0 to 1):

    x       = (k − 1) / 511
    q       = 1 − 0.8 w
    comb(k) = |cos(π × D × 511/512 × x^q)| ^ (2^(8p − 4))

**Bank of partial k** (L = `BANK`): partial 1 goes to both outputs. For k ≥ 2, group = (k − 2) / |L| (whole number). Even groups (0, 2, 4 ...) go to `EVEN`, odd groups go to `ODD`.

**SPREAD**: the largest detune is 12 × s³ semitones (s = 0 to 1).

**Level correction**: each output is scaled so that its RMS level is about 2.45 V. For spectra with many partials of nearly the same level, the sum of the levels divided by 8 sets the scale instead, so the peaks stay near ±10 V.
