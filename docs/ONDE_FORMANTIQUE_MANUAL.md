# Onde Formantique

![Onde Formantique panel](screenshots/OndeFormantique.png)

Onde Formantique is a 48 HP voice that can sing. It is built from four formants. A formant is a short burst of a wave, and its frequency gives the sound a strong tone in that region. Put four of them at the right frequencies and the ear hears a vowel.

One knob, `VOWEL`, sweeps the whole voice from A through E, I and O to U, and a CV can do the sweep for you. From there you can take each formant apart and shape it by hand: how long its burst rings, whether its pitch chirps up or down, how softly it starts. `MASK` drops bursts in a pattern, which pulls the pitch down and adds rhythm, and each formant can swap its internal wave for an external signal, so the bursts can shape a sound you patch in. Five screens show each burst and the state of the voice while you work. It is polyphonic too, with up to 16 voices (see [section 11](#11-polyphony)).

**Credit:** The name is from FOF synthesis (*fonction d'onde formantique*, formant wave function), a method that Xavier Rodet and his group made at IRCAM. Inspired by the XAOC Devices [Sofia](https://xaocdevices.com/main/sofia/) hardware formant oscillator (independent implementation; not affiliated with XAOC Devices).

Onde Formantique is part of the Entangled Particles plugin. Go back to the [Entangled Particles manual](../README.md).

Onde Formantique has 8 factory presets, and they are a quick way to hear its range. Right-click the panel and choose **Preset**. See [Factory presets](../README.md#factory-presets).

**Contents**

| Section | What it covers |
|---|---|
| [1. How Onde Formantique works](#1-how-onde-formantique-works) | The idea of a burst and of the four formants |
| [2. Sweep the vowels](#2-sweep-the-vowels) | A first sound in six steps |
| [3. Panel overview](#3-panel-overview) | Where the controls are |
| [4. Vowel control](#4-vowel-control) | Vowel table and level weights |
| [5. Shape each formant](#5-shape-each-formant) | FREQ, RING, CHIRP, RISE, LEVEL, tracking, WAVE, EXT |
| [6. Timing and mix](#6-timing-and-mix) | START, MASK, RESET, BALANCE, BLEND |
| [7. Pitch and FM](#7-pitch-and-fm) | PITCH, OCTAVE, V/OCT, PITCH FM, GLOBAL FM |
| [8. Displays](#8-displays) | Burst screens, center screen, spectrum |
| [9. Reference tables](#9-reference-tables) | Every jack, knob, switch and depth knob |
| [10. Right-click menu](#10-right-click-menu) | Menu items, values and defaults |
| [11. Polyphony](#11-polyphony) | Channels and CV |
| [12. Saved with the patch](#12-saved-with-the-patch) | What Rack stores |
| [13. Patch examples](#13-patch-examples) | Vowel pad, talking bass, external carrier, round robin |
| [14. Problems](#14-problems) | Symptom, reason, action |
| [15. Specifications and formulas](#15-specifications-and-formulas) | Numbers from the code |

---

## 1. How Onde Formantique works

The idea is small, and once you have it the whole panel makes sense. Onde Formantique makes a sine wave called the fundamental. In each cycle of the fundamental, each formant starts a new burst. A burst is a wave that fades out. Each formant has its own wave frequency, fade time and level.

At the start of each burst, the fade restarts, so the pattern repeats at the fundamental frequency. That is the pitch you hear. The sound then has strong harmonics near the wave frequency of each formant, and those are the tone. Four formants at the right frequencies sound like a vowel.

The VOWEL knob sets the four wave frequencies and four level weights for you. You can then change each formant by hand.

---

## 2. Sweep the vowels

Here is a first sound. It shows you the two ideas at the heart of this module: vowels and masks.

1. Connect `MAIN` to a mixer. Start at a low level.
2. Keep the four `FREQ` knobs at noon and the frequency switches at **FIXED**. Play a low note, near C3. With no cable at `V/OCT`, the module plays C3 on its own.
3. Turn `VOWEL` slowly from A through E, I and O to U. The center screen shows the vowel, or the mix between two vowels.
4. For an automatic sweep, set `VOWEL` fully counterclockwise. Then connect a slow 0–10 V triangle wave to the `VOWEL` jack below `START`.
5. Set `BLEND` fully clockwise and `MASK` to 2. Listen for the lower pitch. Try 3, then switch `START` to **STEP**.

To get back to the defaults, right-click the panel and select **Initialize**. See [section 10](#10-right-click-menu) for what Initialize does not change.

---

## 3. Panel overview

The panel is wide, but it repeats itself, so there is less to learn than it seems. It has five groups. From left to right they are formant A, formant B, the center group, formant C and formant D. Each group has a screen above it. The spectrum view covers all five screens.

**Formant group (A, B, C, D).** Each group has the same layout, so learn one and you know all four. Read it from top to bottom:

1. Three large knobs: `FREQ`, `RING` and `CHIRP`.
2. Below each knob, a switch. Under `FREQ` and `RING`, the two switches are **FIXED** or **TRACK**. They share the label `TRACKING`. Under `CHIRP`, the switch is **SINE** or **SQR**. Its label is `WAVE`.
3. Below each switch, a dark strip. It holds a small depth knob and a CV jack.
4. A bottom row with the `RISE` knob, the `LEVEL` knob and the `EXT` jack.

**Center group.** From top to bottom:

1. Three large knobs: `PITCH`, `OCTAVE` and `VOWEL`.
2. Three switches: `PITCH FM` (**EXP** or **TZ**), `GLOBAL FM` (**EXP** or **TZ**) and `START` (**ALL** or **STEP**).
3. Three dark strips. The first two each hold a depth knob and a jack for `PITCH FM` and `GLOBAL FM`. The third holds the `VOWEL` jack. It has no depth knob.
4. The `BALANCE`, `BLEND` and `MASK` knobs.

**Bottom row, from left to right:**

| Position | Jacks |
|---|---|
| Under formant A | `V/OCT`, `GATE`, `RESET` (inputs) |
| Under formant B | `A OUT`, `B OUT`, `MAIN` |
| Under the center group | `BAL CV`, `BLEND CV`, `MASK CV` (inputs) |
| Under formant C | `FUND`, `C OUT`, `D OUT` |
| Under formant D | `V/OCT OUT`, `GATE OUT` |

The rule for CV is the same across the panel: the voltage at a CV jack adds to the knob in the same column, and the small depth knob above the jack sets how much of that voltage you use. In this manual, "the `FREQ` jack of A" means the jack in the `FREQ` column of formant A.

---

## 4. Vowel control

`VOWEL` is the one control that moves all four formants at once. The knob and the voltage add together. The voltages in the table apply with the knob at A. Between positions, frequency and level change continuously, so a sweep glides from one vowel into the next. These are the starting frequencies for this instrument, in Hz.

| Vowel | Voltage | Formant A | Formant B | Formant C | Formant D |
|---|---|---|---|---|---|
| A | 0 V | 800 | 1150 | 2850 | 3500 |
| E | 2.5 V | 500 | 1800 | 2550 | 3450 |
| I | 5 V | 280 | 2250 | 3000 | 3550 |
| O | 7.5 V | 500 | 800 | 2600 | 3400 |
| U | 10 V | 325 | 700 | 2350 | 3250 |

Each vowel also has a level weight for each formant. The higher formants are quieter, which keeps the vowel round. The `LEVEL` knob of the formant multiplies the weight.

| Vowel | Weight A | Weight B | Weight C | Weight D |
|---|---|---|---|---|
| A | 1 | 0.65 | 0.32 | 0.16 |
| E | 1 | 0.54 | 0.40 | 0.18 |
| I | 1 | 0.48 | 0.32 | 0.20 |
| O | 1 | 0.75 | 0.17 | 0.09 |
| U | 1 | 0.42 | 0.10 | 0.06 |

The `VOWEL` knob goes from 0 (A) to 4 (U). The voltage at the `VOWEL` jack is divided by 10 V and limited to ±1. The result is multiplied by 4 and added to the knob. So +10 V moves four vowel steps, and a negative voltage moves toward A. The sum stops at A and at U.

With one voice, the center screen shows a mix between two vowels as `A > E 50%`.

---

## 5. Shape each formant

The vowel gives you a starting point. These controls are where you leave it behind. All four sections have the same controls. A good way to work is to use **LEVEL** to silence three sections while you adjust the fourth.

| Control | Effect |
|---|---|
| FREQ | Changes the frequency from three octaves below to three octaves above the vowel setting. Noon keeps the table value. |
| RING | Turns a short burst into a longer one as you turn clockwise. |
| CHIRP | At noon the frequency is constant. To the right it starts high and falls. To the left it starts low and rises. |
| FIXED / TRACK | The left switch controls frequency. The right switch controls decay rate. FIXED keeps the value independent of pitch. TRACK scales the value with pitch relative to C4. |
| WAVE | Selects a sine or square wave. |
| RISE | Sets the soft start from zero to half a cycle. A long rise with a short ring can make a burst very quiet. |
| LEVEL | Sets the level of the formant in `MAIN`. |
| EXT | Replaces the internal wave for this formant with an external signal up to ±5 V. RISE, RING, LEVEL and MASK still work. The screen shows the envelope. |

The small knobs above the CV jacks set the CV depth for **FREQ**, **RING** and **CHIRP**. They start at zero, so turn one up after you patch a cable. A negative depth reverses the effect on **CHIRP**.

### FREQ

The range is from −3 to +3 octaves, and the knob shows octaves. The default is noon (0 oct). The knob has an exponential response, so each octave takes the same turn of the knob.

### RING

RING sets how fast the burst fades, which is the difference between a click and a ringing tone. The first 10 % of the knob covers the shortest clicks. From 10 % to 60 %, you have finer control over the ringing tone. In FIXED mode, the fade takes about 0.18 ms at 10 %, 0.33 ms at 25 % and 0.94 ms at 50 %. Settings from 68 % up sound the same as in earlier versions.

Times are for a fall to 37 % of the level. At 0 % this takes about 1/460 of a cycle. At the default of 68 % it takes about 0.6 of a cycle. At 100 % it takes about 8.7 cycles. In FIXED mode, one cycle is one cycle of C4. In TRACK mode, one cycle is one cycle of the pitch. A new burst always restarts the fade.

### CHIRP

CHIRP bends the wave frequency during the burst. At +100 %, the burst starts at twice its nominal frequency. At −100 %, it starts at zero. In both cases the frequency moves in a straight line to the nominal frequency at the end of one cycle. After that, the frequency stays at the nominal value.

### RISE

RISE sets how long the burst takes to reach full level, so it softens the start of each burst. The knob shows 0 to 50 % of a cycle. The default is 12 % on the knob, which shows 6 % of a cycle. The rise follows a smooth S shape. The rise time counts in cycles of the fundamental, so it stops if the fundamental stops.

### Tracking

The two tracking switches decide whether a formant holds still while you play, as a vowel does, or follows the notes.

| Setting | Frequency switch | Ring switch |
|---|---|---|
| FIXED (default) | The wave frequency does not change with pitch. | The fade time does not change with pitch. It uses C4 as the reference. |
| TRACK | The wave frequency scales with the pitch, with C4 (261.6 Hz) as the reference. | The fade time scales with the pitch. The burst has the same shape at every note. |

TRACK uses the pitch after `PITCH FM` and before `GLOBAL FM`. At the default octave (**16 ft**), the pitch is C3. TRACK frequencies are then one half of the table values.

### WAVE

**SINE** gives a smooth burst. **SQR** gives a square wave with more harmonics. A wave fades out when its frequency is high. The fade starts at one quarter of the Rack sample rate and ends at one half. At 48 kHz, that is 12 kHz to 24 kHz. This rule applies to the internal waves only.

### EXT

Patch a cable into the `EXT` jack and the formant uses that signal in place of its internal wave, so the burst envelope now chops up your own sound. The signal is limited to ±5 V. `A OUT` (or B, C, D) then gives the same signal, limited to ±5 V. `FREQ`, `CHIRP` and `WAVE` have no effect on this formant. The burst screen shows `EXT` in place of a frequency.

---

## 6. Timing and mix

These controls set when the bursts start, which of them play, and how the parts are mixed.

- **START** at **ALL** starts all bursts together. **STEP** starts A, B, C and D a quarter cycle apart. With STEP, the formants B, C and D stay silent until their first start. Each change of this switch restarts the fundamental and the mask pattern.
- **MASK** plays one burst every 1 to 8 cycles. With one voice, eight marks on the center display show the pattern. A change takes effect at the next burst boundary. **RESET** restarts the fundamental and the pattern. The fundamental keeps running through skipped bursts.
- **RESET** reacts to a rise through 1 V. The input must fall below 0.1 V before it can trigger again. A restart sets the wave, the fade and the rise of every formant back to the start.
- **BALANCE** mixes A and B as a pair against C and D. **BLEND** goes from the fundamental to the formants. At full clockwise you hear only the bursts. A 10 V change covers the full travel of either mix knob. **MASK CV** takes 10 V for its full range.
- **MAIN** is the mix. **FUND** is the sine fundamental. **A OUT** through **D OUT** give the waves before the envelopes.

`BALANCE` at 0 % plays A and B only. At 100 % it plays C and D only. At 50 % each of the four gets half of its level. `BLEND` at 0 % gives the fundamental only. The sum of the four formants passes through a soft limiter before the mix. The fundamental does not.

The separate outputs are raw material for the rest of your patch. `A OUT` to `D OUT` have no envelope, no mask, no `LEVEL` and no `BALANCE`.

---

## 7. Pitch and FM

`PITCH` tunes from −12 to +12 semitones, and `OCTAVE` selects a register. With no pitch cable and `PITCH` at zero, the fundamental has these values.

| OCTAVE | Lo | 64 ft | 32 ft | 16 ft (default) | 8 ft | 4 ft | 2 ft | 1 ft |
|---|---|---|---|---|---|---|---|---|
| Frequency (Hz) | 1.02 | 32.7 | 65.4 | 130.8 | 261.6 | 523.3 | 1046.5 | 2093.0 |

Use **Lo** to see single bursts on a scope.

`V/OCT` takes a standard pitch signal. Add 1 V to raise the note one octave. The input stops at ±10 V.

There are two FM inputs, and they do different things to a formant sound. The `PITCH FM` and `GLOBAL FM` columns each have a mode switch, a depth knob and an input jack. The switch selects **EXP** (exponential) or **TZ** (linear through-zero). The default is TZ for both. Both depth knobs start at 0 %.

- In **EXP** mode, +1 V at full depth doubles the frequency. −1 V halves it.
- In **TZ** mode, +1 V at full depth doubles the frequency. −1 V stops it. −2 V runs it backward at its original speed. At half depth the stop point is −2 V.

`PITCH FM` acts first. `GLOBAL FM` acts on the result. The final frequency stops at ±12 kHz.

| Input | What changes when you raise its voltage? |
|---|---|
| PITCH FM | The fundamental rises. Each formant property set to TRACK follows the pitch change. |
| GLOBAL FM | The fundamental rises and the bursts restart sooner. The formant frequencies and the fade times stay in place. |

When the fundamental runs backward, the single-voice display shows a minus sign before the frequency. When it stops, the current bursts keep ringing and fading. New bursts start when the fundamental moves again.

The difference is easier to hear than to read about. Set A to a long ring and select both TRACK switches. Patch a slow triangle wave into the `PITCH FM` jack and raise its depth knob slightly. Then move the cable to the `GLOBAL FM` jack and use the same depth. Watch the screen of A as you listen.

---

## 8. Displays

The screens are there so you can see a burst while you shape it. Onde Formantique has four burst screens, one center screen and a spectrum view. In a polyphonic patch, the center screen shows every vowel. In [round robin](#11-polyphony), the burst screens and the modulation marks follow the newest note. To hold them on the first voice, right-click and choose **Voice shown → Voice 1**. In Direct mode they always show voice 1. The spectrum always shows voice 1. The screens update about every 256 samples.

### Burst screens (A, B, C, D)

Each burst screen shows one burst, from its start to the start of the next burst. It shows the burst at the pitch set by the knobs and `V/OCT`, without FM. The grey lines show the fade, with `RISE` included. The screen changes when you turn a knob of the formant, click its switch, or change the vowel.

At the top left, the screen shows `FORMANT A` (or B, C, D). At the top right, it shows the nominal frequency of the formant, after `FREQ`, the vowel and tracking. `CHIRP` does not change this number. The unit changes with the size of the number.

| Value | Format |
|---|---|
| Below 1000 Hz | One decimal, for example `800.0 Hz` |
| 1000 Hz to below 10 kHz | Whole Hz, for example `2850 Hz` |
| 10 kHz to below 100 kHz | One decimal in kHz |
| 100 kHz and above | Whole kHz |

When a cable is in the `EXT` jack, the screen shows `EXT` in place of the frequency. It then draws the fade only, because the module cannot know the wave.

When a burst has too many waves to draw one by one, the screen shows a solid shape. The edge of that shape is the fade.

### Center screen

With **one voice**, the center screen has three parts.

1. The top line shows the nearest note, the distance from that note in cents (ct), and the fundamental frequency in HZ. For example, `C3 +0 ct   130.8 HZ`. The frequency includes both FM inputs. A minus sign shows backward motion. Below 0.4 Hz the note shows `---`.
2. The middle line shows the vowel, such as `A`, or a mix such as `A > E 50%`. With a `VOWEL` cable, this shows the vowel in use.
3. The bottom row shows eight marks. A bright mark is a cycle with a burst. A dim mark is a skipped cycle. The pattern follows `MASK`, including `MASK CV`.

With **two or more voices**, the center screen switches to an A–E–I–O–U scale. Each numbered row shows the vowel that voice is using after modulation. Dots keep moving between gates, even while an external envelope is closed. A dot halfway between E and I means an equal mix of those vowels.

- **2–4 voices** share one full-width scale.
- **5–8 voices** use two scales. Voices 1–4 are on the left and 5–8 on the right.
- **9–16 voices** use two compact scales. Voices 1–8 are on the left and 9–16 on the right.

The colors follow Orbitz’s channel order. Voice 1 uses the selected display color, and the other voices leave out the color closest to it. Choose the same display color on both modules to match all the voices.

### Modulation marks

When a cable is in the `FREQ`, `RING`, `CHIRP`, `BALANCE`, `BLEND`, `VOWEL` or `MASK` jack, a mark around the matching knob shows the value in use. A blue arc runs from the knob setting to the value in use, and a blue dot marks that value. The knob does not move, so you see both your setting and what the CV does to it. `RISE`, `LEVEL`, `PITCH` and `OCTAVE` have no marks.

### Spectrum view

To see the formants as peaks, right-click the panel and select **Show spectrum of MAIN**. The spectrum then covers all five screens. It shows channel 1 of `MAIN`. The title reads `MAIN   CH 1`.

- The frequency scale covers nine octaves, from 40 Hz to 20.5 kHz. Marks are at 40, 80, 160, 320, 640 Hz, then 1.3K, 2.6K, 5.1K, 10.2K and 20.5K.
- The height scale covers 60 dB. Full height is a 5 V peak sine wave.
- The view has 96 columns. It uses a window of 2048 samples.
- Click the spectrum with the left mouse button to return to the burst screens.

The spectrum works when nothing is connected to `MAIN`.

### Display color and panel theme

Right-click the panel and select **Display color** for the ink of the screens. Select **Panel theme** for a light or a dark panel. See [section 10](#10-right-click-menu).

---

## 9. Reference tables

### Inputs

| Jack | Where | Range | Polyphony | Action |
|---|---|---|---|---|
| V/OCT | Bottom row, under A | ±10 V | Per channel | Pitch, 1 V per octave. |
| PITCH FM | Center strip, left | ±10 V | Per channel | Adds frequency modulation before tracking. Its depth knob is above the jack. |
| GLOBAL FM | Center strip, middle | ±10 V | Per channel | Adds frequency modulation after tracking. Its depth knob is above the jack. |
| VOWEL | Center strip, right | ±10 V | Per channel | Adds to the `VOWEL` knob: 2.5 V for each vowel step, so +10 V adds four steps. No depth knob. |
| BAL CV | Bottom row, center | ±10 V | Per channel | Adds to `BALANCE`. With the knob fully left, +5 V selects the midpoint and +10 V selects the right end. No depth knob. |
| BLEND CV | Bottom row, center | ±10 V | Per channel | Adds to `BLEND`. With the knob fully left, +5 V selects the midpoint and +10 V selects the right end. No depth knob. |
| MASK CV | Bottom row, center | ±10 V | Per channel | Adds to the `MASK` knob: 10 V for the full range, so +10 V adds 7 to `MASK`. The result is rounded and stops at 1 and 8. No depth knob. |
| GATE | Bottom row, under A | Rising edge at 1 V, rearm at 0.1 V | Per channel | Advances the round robin or passes through in Direct mode. |
| RESET | Bottom row, under A | Trigger above 1 V | Per channel | Restarts the fundamental and the mask pattern of that channel. |
| FREQ (A to D) | Strip under `FREQ` | ±10 V | Per channel | Adds to the `FREQ` knob. Its depth knob is above the jack. |
| RING (A to D) | Strip under `RING` | ±10 V | Per channel | A positive voltage makes the burst longer. Its depth knob is above the jack. |
| CHIRP (A to D) | Strip under `CHIRP` | ±10 V | Per channel | Adds to `CHIRP`. Its depth knob is above the jack. |
| EXT (A to D) | Bottom of formant group | ±5 V | Per channel | An external wave that takes the place of the internal wave. |

"Per channel" works the same way at every input. A cable with one channel applies to all voices, so one LFO can move every voice together. A cable with several channels gives each voice its own channel. A voice beyond the end of that cable gets 0 V. A value that is not a number counts as 0 V.

### Outputs

| Jack | Signal | Range | Polyphony |
|---|---|---|---|
| MAIN | The mix of the fundamental and the four formants. | −5 to +5 V | One per voice |
| FUND | A sine at the fundamental frequency. | −5 to +5 V | One per voice |
| A OUT to D OUT | The wave of each formant before the envelope. With a cable at `EXT`, this is the external signal. | −5 to +5 V | One per voice |
| V/OCT OUT | Pitch before the pitch knob, octave switch and FM | Input voltage | One per voice |
| GATE OUT | Gate with its original voltage and length | Input voltage | One per voice |

See [Polyphony](#11-polyphony) for how the module sets the channel count.

### Knobs, center group

| Knob | Range | Default | Unit |
|---|---|---|---|
| PITCH | −12 to +12 | 0 | Semitones |
| OCTAVE | Lo, 64 ft, 32 ft, 16 ft, 8 ft, 4 ft, 2 ft, 1 ft | 16 ft | Steps |
| VOWEL | A to U (0 to 4) | A | Vowel |
| BALANCE | 0 to 100 | 50 | % (A + B to C + D) |
| BLEND | 0 to 100 | 90 | % (fundamental to formants) |
| MASK | 1 to 8, whole numbers | 1 | Cycles per burst |

### Knobs, each formant (A to D)

| Knob | Range | Default | Unit |
|---|---|---|---|
| FREQ | −3 to +3 | 0 (noon) | Octaves |
| RING | 0 to 100 | 68 | % |
| CHIRP | −100 to +100 | 0 | % |
| RISE | 0 to 100 on the knob (shows 0 to 50) | 12 (shows 6) | % of a cycle |
| LEVEL | 0 to 100 | 80 | % |

### Switches

| Switch | Values | Default |
|---|---|---|
| PITCH FM | EXP, TZ | TZ |
| GLOBAL FM | EXP, TZ | TZ |
| START | ALL, STEP | ALL |
| TRACKING, left (each formant) | FIXED, TRACK | FIXED |
| TRACKING, right (each formant) | FIXED, TRACK | FIXED |
| WAVE (each formant) | SINE, SQR | SINE |

Click a switch to go to its next value.

### Depth knobs

| Depth knob | Range | Default | Notes |
|---|---|---|---|
| PITCH FM | 0 to 100 % | 0 % | In both modes, the voltage times the depth gives the FM amount. |
| GLOBAL FM | 0 to 100 % | 0 % | Same rule. |
| FREQ (each formant) | 0 to 100 % | 0 % | At 100 %, 10 V moves `FREQ` over its full travel. |
| RING (each formant) | 0 to 100 % | 0 % | At 100 %, 10 V moves `RING` over its full travel. |
| CHIRP (each formant) | −100 to +100 % | 0 % | At 100 %, 10 V moves `CHIRP` over its full travel. Negative depth reverses the direction. |

For `FREQ`, `RING` and `CHIRP`, the voltage is limited to ±10 V. The fraction of full knob travel added to the current position is (voltage / 10 V) times depth, where 100 % depth is 1. The result stops at the ends of the knob. For example, with the `FREQ` depth at 100 %, +1 V moves `FREQ` by 0.6 octave. With the depth at 50 %, +1 V moves it by 0.3 octave.

At 100 % depth, set `CHIRP` fully left for a 0 to 10 V sweep, or set it to noon for a −5 to +5 V sweep. Both sweeps go from −100 % through zero to +100 %. To keep the same sound in a patch made before this change, halve the previous `CHIRP` CV depth.

The `VOWEL`, `BAL CV`, `BLEND CV` and `MASK CV` jacks have no depth knob. They add at full scale.

---

## 10. Right-click menu

Right-click an empty part of the panel. The Onde Formantique items are below the standard Rack items, after a separator.

| Item | Values | Default |
|---|---|---|
| Voice assignment | Direct, 2, 3, 4 or 8 voices | Direct |
| Pitch behavior | Latch, Follow | Latch |
| Voice shown | Newest note, Voice 1 | Newest note |
| Show spectrum of MAIN | Checked or not checked | Not checked |
| Panel theme | Light, Dark | Dark |
| Display color | Green, Amber, Cyan, Magenta, White, Red | Green |

**Initialize** sets all knobs and switches back to their defaults. It also restores Direct, Latch and Newest note, sets **Display color** to Green and turns the spectrum off. **Panel theme** stays as it is.

The menu items also exist as hidden parameters named `Menu: Voice assignment`, `Menu: Pitch behavior`, `Menu: Voice shown`, `Menu: Panel theme`, `Menu: Display color` and `Menu: Show spectrum`, so controller software can reach them.

---

## 11. Polyphony

Onde Formantique is a full polyphonic voice. Play a chord into `V/OCT` and you get a choir: up to 16 voices, each one a complete set of four formants.

**Direct** uses the larger channel count of `V/OCT` and `GATE` (1 to 16). Pitch and gate pass through to the matching outputs. A mono signal goes to all voices.

For **round robin**, select 2, 3, 4 or 8 voices under **Voice assignment** and connect a mono gate or trigger. With four voices, successive rising edges go to channels 1, 2, 3, 4, then back to 1. Each channel keeps its pitch while other notes play. `GATE OUT` sends each pulse to the same channel as its pitch. All outputs have the selected width. Changing the active routing or voice count starts a new cycle on the next rising edge. A new voice count keeps the pitch of the notes that are still ringing.

**Latch** captures pitch at each rising edge. **Follow** lets only the newest voice follow pitch changes until the next rising edge, even after the gate goes low. The previous note holds its last pitch. A pitch that passes through a quantizer or another module on its way here arrives slightly after its gate. Onde Formantique allows 32 samples (0.7 ms at 48 kHz) for the two to meet, so each note still gets its own pitch. The pitch output can drive a second oscillator with its own octave and tuning settings.

A polyphonic pitch or gate automatically engages Direct. Unplugging the gate also restores Direct. The selected count returns when you reconnect a mono gate with mono or unpatched pitch. Polyphonic modulation never changes the routing. Factory presets keep your voice assignment, pitch behavior and voice shown, so you can try them while a sequence plays.

The oscillators run continuously. Use `GATE OUT` with an external envelope and VCA to shape individual notes. `RESET` still restarts the fundamental and mask without advancing the assignment.

Each voice has its own fundamental, its own four bursts and its own mask pattern. The panel knobs and switches apply to every voice, so one setting shapes the whole chord. The CV inputs follow the rule in [section 9](#inputs): a mono cable moves all voices together, and a polyphonic cable gives each voice its own value. That lets every note of a chord have its own vowel, its own balance or its own formant shape. The [center screen](#center-screen) tracks all voices.

When the channel count rises, the new voices start from the beginning of a cycle. When the module is reset, all voices restart.

---

## 12. Saved with the patch

Rack saves these with the patch:

- Every knob, switch and depth knob.
- The panel theme.
- The display color.
- Whether the spectrum view is on.
- Voice assignment, pitch behavior and the voice shown.

Rack does not save the position in a cycle, the mask count or the screen values. After you load a patch, each voice starts at the beginning of a cycle.

---

## 13. Patch examples

Four patches to start from. Each one shows a different side of the module: a choir, a voice that talks, a way to put your own sound inside the bursts, and a melody with overlapping decays.

### Vowel pad

A chord that slowly sings its way through the vowels.

1. Connect a polyphonic pitch source to `V/OCT`. Play chords.
2. Keep both tracking switches of each formant at **FIXED**. The vowel then keeps its place when the notes change.
3. Connect `MAIN` to a polyphonic VCA. Connect a polyphonic envelope to the VCA.
4. Set `BLEND` to 90 %.
5. Connect a slow triangle wave of 0 to 10 V to the `VOWEL` jack.
6. Raise the `RISE` knob of each formant to soften the attack of each burst.

### Talking bass

A bass line where every step of a sequencer says a different vowel.

1. Set `OCTAVE` to **64 ft** or **32 ft**. Play a bass line at `V/OCT`.
2. Set the `RING` switch of each formant to **TRACK**. The bursts keep their shape at every note.
3. Set `BLEND` to 70 %. The fundamental then adds weight.
4. Connect a sequencer voltage of 0 to 10 V to the `VOWEL` jack. Each step picks a vowel.
5. Set `MASK` to 2 to play one burst every second cycle. Set `START` to **STEP** to start the bursts a quarter cycle apart.

### External carrier through EXT

Your own sound, chopped into bursts that you play from the keyboard.

1. Connect a sound source to the `EXT` jack of formant A. Keep the signal within ±5 V.
2. Set `BALANCE` to 0 % to hear A and B. Set `BLEND` to 100 %.
3. Set `LEVEL` of B to 0 %. Now only A sounds.
4. Set `RING` and `RISE` of A to shape each burst. The source plays only inside each burst, and the bursts repeat at the pitch of the fundamental.
5. Connect `V/OCT` to a keyboard. The burst rate follows the keys. The sound of the source does not change pitch.

### Round robin with Impulse

1. Patch mono pitch and gate signals to `V/OCT` and `GATE`. Choose **Voice assignment → 4 voices**.
2. Connect `MAIN` to Impulse `IN` and `GATE OUT` to Impulse `TRIG`. Leave Impulse in polyphonic mode.
3. Set Impulse attack to 1 ms and decay to about 1.1 seconds. Listen to Impulse `OUT`.
4. Try four channels of CV at `VOWEL` to give each note in the rotation its own vowel.
5. To layer a second oscillator, patch `V/OCT OUT` to its pitch input.

---

## 14. Problems

Most surprises with this module come from one of a few controls: `BLEND`, `BALANCE`, a depth knob at zero, or a tracking switch. Find your symptom here.

| Symptom | Reason | What to do |
|---|---|---|
| I hear no formants. | `BLEND` is at 0 %, or every `LEVEL` knob is at 0 %. | Raise `BLEND` and `LEVEL`. |
| I hear only formants C and D, or only A and B. | `BALANCE` is at one end. | Move `BALANCE` back to the center. |
| Turning `FREQ`, `CHIRP` or `WAVE` of a formant has no effect. | A cable is in the `EXT` jack of that formant. | Remove the cable. |
| The pitch is lower than I expected. | `MASK` is above 1, or `OCTAVE` is at 16 ft. | Set `MASK` to 1. Check `OCTAVE`. |
| The vowel changes when I play other notes. | The frequency switch is at **TRACK**. | Set the frequency switch to **FIXED**. |
| The formants do not follow the notes. | The frequency switch is at **FIXED**. This is the default. | Set the switch to **TRACK**. |
| A high formant gets quiet or disappears. | The wave fades out from one quarter to one half of the sample rate. | Lower `FREQ`, lower the pitch, or set the switch to **FIXED**. |
| A burst is very quiet. | `RISE` is long and `RING` is short. | Lower `RISE` or raise `RING`. |
| A `FREQ`, `RING`, `CHIRP` or FM cable has no effect. | The depth knob is at 0 %. | Turn up the depth knob above the jack. |
| A `VOWEL`, `BAL CV`, `BLEND CV` or `MASK CV` cable has no effect. | The voltage is outside the range, or the knob is already at the end. | Check the voltage. See the range in [section 9](#inputs). |
| `A OUT` does not change with `RING`, `LEVEL` or `MASK`. | `A OUT` gives the wave before the envelope. | Listen at `MAIN`. |
| The pitch stops or runs backward. | The FM switch is at **TZ** and the FM voltage goes below −1 V at full depth. | Lower the depth, or set the switch to **EXP**. |
| I hear a click when I move `START`. | Each change of `START` restarts the fundamental. | Change `START` while `MAIN` is quiet. |
| I hear only one note of a chord. | The cable at `V/OCT` has one channel. | Use a polyphonic cable at `V/OCT`. Check the VCA and the mixer too. |
| The center screen shows `---`. | The fundamental is below 0.4 Hz. | Raise `OCTAVE` or `PITCH`. |
| The burst screens are hidden. | The spectrum view is on. | Click the spectrum, or clear **Show spectrum of MAIN**. |
| The sound goes on when I release a key. | Onde Formantique runs all the time. | Use an envelope and a VCA. |

---

## 15. Specifications and formulas

| Item | Value |
|---|---|
| Width | 48 HP |
| Voices | 1 to 16. Each voice has one fundamental and four formants. |
| Inputs | 25 |
| Outputs | 8 |
| Fundamental limit | ±12 kHz |
| Processing | Four internal steps for each Rack sample, then a low-pass filter on each connected audio output |
| Screens | Updated about every 256 samples |
| Spectrum | 2048-sample window, 96 columns, 40 Hz to 20.5 kHz, 60 dB range |

For anyone who wants the math: let **f** be the fundamental after both FM inputs, and let **F**, **R** and **C** be the values of `FREQ`, `RING` and `CHIRP` after CV. `F` and `R` run from 0 to 1. `C` runs from −1 to +1.

    pitch, in octaves from C4  = octave step + PITCH / 12 + V/OCT
                                 (octave step: Lo = −8, 64 ft = −3, 32 ft = −2, 16 ft = −1, 8 ft = 0 ... 1 ft = +3)
    formant frequency          = vowel table value × 2^(6 × F − 3)
                                 (× pitch / 261.63 Hz in TRACK mode)
    ring exponent E            = R × (6.9 − 32 × R)          for R < 0.10
                                 0.32 + 0.5 × R              for 0.10 ≤ R < 0.60
                                 R + 3.125 × (0.68 − R)²     for 0.60 ≤ R < 0.68
                                 R                           for R ≥ 0.68
    fade rate per cycle        = 460 × 0.00025^E
    envelope                   = exp(−fade rate per cycle × time / cycle length)
                                 (cycle length: one cycle of C4 in FIXED mode, one cycle of the pitch in TRACK mode)
    burst wave frequency       = formant frequency × (1 + C × (1 − u))
                                 (u is the part of a cycle since the burst start, 0 to 1)
    MAIN                       = 5 V × [fundamental × (1 − BLEND) + BLEND × tanh(2 × sum of wave × envelope × level)]
    level of a formant         = LEVEL × vowel weight × (1 − BALANCE) for A and B
                                 LEVEL × vowel weight × BALANCE for C and D
