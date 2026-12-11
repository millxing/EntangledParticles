# Ripple: user manual

Ripple is a polyphonic formant oscillator for VCV Rack 2. It is part of the Entangled Particles plugin.

<p align="center"><img src="screenshots/Ripple.png" alt="Ripple panel" height="420"></p>

[← Back to the manual of all modules](../README.md)

**Contents**

1. [What Ripple does](#1-what-ripple-does)
2. [How a formant works](#2-how-a-formant-works)
3. [Quick start](#3-quick-start)
4. [Panel overview](#4-panel-overview)
5. [Pitch and FM](#5-pitch-and-fm)
6. [FREQ, RING, CHIRP and WAVE](#6-freq-ring-chirp-and-wave)
7. [Tracking](#7-tracking)
8. [Mix and outputs](#8-mix-and-outputs)
9. [Display](#9-display)
10. [CV input reference](#10-cv-input-reference)
11. [Patch ideas](#11-patch-ideas)
12. [Problems and solutions](#12-problems-and-solutions)
13. [Specifications](#13-specifications)
14. [Formulas](#14-formulas)

---

## 1. What Ripple does

Ripple makes a base tone and adds two short bursts of sound to each cycle. These bursts are **Formant A** and **Formant B**. Each has its own frequency, waveform and decay. Use one formant for a single resonant tone. Mix the two to put emphasis on two frequency regions at once.

Use `MAIN` to play the complete sound. Five other outputs give you the pure base tone, the two raw formant waves and the two decay envelopes. You can patch any of them back into Ripple.

**Credit:** Ripple is inspired by the XAOC Devices [Sofia](https://xaocdevices.com/main/sofia/), a hardware formant oscillator. The design follows the published Sofia manual. Ripple is not a copy: the code and the control curves are new, so the sound is similar but not the same. Ripple is not connected with or endorsed by XAOC Devices.

**Another VCV Rack module inspired by Sofia:** [Venom Sofia's Daughter](https://library.vcvrack.com/VenomOscillations/SofiasDaughter) by David Benham (a commercial module in the Venom Oscillations plugin). Ripple is a separate design and does not use its code.

---

## 2. How a formant works

Think of tapping a resonant object at regular intervals. The time between taps sets one frequency. The ringing after each tap has a frequency of its own. Ripple makes this effect electronically. Each formant starts a wave, turns its level up, and lets the level decay. A starts at the beginning of the fundamental cycle. B starts halfway through.

For example, at a fundamental of 100 Hz, A starts a new burst every 10 milliseconds. If its wave runs at 1,000 Hz, ten oscillations fit between starts. A long decay lets you hear most of those oscillations. A short decay leaves a brief pulse.

With steady controls, the whole pattern repeats at the fundamental frequency. Its harmonics can be strongest around the frequency of the burst. This region of emphasis is a **formant**. Moving it can give a held note a vowel-like change in tone.

---

## 3. Quick start

1. Add **Entangled Particles → Ripple**. Connect `MAIN` to your mixer at a low level. At the default settings you hear a continuous tone at middle C.
2. Turn `BLEND` fully clockwise. Turn `BALANCE` fully counterclockwise. You now hear formant A with its decay.
3. Sweep A’s `FREQ` slowly from the lower end to the middle. Listen for the resonance moving up while the note stays at middle C.
4. Hold `FREQ` still and turn A’s `RING` clockwise. More of the ringing comes through. Click A’s `WAVE` switch to hear the same burst with a square wave. The `FORMANT A` display draws each change.
5. Patch your keyboard or sequencer pitch to `V/OCT`. Play two notes an octave apart. Watch the `FORMANT A` display. Click the switch below A’s `FREQ` knob from `TRACK` to `FIXED`, then play the notes again. The fundamental still changes. The displayed A frequency now stays in place.
6. Bring `BALANCE` to the center to hear B as well. Turn `BLEND` back toward the center to bring in the base tone.

To restore the defaults, right-click the panel and select **Initialize**.

---

### Play a chord

1. Set your MIDI-to-CV module or sequencer to send polyphonic pitch. Connect its pitch output to `V/OCT`. A four-channel cable starts four independent voices.
2. Connect `MAIN` to a polyphonic VCA. For separate note lengths, send the matching polyphonic gates to a polyphonic envelope and connect its output to the VCA.
3. Connect the VCA to a mixer that sums polyphonic audio. Lower the mixer level when you add voices.

The pitch cable sets the channel count for all six outputs, up to 16. With no pitch cable Ripple runs one voice. Panel settings apply to every voice. A one-channel modulation signal applies to all voices. With a polyphonic modulation cable, each voice reads the matching channel. Voices beyond the end of that cable receive 0 V at that input.

---

## 4. Panel overview

The panel has three groups. `FORMANT A` is on the left, `FUNDAMENTAL` is in the centre and `FORMANT B` is on the right. Each group has its display above it.

Each group is made of columns. One column is one control. Read a column from top to bottom:

1. The large knob sets the value.
2. The switch selects a mode for that value.
3. The small knob sets the depth of the CV input.
4. The jack is the CV input.

The small knob and its jack are together in one light strip. The voltage at the jack adds to the large knob at the top of the same column.

| Area | Controls | Function |
|---|---|---|
| Displays | FORMANT A, FUNDAMENTAL, FORMANT B | Show the shape of each burst, the frequencies and the nearest note |
| FORMANT A, FORMANT B | FREQ, RING, CHIRP | Set the sound of the formant |
| Switches of each formant | TRACKING (two switches), WAVE | Select tracking and waveform |
| FUNDAMENTAL | PITCH, OCTAVE | Tune the fundamental |
| Switches of the fundamental | PITCH FM, GLOBAL FM | Select the FM mode |
| Dark strips | Eight small knobs, eight jacks | CV depth and CV input for the column |
| Mix row | BALANCE, BLEND, two CV jacks | Mix the sound |
| Bottom row | V/OCT input, six outputs | Pitch input and signal outputs |

The left `TRACKING` switch is below `FREQ`. It selects what happens to the ripple tuning when you play another note. The right `TRACKING` switch is below `RING`. It does the same for the decay.

In this manual, “A’s `FREQ` CV jack” is the jack at the bottom of A’s `FREQ` column. “A’s `FREQ` CV depth” is the small knob above that jack.

---

## 5. Pitch and FM

`PITCH` tunes continuously from −12 to +12 semitones. Center is zero. `OCTAVE` selects a register. At the default **8 ft** setting with no pitch input, the fundamental is 261.6 Hz. Each step from **64 ft** through **1 ft** raises pitch by one octave. The separate **Lo** setting gives about 1.02 Hz with the pitch knob centered. Use Lo to see individual bursts on a scope or use the impulse outputs as slow modulation.

`V/OCT` takes a standard pitch signal. Add 1 V to raise the note one octave. The `PITCH FM` column is below `PITCH`. The `GLOBAL FM` column is below `OCTAVE`. Each column has a mode switch, a depth knob and an input jack. Click the switch to select **TZ** (linear through-zero) or **EXP** (exponential). New modules default to TZ on both inputs, with both depth knobs at zero. Earlier patches open in EXP mode.

To hear through-zero FM, patch a bipolar sine oscillator into the `PITCH FM` jack and raise the `PITCH FM` depth knob. At full depth, with the other FM input at zero, −1 V stops the fundamental and −2 V runs it backward at its original speed. At half depth the stop point is −2 V. With a 100 Hz note, +0.5 V at full depth adds 50 Hz. The same voltage adds 100 Hz to a 200 Hz note.

Pitch FM acts first. In TZ mode, tracked ripple frequencies follow the signed pitch and tracked decay rates follow its magnitude. Global TZ FM adds an offset proportional to the magnitude of the pitch after pitch FM. When global FM stops the fundamental, the current bursts continue to ring and decay. New bursts start when the fundamental crosses their phase boundaries again. The fundamental readout shows a minus sign during reverse motion.

In EXP mode, +1 V at full depth doubles the incoming frequency and −1 V halves it. You can select a different mode for each jack.

| Input | What changes when you raise its voltage? |
|---|---|
| PITCH FM | The fundamental rises. Each formant property set to TRACK follows the pitch change. |
| GLOBAL FM | The fundamental rises and the bursts restart sooner. The formant frequency settings and decay times stay in place. |

To hear the difference, set A to a long decay, center its `CHIRP` and select both TRACK switches. Patch a slow triangle wave into the `PITCH FM` jack and raise its depth knob slightly. Then move the cable to the `GLOBAL FM` jack and use the same depth there. Watch the frequency readouts as you listen.

---

## 6. FREQ, RING, CHIRP and WAVE

### FREQ

Turn clockwise to raise the ripple frequency. The range is continuous, from 0.5 to 240 times the reference pitch. The knob has an exponential response. At the center the ratio is about 11, so even the lower half of its travel covers a wide range. The tracking switch selects the reference pitch.

### RING

Turn clockwise for a **longer** decay. At the low end only the start of the burst comes through. At the high end the formant can keep ringing almost to its next restart. Listen at `MAIN` or look at the matching `ENV` output to check this control. The raw formant output carries the wave at its level before decay.

### CHIRP

With the knob centered, the waves in a burst have equal spacing. Turn clockwise to start with a higher frequency and sweep down toward the `FREQ` setting. Turn counterclockwise to start lower and sweep up. A short decay emphasizes the beginning of this sweep. A long decay lets you hear more of its path.

### WAVE

Click to select `SINE` or `SQR`. SINE gives the burst a smooth wave. SQR adds harmonics and gives it a brighter, buzzier edge. The switch affects both the raw formant output and its contribution to the main mix.

### CV depth

`FREQ`, `RING` and `CHIRP` each have a CV jack and a small depth knob above it. The default depth is 0 %, so a new cable has no effect until you turn its depth knob. For `FREQ` and `RING`, 0 % is fully counterclockwise and 100 % (all of the voltage) is fully clockwise. `CHIRP` has 0 in its centre, so its depth knob goes from −100 % (fully counterclockwise) through 0 % (centre) to +100 % (fully clockwise). Below 0 %, the CV moves `CHIRP` in the opposite direction. This is the rule for all CV depth knobs of the plugin. Patches made before the `RING` and `CHIRP` depth knobs were added open with those two knobs fully clockwise, so they sound the same.

---

## 7. Tracking

Each formant has one tracking switch for frequency and another for decay. Both default to `TRACK`. The table describes a one-octave rise at `V/OCT`, within the oscillator’s frequency range and with steady FM.

| Setting | What happens one octave up? |
|---|---|
| FREQ TRACK | Ripple frequency doubles. The same number of waves fits in each fundamental cycle. |
| FREQ FIXED | Ripple frequency stays in Hz. Half as many waves fit before the next restart. |
| RING TRACK | Decay time halves. The envelope occupies the same fraction of the cycle. |
| RING FIXED | Decay time stays in seconds. The next restart comes sooner and can interrupt the decay. |

At middle C the TRACK and FIXED references coincide. Play another note to hear the difference. Global FM changes the restart rate in all four cases.

---

## 8. Mix and outputs

`BALANCE` crossfades between the two formants after decay. Turn left for A or right for B. `BLEND` crossfades between the base tone on the left and that formant mix on the right. The center of each control gives equal weights to its two sources. Both mix knobs affect `MAIN` only.

| Output | Signal | Range |
|---|---|---|
| MAIN | Mixed tone. The base tone here has mild saturation. | −5 to +5 V |
| FUND | Pure sine at the fundamental frequency | −5 to +5 V |
| A OUT, B OUT | Individual ripple waves before decay | −5 to +5 V |
| ENV A, ENV B | Individual decay envelopes. Each restarts once per fundamental cycle. | 0 to +8 V |

To use Ripple as a voice, patch `MAIN` through a VCA and open the VCA with a separate note envelope. The envelope outputs repeat for as long as the oscillator runs.

---

## 9. Display

Each group has its display above it. In a polyphonic patch, the displays and the blue modulation marks show voice 1.

### FORMANT A and FORMANT B

Right-click the panel and choose **Display color** for the waveform and readouts. Green is the default. **Panel theme** selects Dark (default) or Light. Rack saves both choices with the patch. [Panel and display examples](../README.md#panel-theme-and-display-color).

Each formant display shows one burst, from the start of the burst to the start of the next burst. The grey lines show the decay envelope. The picture changes when you turn a knob of that formant, click its `WAVE` switch, or send a voltage to one of its CV jacks.

| You change | You see |
|---|---|
| FREQ | More or fewer waves in the burst |
| RING | The burst fades sooner or later |
| CHIRP | The waves are closer together at the start or at the end |
| WAVE | Round waves or square waves |
| A tracking switch, then the note | With FIXED, the number of waves or the length of the fade changes with the note |

When a burst has too many waves to draw one at a time, the display shows a solid shape. The edge of that shape is the decay envelope.

The picture shows the burst for the note that you play, without FM. Fast FM would make the picture unsteady.

The number at the top right is the formant’s nominal ripple frequency after `FREQ` modulation and tracking. With `CHIRP` centered, this is the frequency within the burst. With `CHIRP` applied, it is the frequency approached at the end of the sweep.

### FUNDAMENTAL

The centre display shows the base frequency after pitch and both FM inputs. Below it is the nearest note and the distance from that note in cents (ct). For example, `C4 +0 ct` is middle C. Use this line to tune `PITCH`. A minus sign in front of the frequency shows reverse motion during through-zero FM.

The frequency values can extend beyond the audible range.

### Modulation marks

When a cable is connected to a `FREQ`, `RING`, `CHIRP`, `BALANCE` or `BLEND` CV jack, a blue mark around the corresponding knob shows the setting after modulation.

---

## 10. CV input reference

| Jack | Input range | Action |
|---|---|---|
| V/OCT | ±10 V | Adds pitch at 1 V per octave |
| PITCH FM | ±10 V | Adds pitch before tracking. The knob above the jack sets the depth. |
| GLOBAL FM | ±10 V | Adds pitch after tracking. The knob above the jack sets the depth. |
| `FREQ` CV (A, B) | ±10 V | Adds to the `FREQ` knob position. The knob above the jack sets the depth. |
| `RING` CV (A, B) | ±10 V | Positive voltage lengthens the decay. Negative voltage shortens it. The knob above the jack sets the depth. |
| `CHIRP` CV (A, B) | ±10 V | From center, +10 V gives maximum downward sweep. −10 V gives maximum upward sweep. The knob above the jack sets the depth. |
| CV, left of `BALANCE` | ±5 V | Positive voltage moves the balance toward B. Negative voltage moves it toward A. |
| CV, right of `BLEND` | ±5 V | Positive voltage brings in the formants. Negative voltage brings in the base tone. |

CV adds to the knob setting and stops at the control limits. For example, with `BALANCE` centered, −2.5 V selects A alone and +2.5 V selects B alone. With A’s `FREQ` CV depth fully clockwise, +1 V moves A’s `FREQ` up by one tenth of the knob travel. With the depth at half, +1 V moves it by one twentieth. The damp CV depth has the same scale. With A’s warp CV depth fully clockwise, +1 V moves A’s warp by one twentieth of the knob travel.

The `BALANCE` and `BLEND` CV jacks have no depth knob.

---

## 11. Patch ideas

### Two vowel colors

1. Set both `FREQ` tracking switches to FIXED and both `WAVE` switches to SINE. Set `BLEND` near the formant end.
2. Hold a low note. Set BALANCE fully left and tune A until you hear a low resonance. Turn fully right and tune B to a higher resonance.
3. Center BALANCE. Patch a slow triangle LFO into the CV jack on its left. Scale the LFO to ±2.5 V for a full sweep between the two colors.
4. Play a melody. The resonances keep their frequencies as the notes change.

### A burst modulates B

1. Isolate B at MAIN. Set B’s `FREQ` in the lower third of its range and its `CHIRP` to center.
2. Keep B’s `FREQ` CV depth at zero. Connect `ENV A` to B’s `FREQ` CV jack. Slowly raise the depth knob. Watch the `FORMANT B` display.
3. Change A’s RING. You are changing how long A pushes B’s ripple frequency upward. A can be absent from the audio mix and still supply this modulation.

### Alternating envelopes

1. Select Lo and center PITCH. Connect ENV A and ENV B to two scope channels. You see two decay curves with their starts half a cycle apart.
2. Route each envelope to a different VCA’s CV input and feed each VCA a different sound source.
3. Set the two RING switches to TRACK. Adjust the two RING knobs for short or overlapping pulses. Use PITCH to change the tempo.

---

## 12. Problems and solutions

| What you hear or see | What to check |
|---|---|
| Turning FREQ has little effect at MAIN. | Turn BLEND toward the formants. Use BALANCE to select the formant you are editing. |
| RING changes ENV A, but A OUT sounds the same. | A OUT is the raw wave. Listen to MAIN with A isolated to hear its decay. |
| Both tracking settings sound identical. | At middle C they share the same reference. Compare notes an octave apart using V/OCT. |
| I hear only one note of a chord. | Check the channel count at V/OCT. Follow MAIN through the VCA and mixer to find where the other channels stop. |
| A high formant becomes quiet or disappears. | Turn down its FREQ or lower the pitch. Ripple fades waves near half the Rack sample rate to reduce aliasing. |
| The FM cable has no effect. | Raise the depth knob above the FM jack. Both knobs start at zero. |
| A `FREQ`, `RING` or `CHIRP` cable has no effect. | Raise the depth knob above that jack. |
| A CV sweep stops before the LFO turns around. | The control reached its limit. Reduce the input amplitude or move the knob closer to center. |
| The sound continues when I release a key. | Ripple runs continuously. Use a gate-controlled envelope and a VCA to shape each note. |

---

## 13. Specifications

| Item | Value |
|---|---|
| Width | 26 HP |
| Voice | 1 to 16 voices. Each voice has one fundamental and two formants. |
| Fundamental range | 0.4 Hz to 12 kHz with exponential FM. Active TZ modulation can pass through 0 Hz and reach −12 kHz. |
| Tuning | ±12 semitones plus eight register settings, including Lo |
| Ripple frequency (`FREQ`) | 0.5 to 240 times the selected reference frequency |
| Processing | Four internal steps per Rack sample, followed by low-pass filtering on each output |
| Controls and display | Knobs and CV read every sample. Displays and modulation indicators updated every 256 samples. |
| Connections | 11 inputs and 6 outputs |

---

## 14. Formulas

These rules describe one formant with steady controls and a forward-running fundamental. During TZ modulation, the engine accumulates ripple phase and decay over time between burst starts. Let **f** be the fundamental after both FM inputs. Let **r** and **d** be the `FREQ` and `RING` knob positions after CV, each from 0 to 1. Let **w** be `CHIRP` from −1 to +1. For each of these, value after CV = knob position + (voltage / 10 V) × CV depth. Each tracking switch supplies its own reference frequency. TRACK uses pitch before global FM. FIXED uses middle C, about 261.626 Hz.

    nominal ripple frequency = 0.5 × 480^r × frequency reference
    decay rate per second    = 460 × 0.00025^d × decay reference

Let **u** be the fraction of the cycle since this formant last started, from 0 to just under 1. For A, u starts at the fundamental’s phase zero. For B, it starts halfway through the cycle.

    ripple phase in cycles = (nominal ripple frequency / f) × u × [1 + w × (1 − u/2)]
    envelope level         = exp(−decay rate per second × u / f)
    ENV output voltage     = 8 × envelope level, before output filtering

At zero `CHIRP`, the ripple phase advances at a constant rate. At maximum positive `CHIRP`, the burst starts at twice its nominal frequency. At maximum negative `CHIRP`, it starts at zero. In both cases it approaches the nominal frequency as the burst ends.
