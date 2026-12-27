# Onde Spectrale

![Onde Spectrale panel](screenshots/OndeSpectrale.png)

Onde Spectrale is a 28 HP additive oscillator. It builds a sound by adding sine waves called partials, up to 512 of them in a voice, and it lets you decide where they sit, how loud each group is, and how each one dies away. It can sustain a chord for as long as you like, or play a struck note with a bright attack and a soft tail.

That second part is what makes it more than a drone machine. Give it a trigger and the partials decay on their own, the high ones faster than the low ones if you want, which is how a bell, a bar or a drum skin behaves. Three spacing models (`STRING`, `BAR` and `SKIN`) set where the partials fall, and a stretch control pulls them apart or together while the fundamental stays in tune.

You also draw the spectrum. The display has 16 bands, and you drag across it to set the level of each one. A comb can remove groups of partials, a slow drift can keep the bands moving, and a split can send alternate groups of partials to two outputs.

The polyphony goes deep. Onde Spectrale plays up to 16 notes, each with its own pitch and its own strike, and each note can stack 1, 3 or 5 unison voices or a chord of up to 5 pitches.

**Credit:** Inspired by the XAOC Devices [Odessa](https://xaocdevices.com/main/odessa/) hardware harmonic-cluster oscillator (independent implementation; not affiliated with XAOC Devices).

[Entangled Particles manual](../README.md)

Onde Spectrale has 7 factory presets, and they are a quick way to hear the range of the module. Right-click the panel and choose **Preset**. See [Factory presets](../README.md#factory-presets).

**Contents**

1. [Words used in this manual](#1-words-used-in-this-manual)
2. [Play a bell](#2-play-a-bell)
3. [Panel overview](#3-panel-overview)
4. [Strike and decay](#4-strike-and-decay)
5. [Shape the sound](#5-shape-the-sound)
6. [Pitch, FM and voices](#6-pitch-fm-and-voices)
7. [Outputs and level](#7-outputs-and-level)
8. [Display](#8-display)
9. [Polyphony and CPU limits](#9-polyphony-and-cpu-limits)
10. [Reference: jacks](#10-reference-jacks)
11. [Reference: knobs and switches](#11-reference-knobs-and-switches)
12. [Reference: CV depth and CV scaling](#12-reference-cv-depth-and-cv-scaling)
13. [Right-click menu](#13-right-click-menu)
14. [What the patch saves](#14-what-the-patch-saves)
15. [Patch examples](#15-patch-examples)
16. [Problems](#16-problems)
17. [Specifications](#17-specifications)

---

## 1. Words used in this manual

A few words have an exact meaning in this manual. "Note" and "voice" in particular are not the same thing here.

| Word | Meaning |
|---|---|
| Partial | One sine wave. Partial 1 is the fundamental, and it sets the pitch. |
| Note | One polyphonic channel of the module. A note has its own pitch and its own strike. |
| Voice | One of the unison copies of a note. Each note has 1, 3 or 5 voices. |
| Band | One of the 16 groups of partials that you draw in the display. |
| Strike | A rising edge at `TRIG`. A strike starts a note and its decay. |
| Drone | What you get with no cable at `TRIG`. The module plays all the time. |

---

## 2. Play a bell

The quickest way to hear what Onde Spectrale is about is to strike it. These steps give you a bell, then let you change its brightness, its ring and its spectrum.

1. Connect `OUT A` to a mixer. Start at a low level.
2. Connect a pitch signal to `V/OCT`.
3. Connect a gate or a trigger to `TRIG`.
4. Click `MODEL` until it shows **BAR**.
5. Set `DECAY` to 3 seconds. The knob sits at about 78% of its travel.
6. Set `DAMP` to 30%.
7. Play a few notes.
8. Turn `TILT` clockwise for a brighter attack.
9. Turn `DAMP` up to shorten the high tones.
10. Now draw. Put the pointer on the bottom of band 1 in the display and press the mouse button. Drag to the right, across the bottom of band 2. Listen to the upper tones that remain.
11. Press Cmd+Z to undo the stroke.

---

## 3. Panel overview

The panel is 28 HP wide. It has a display at the top, three rows of knobs below it, and two rows of jacks at the bottom.

| Area | Controls |
|---|---|
| Display | The drawing area for 16 band levels. Also the spectrum view. |
| Knob row 1 | `COARSE`, `FINE`, `PARTIALS`, `TILT`, `STRETCH`, `DECAY`, `MODEL` |
| Knob row 2 | `DETUNE`, `UNISON`, `NOTCHES`, `SKEW`, `RES`, `DAMP`, `DRIFT` |
| Knob row 3 | `EXP FM`, `LIN FM`, `NOTCH CV`, `SKEW CV` (four small knobs), `SPLIT`, `MULT`, `SEED` |
| Jack row 1 | `V/OCT`, `EXP`, `LIN`, `CHORD`, `SYNC`, `DETUNE`, `TRIG`, then the outputs `OUT A`, `OUT B`, `FUND` on a grey plate |
| Jack row 2 | `PART`, `TILT`, `STRETCH`, `SPLIT`, `MULT`, `NOTCHES`, `SKEW`, `RES`, `BANDS`, `DECAY` |

Some labels appear twice, once on a knob and once on a jack. `DETUNE`, for example, is a knob in row 2 and a jack in jack row 1. Where the two could be confused, this manual says "jack" with the name.

`MODEL` and `UNISON` are text switches. Click a text switch to select the next setting. After the last setting, the switch goes back to the first.

Hold the pointer on a knob to see its value. Some knobs also show a short description.

When a cable is in a CV jack, the matching large knob shows a blue arc and a blue dot. The dot marks the value in use (knob plus CV), and the arc runs from the knob setting to the dot, so you can see what the CV is doing at a glance. With several channels, the arc shows the channel that is open in the [display](#8-display). In the voice overview, it follows the newest note in [round robin](#round-robin). To hold it on channel 1, right-click and choose **Voice shown → Voice 1**. In Direct mode the overview always shows the arc of channel 1. The four small knobs do not show an arc.

---

## 4. Strike and decay

Onde Spectrale has two ways to play, and the `TRIG` jack chooses between them.

With no cable at `TRIG`, the module is a drone. It plays all the time, and `DECAY` and `DAMP` have no effect.

With a cable at `TRIG`, the module is a struck instrument. It stays silent until the first strike. A strike is a rising edge at 1 V or more, and the input must go back down to 0.1 V or less before the next strike. Gate length has no effect.

- **DECAY** sets the time for the fundamental to fall by 60 dB. The range is 40 ms to 10 seconds, and the default is about 1.1 seconds. The `DECAY` jack multiplies the time by about 1.74 for each volt. At 10 V, the time is 250 times longer. The result stays in the range of the knob.
- **DAMP** sets how much faster the high partials fade, which is what gives a struck sound its soft tail. At 0%, all partials have the same decay time. At 100%, partial 4 lasts half as long as the fundamental, and partial 16 lasts a quarter as long. At 200%, partial 4 lasts one third as long. The range is 0% to 200%.
- A strike that comes after the previous note has faded below -54 dB starts at a zero crossing, at full level. A strike during the decay does not restart the phases. The levels rise from their current values within 32 samples.
- `SYNC` restarts the phases. `SYNC` does not start the decay. Use `TRIG` to start the decay.
- A cable at `TRIG` makes the module silent until the first strike. Take the cable out and the module plays all the time again.
- In **Direct** mode, a mono trigger strikes all notes together. With [round robin](#round-robin), it strikes one note at a time. A polyphonic trigger strikes each note separately.

---

## 5. Shape the sound

This is where the character of the sound is set: where the partials sit, how many there are, how bright they are, and which ones you take away. The table is the short version. The parts below it go through each group of controls.

| Control | Effect |
|---|---|
| MODEL | **STRING** gives harmonics at the center of STRETCH. **BAR** gives widely spaced partials. **SKIN** gives close groups of tones. BAR and SKIN are musical approximations. |
| STRETCH | Turn clockwise to increase the spacing. Turn counterclockwise to bring the tones closer. The fundamental stays in tune. |
| PARTIALS, TILT | Set the number of partials and the balance of high and low tones. |
| NOTCHES, SKEW, RES | Remove groups of partials. Change their spacing and the width of the peaks. Turn up NOTCH CV or SKEW CV to use those inputs. |
| DRIFT, SEED | DRIFT varies the levels of the 16 bands. SEED selects a repeatable sequence that uses the Hosking filter. Use the right-click menu to restart phases and drift. |
| SPLIT, MULT | SPLIT at zero sends all partials to both outputs. Other settings alternate groups between B and A, with the fundamental on both. MULT changes the frequencies above the fundamental on B for positive SPLIT, A for negative SPLIT, or both at zero. |

### MODEL

The model decides whether the sound is a string, a bar or a drum skin. The table shows the frequency of each partial as a multiple of the fundamental, with `STRETCH` at 0%.

| Partial | STRING | BAR | SKIN |
|---|---|---|---|
| 1 | 1 | 1 | 1 |
| 2 | 2 | 2.78 | 1.59 |
| 3 | 3 | 5.44 | 2.14 |
| 4 | 4 | 9 | 2.30 |
| 5 | 5 | 13.4 | 2.65 |
| 6 | 6 | 18.8 | 2.92 |
| 7 | 7 | 25 | 3.16 |
| 8 | 8 | 32.1 | 3.50 |

For BAR, partial k is at (k + 0.5)² / 2.25. For SKIN, partials 9 and up are at the square root of (12.25 + 1.6 × (k - 8)).

### STRETCH

`STRETCH` has a dead zone of ±4% at the center. Inside the dead zone, `STRING` gives exact harmonics, so the center of the knob is always a safe, in-tune place to return to.

For `STRING`, a positive value moves the partials up and apart, and a negative value moves them closer. The table shows partial frequencies for `STRING` at 0% and at +100%.

| STRETCH | Partial 2 | Partial 3 | Partial 5 | Partial 10 |
|---|---|---|---|---|
| 0% | 2 | 3 | 5 | 10 |
| +100% | 2.14 | 3.55 | 7.42 | 24.4 |

At -100%, `STRING` partials 25 and 26 are at about 13 times the fundamental. Partial 51 is at 0 Hz. Higher partials turn back and have inverted phase.

For `BAR` and `SKIN`, `STRETCH` scales the distance of each partial from the fundamental. At +100% the distance is 1.45 times the value at 0%. At -100% the distance is 0.55 times the value at 0%.

### PARTIALS and TILT

`PARTIALS` sets the number of partials in each voice, from 1 to 512. The knob is exponential, so the low numbers, where each added partial is easy to hear, get most of the travel. The default is 512 (fully clockwise). At 50% the value is about 23. At 33% the value is 8.

The last partial fades in and out smoothly, so you can sweep the knob without steps. Below 10 partials, the tooltip shows one decimal. The value 3.5 means partials 1, 2 and 3 at full level and partial 4 at half level.

The number of partials is also limited by the number of notes. See [Polyphony and CPU limits](#9-polyphony-and-cpu-limits).

`TILT` sets how fast the level falls for higher partials. It is the brightness control.

| TILT | Level of partial k | Slope | Sound |
|---|---|---|---|
| -100% | 1/k³ | -18 dB per octave | Dull, nearly a sine |
| -50% | 1/k² | -12 dB per octave | Soft |
| 0% (default) | 1/k | -6 dB per octave | Sawtooth |
| +50% | 1/√k | -3 dB per octave | Bright |
| +100% | 1 | 0 dB per octave | All partials at the same level |

### Comb: NOTCHES, SKEW, RES

The comb removes some partials and keeps others. It works on partial numbers, not on frequencies, so it moves with the pitch and every note gets the same shape. The fundamental is always on a peak.

- `NOTCHES` sets the number of notches over the 512 partial positions. The range is 0 to 256. At 0, the comb is off. At 256, every even partial is removed.
- `SKEW` changes the distances between the notches. At 0%, the distances are equal. At 100%, the notches are closer together at the low end.
- `RES` sets the shape. At 0%, the notches are narrow. At 50% (default), notches and peaks have equal width. At 100%, the notches are wide and the peaks are narrow.
- `NOTCH CV` and `SKEW CV` set the depth of the `NOTCHES` jack and the `SKEW` jack. Their default is 0%. Turn them up to use the jacks.

The comb covers all 512 partial positions. With few partials, you hear only the start of the comb. With 20 partials and `NOTCHES` at 8, for example, the first notch is at partial 33, and you do not hear it. Use a higher `NOTCHES` value.

### Split: SPLIT and MULT

The split spreads the partials over the two outputs, so `OUT A` and `OUT B` each carry a different part of the same note.

`SPLIT` is a whole number from -8 to +8. When `SPLIT` is not 0, the partials from partial 2 up go in groups. The group size is the value of `SPLIT` without the sign. The groups go to `OUT B` and `OUT A` in turn, and the first group goes to `OUT B`. Partial 1 goes to both outputs.

| SPLIT | OUT A has partials | OUT B has partials |
|---|---|---|
| 0 | all | all |
| ±1 | 1, 3, 5, 7, 9 ... | 1, 2, 4, 6, 8 ... |
| ±2 | 1, 4, 5, 8, 9 ... | 1, 2, 3, 6, 7 ... |
| ±3 | 1, 5, 6, 7, 11, 12, 13 ... | 1, 2, 3, 4, 8, 9, 10 ... |

`MULT` multiplies the frequencies of the partials above the fundamental. The steps are 1:8, 1:7 ... 1:2, x1, x2 ... x8. The default is x1. The sign of `SPLIT` selects the output that `MULT` changes.

| SPLIT | MULT changes |
|---|---|
| Positive | The partials of `OUT B` |
| Negative | The partials of `OUT A` |
| 0 | All partials |

`MULT` works on the partials after `STRETCH` and `MODEL`.

Each output has its own level. See [Outputs and level](#7-outputs-and-level).

### Draw the spectrum

With multiple channels, click a row to open the editor. The numbers below the bars give the first partial of each band. Drag across the bars to set levels for all channels. See [Display](#8-display).

You can also play the bands by hand. For physical drawbars, connect the `POLY CV` output of [Spin](../README.md#spin) to `BANDS`. Set each Spin knob to the range 0 V to 10 V, which is the default of Spin. Each channel multiplies the drawn level of its band. At 0 V the band is silent. At 10 V it has the full drawn level. Missing channels leave their bands unchanged. To restore all drawn levels, right-click the panel and select **Reset all band levels**.

### Drift

`DRIFT` keeps a held sound alive. It lowers the level of each band by a changing amount. At 0% (default), the levels do not change. At 100%, a band can fall almost to silence. Drift never raises a band above its drawn level.

Each band has its own random path. A new random target comes every 0.65 seconds, and the levels move smoothly between targets. `SEED` selects the sequence. The range is 0 to 10000, and the default is 42. Each seed gives the same sequence every time, so a movement you like is one you can get back.

The sequence starts again in these cases:

- You change `SEED`.
- You load the patch.
- A trigger arrives at `SYNC` on channel 1.
- You select **Restart phases and drift** in the right-click menu.

`DRIFT` does not change `FUND`.

---

## 6. Pitch, FM and voices

### Pitch and FM

- **COARSE** sets the pitch in octaves. The range is -5 to +5 octaves around C4 (261.6 Hz). The tooltip shows 8.18 Hz to 8372 Hz.
- **FINE** sets the pitch in cents. The range is -100 to +100 cents.
- **V/OCT** adds to `COARSE` and `FINE` at 1 V per octave. The input range is -5 V to +10 V.
- **EXP** is exponential FM. The `EXP FM` knob sets the depth. At 100%, 1 V changes the pitch by one octave.
- **LIN** is linear FM, through zero. The `LIN FM` knob sets the depth. At 100%, 1 V changes the frequency by 100% of the fundamental. The `LIN` input is AC-coupled: it removes frequencies below 20 Hz, so a slow LFO into `LIN` has almost no effect. Linear FM can reverse the waveform.
- The `EXP FM` and `LIN FM` knobs are at 0% by default. At 0%, the matching jack has no effect, so turn the knob up after you patch the cable.
- The fundamental stays between 0.5 Hz and 21 kHz.

### Unison and chords

Each note can be more than one voice. Stack detuned copies for a thick tone, or give the voices different pitches and play a whole chord from one note.

- **UNISON** stacks 1, 3 or 5 voices per note. The default is 1.
- **DETUNE** sets the spread of the voices. The largest detune is 12 × s³ semitones, where s is the knob value from 0 to 1. With 1 voice, `DETUNE` has no effect.
- Voice 1 keeps the pitch. Voices 2 and 4 go down. Voices 3 and 5 go up. With 5 voices, voices 2 and 3 get half the detune of voices 4 and 5.

| DETUNE | Largest detune | 3 voices | 5 voices |
|---|---|---|---|
| 0% | 0 | 0, 0, 0 | 0, 0, 0, 0, 0 |
| 25% | 19 cents | -19, 0, +19 cents | -19, -9, 0, +9, +19 cents |
| 50% | 1.5 semitones | -1.5, 0, +1.5 | -1.5, -0.75, 0, +0.75, +1.5 |
| 100% | 12 semitones | -12, 0, +12 | -12, -6, 0, +6, +12 |

- **CHORD** is a polyphonic jack. A cable at `CHORD` replaces the unison count. Each channel sets the pitch of one voice, at 1 V per octave, and Onde Spectrale rounds each channel to the nearest semitone. The number of channels (1 to 5) sets the number of voices. Channels above 5 have no effect. Channel 1 also shifts the pitch of all voices. All notes share the chord.
- `DETUNE` still detunes the voices when `CHORD` has a cable. Set it to 0% for exact intervals.
- With a cable at `CHORD`, the `UNISON` switch has no effect on the voice count.
- Changing `UNISON` does not restart the phases.

---

## 7. Outputs and level

- **OUT A** and **OUT B** carry the shaped sound. When `SPLIT` is 0, they carry the same signal.
- **FUND** carries the first voice of the fundamental, at ±3 V. It has the same strike decay. It bypasses the band levels, `PARTIALS`, `TILT`, the comb and `DRIFT`, so it gives you a plain tone under the shaped sound. Select sine or square in the right-click menu.
- All three outputs have one channel for each note.

Onde Spectrale sets the level of each output before it applies the band levels and the decay. For one voice, the level before the band levels is about 2.45 V RMS. A single sine is about ±3.5 V. When you lower a band, the output gets quieter, and the other bands do not get louder to make up for it. That way a fade or a muted band does not come back.

With 3 or 5 voices, each voice is made quieter so the stack does not jump in level. Detuned voices (5 cents or more) use a factor of 1/√(number of voices). Voices with no detune and no chord use a factor of 1/(number of voices). For smaller detune, the factor is between these two values. A chord with different pitches uses 1/√(number of voices).

A soft limit starts at ±8 V. It keeps `OUT A` and `OUT B` below ±10 V.

---

## 8. Display

With one channel, the display opens in the band editor. With two or more, it opens in the voice overview. The optional spectrum view works in either mode.

### Voice overview

![Four channels with independent partial counts](screenshots/OndeSpectraleVoices.png)

Each row represents one output channel. Its 16 bars show the same bands as the editor, including modulation and decay. The colors match Orbitz and Onde Formantique when all of them use the same display color. The number on the right shows the partial count after modulation and the channel limit. A vertical tick means the count has reached the maximum shown at the top. The count can stay high while a note fades or its upper partials fall outside the audio range.

For example, four channels share a budget of 512 partials. Each can use up to 128. If all four rows show 128 with ticks, lower the `PARTIALS` knob to give positive modulation at `PART` room to move.

Two to four channels use full-width rows. Five to eight use two columns with channels 1–4 on the left. Nine to sixteen use compact rows with channels 1–8 on the left.

Click a row to inspect that channel, or click **DRAW LEVELS** to open channel 1. Opening the editor leaves the sound unchanged. Edits to the 16 levels apply to **all channels**. Click **< VOICES** on the top line to return.

### Editor view

The top line shows, from the left:

| Field | Meaning |
|---|---|
| `... HZ` | Frequency of the first unison voice of the selected channel |
| `... CH` | Number of notes |
| `U ...` | Number of voices |
| `... PARTIALS` | Number of partials in use for the selected channel (after the limit for many notes) |
| `STRIKE` or `DRONE` | `STRIKE` when a cable is at `TRIG`. `DRONE` when there is no cable. |

The right side shows `DRAW LEVELS` in mono or the selected channel and `< VOICES` in polyphony.

Below that, the display has 16 band slots. The number at the bottom of each slot is the first partial of the band. The low bands hold one partial each, and the high bands hold more and more:

| Band | Partials | Band | Partials |
|---|---|---|---|
| 1 | 1 | 9 | 9 to 12 |
| 2 | 2 | 10 | 13 to 18 |
| 3 | 3 | 11 | 19 to 28 |
| 4 | 4 | 12 | 29 to 44 |
| 5 | 5 | 13 | 45 to 72 |
| 6 | 6 | 14 | 73 to 120 |
| 7 | 7 | 15 | 121 to 224 |
| 8 | 8 | 16 | 225 to 512 |

Each slot shows two things, so you can compare what you drew with what you hear:

- **A bright line** shows the drawn level. This level is saved with the patch. The line is at the top for 100% and at the bottom for 0%.
- **A filled bar** shows the level that you hear right now for the selected channel. It includes the band CV, drift, the strike decay and the output level. The bar has a range of 54 dB. It is full when the partials of the band together are as strong as one partial of about 3.5 V peak, and empty at 54 dB below that. During a decay you can watch the bar fall.

If a band has an empty bar, one of these is the reason:

- Its partials are above the number set by `PARTIALS`.
- Its frequencies are above the audio range.
- The comb removes them.
- The drawn level or the `BANDS` voltage is 0.
- The note is silent.

### Draw bands

- Press the left mouse button in the band area of the editor. The band under the pointer takes its level from the height of the pointer.
- A pointer at or above the top of the bars gives 100%. A pointer at or below the bottom of the bars gives 0%.
- Drag to the left or right to draw across many bands in one stroke. Onde Spectrale sets all the bands that the pointer crosses, and changes the level in a straight line between the start height and the end height.
- One stroke is one undo step, so you can sketch freely. Press Cmd+Z to undo it. The undo step is named "draw Onde Spectrale spectrum".
- **Reset all band levels** in the right-click menu sets all bands back to 100%. This is also one undo step.
- A drawn level is a Rack parameter. The range is 0% to 100%, and the default is 100%.

### Spectrum view

The editor shows what you asked for. The spectrum view shows what actually comes out. Select **Show spectrum of OUT A** in the right-click menu, and the display shows the real signal of `OUT A` on channel 1. The title reads `OUT A   CH 1`. Click the display to return to the previous view. The text `CLICK TO RETURN` reminds you.

- The horizontal scale is frequency in Hz. It is logarithmic and covers nine octaves from 40 Hz to 20.5 kHz, with a line at each octave.
- The vertical range is 60 dB. The top is the level of a 5 V peak sine wave.
- The view has 96 columns. Each column shows the highest peak in its range.
- The view uses blocks of 2048 samples with a Hann window.
- The spectrum view shows the signal after the output limit.

---

## 9. Polyphony and CPU limits

Onde Spectrale is polyphonic at two levels. It plays up to 16 notes, and each note can have up to 5 voices. Nearly every CV input takes a separate value for each note, so a polyphonic cable can give each note of a chord its own tilt, its own stretch or its own decay. The limits below keep all of that affordable for your processor.

### Round robin

For overlapping decays from a mono sequencer, patch its pitch to `V/OCT` and its gate to `TRIG`. Right-click and choose **Voice assignment → 4 voices**. Strikes go to channels 1, 2, 3, 4 and then back to 1, even when you repeat a pitch. The fifth strike replaces the first note if it is still ringing. All three outputs carry four channels, including silent ones.

**Pitch behavior → Latch** holds each note’s `V/OCT` value from the strike. **Follow** lets the newest note slide with `V/OCT` until the next strike. Older notes hold their last pitch. A pitch that passes through a quantizer or another module on its way here arrives slightly after its trigger. Onde Spectrale allows 32 samples (0.7 ms at 48 kHz) for the two to meet, so each note still gets its own pitch. FM and other modulation stay live during decay. For example, patch four LFOs into `TILT` on one polyphonic cable to give each note its own LFO. A mono LFO affects all four. The special `CHORD` and `BANDS` mappings stay the same.

A polyphonic cable at either `V/OCT` or `TRIG` automatically selects direct routing. Unplugging `TRIG` gives you the usual drone. The selected voice count takes effect again when you return to a mono trigger and mono or unpatched pitch. Changing the active routing or assigned voice count clears ringing notes and starts the next cycle on channel 1. Factory presets keep your voice assignment, pitch behavior and voice shown, so you can try them while a sequence plays.

### Direct polyphony

In **Direct** mode (the default), the number of notes is the larger channel count of `V/OCT` and `TRIG`. The minimum is 1 and the maximum is 16. All three outputs have this number of channels, so the notes stay separate all the way to your mixer or effects.

A mono cable applies to all notes. For example, a mono `V/OCT` with a polyphonic `TRIG` gives all notes the same pitch.

| Jack or control | Polyphony |
|---|---|
| `V/OCT`, `EXP`, `LIN`, `TRIG`, `SYNC` | One value for each note |
| `PART`, `TILT`, `STRETCH`, `SPLIT`, `MULT`, `NOTCHES`, `SKEW`, `RES`, `DECAY` (jack) | One value for each note |
| `DETUNE` (jack) | One value for each note. A mono cable controls all notes. |
| `CHORD` | Channel n is voice n. All notes share it. |
| `BANDS` | Channel n is band n. All notes share it. |
| All knobs and switches | One value for all notes |

### Partial limit

The notes share one budget of partials. Each note gets up to 512 divided by the number of notes, rounded down. The `PARTIALS` knob can only lower that number.

| Notes | Most partials for each note |
|---|---|
| 1 | 512 |
| 2 | 256 |
| 3 | 170 |
| 4 | 128 |
| 5 | 102 |
| 6 | 85 |
| 7 | 73 |
| 8 | 64 |
| 9 | 56 |
| 10 | 51 |
| 11 | 46 |
| 12 | 42 |
| 13 | 39 |
| 14 | 36 |
| 15 | 34 |
| 16 | 32 |

All notes together never have more than 512 partials. With 5 voices, the module calculates at most 2560 sine waves for each sample. Because the total has a ceiling, the processor use of the module stays predictable however many notes you play.

### Other CPU facts

- The module calculates the controls every 32 samples. The levels change smoothly between two calculations.
- Without FM, the module skips partials that are above the audio range, so a high note needs fewer sine waves.
- With a cable at `EXP` or `LIN` and a depth above 0%, the module does not skip these partials, and the processor use is higher.
- Each unison voice repeats all the sine waves. 5 voices need 5 times the work of 1 voice.
- To lower the processor use, use fewer notes, fewer voices or fewer partials.
- The highest partial is 21 kHz. At sample rates below 45.6 kHz, the highest partial is 0.46 times the sample rate. Each partial fades out in the 6% below this limit.

The manual has no measured processor values for Onde Spectrale.

---

## 10. Reference: jacks

In the voltage column, "10 V = full" means that 10 V moves the value through the full range of its knob, and a negative voltage moves the value down. The sum of knob and CV stays in the range of the knob. Onde Spectrale limits every input to ±12 V.

### Inputs, jack row 1

| Jack | Signal | Range | Polyphony | Notes |
|---|---|---|---|---|
| `V/OCT` | Pitch | -5 V to +10 V, 1 V per octave | Sets the number of notes in Direct mode | Adds to `COARSE` and `FINE`. |
| `EXP` | Exponential FM | ±12 V | One per note | Needs `EXP FM` above 0%. At 100%, 1 V is one octave. |
| `LIN` | Linear FM, through zero | ±12 V | One per note | Needs `LIN FM` above 0%. AC-coupled (20 Hz). |
| `CHORD` | Chord | -5 V to +10 V, 1 V per octave, rounded to a semitone | 1 to 5 channels | One channel for each voice. Replaces `UNISON`. |
| `SYNC` | Phase restart | Rising edge at 1 V. Falls at 0.1 V. | One per note | Restarts the phases of the note. Channel 1 also restarts the drift. |
| `DETUNE` | CV for the `DETUNE` knob | 10 V = full | One per note | No depth knob. A mono cable controls all notes. |
| `TRIG` | Strike | Rising edge at 1 V. Falls at 0.1 V. | Sets the number of notes in Direct mode | With no cable, you get a drone. |

### Outputs, jack row 1 (grey plate)

| Jack | Signal | Range | Polyphony |
|---|---|---|---|
| `OUT A` | Shaped sound, odd group | Limited to ±10 V | One channel for each note |
| `OUT B` | Shaped sound, even group | Limited to ±10 V | One channel for each note |
| `FUND` | The fundamental of voice 1 | ±3 V | One channel for each note |

### Inputs, jack row 2

| Jack | Knob it controls | 1 V gives | 10 V gives | Polyphony |
|---|---|---|---|---|
| `PART` | `PARTIALS` | 1.87 times more partials | Full range | One per note |
| `TILT` | `TILT` | +20% | Full range | One per note |
| `STRETCH` | `STRETCH` | +20% | Full range | One per note |
| `SPLIT` | `SPLIT` | +1.6 steps | Full range | One per note |
| `MULT` | `MULT` | +1.4 steps | Full range | One per note |
| `NOTCHES` | `NOTCHES` | +25.6 notches, times `NOTCH CV` | Full range at 100% `NOTCH CV` | One per note |
| `SKEW` | `SKEW` | +10%, times `SKEW CV` | Full range at 100% `SKEW CV` | One per note |
| `RES` | `RES` | +10% | Full range | One per note |
| `BANDS` | The 16 drawn band levels | - | Full drawn level | Channel n is band n |
| `DECAY` | `DECAY` | Time times 1.74 | Time times 250 | One per note |

`BANDS` follows these rules:

- Each channel works from 0 V to 10 V. A voltage below 0 V gives 0, and a voltage above 10 V gives the full level.
- A channel multiplies the drawn level of its band.
- A band with no channel keeps its drawn level.
- A mono cable controls band 1 only.

`SPLIT` and `MULT` change in whole steps, so a smooth CV gives a stepped change.

---

## 11. Reference: knobs and switches

### Knob row 1

| Label | Range | Default | Unit | Notes |
|---|---|---|---|---|
| `COARSE` | -5 to +5 | 0 (261.6 Hz) | Octaves from C4 | The tooltip shows Hz. Continuous. |
| `FINE` | -100 to +100 | 0 | Cents | |
| `PARTIALS` | 1 to 512 | 512 | Partials | Exponential. CV jack: `PART`. |
| `TILT` | -100% to +100% | 0% | Percent | CV jack: `TILT`. |
| `STRETCH` | -100% to +100% | 0% | Percent | Dead zone ±4%. CV jack: `STRETCH`. |
| `DECAY` | 40 ms to 10 s | About 1.1 s | Seconds | Exponential. CV jack: `DECAY`. |
| `MODEL` (switch) | `STRING`, `BAR`, `SKIN` | `STRING` | - | |

### Knob row 2

| Label | Range | Default | Unit | Notes |
|---|---|---|---|---|
| `DETUNE` | 0% to 100% | 0% | Percent | Cubic. CV jack: `DETUNE`. |
| `UNISON` (switch) | 1, 3, 5 | 1 | Voices | No effect with a cable at `CHORD`. |
| `NOTCHES` | 0 to 256 | 0 | Notches | CV jack: `NOTCHES`. |
| `SKEW` | 0% to 100% | 0% | Percent | CV jack: `SKEW`. |
| `RES` | 0% to 100% | 50% | Percent | CV jack: `RES`. |
| `DAMP` | 0% to 200% | 100% | Percent | No CV jack. |
| `DRIFT` | 0% to 100% | 0% | Percent | No CV jack. |

### Knob row 3

| Label | Range | Default | Unit | Notes |
|---|---|---|---|---|
| `EXP FM` | 0% to 100% | 0% | Percent | Depth for the `EXP` jack. |
| `LIN FM` | 0% to 100% | 0% | Percent | Depth for the `LIN` jack. |
| `NOTCH CV` | 0% to 100% | 0% | Percent | Depth for the `NOTCHES` jack. |
| `SKEW CV` | 0% to 100% | 0% | Percent | Depth for the `SKEW` jack. |
| `SPLIT` | -8 to +8 | 0 | Whole steps | The tooltip shows a sign. CV jack: `SPLIT`. |
| `MULT` | 1:8 to x8 | x1 | Whole steps | CV jack: `MULT`. |
| `SEED` | 0 to 10000 | 42 | Whole numbers | No CV jack. |

### Band levels

The display holds 16 more controls: the band levels. Each has a range of 0% to 100% and a default of 100%. See [Display](#8-display).

---

## 12. Reference: CV depth and CV scaling

The knobs `EXP FM`, `LIN FM`, `NOTCH CV` and `SKEW CV` each set the depth of a CV jack. Each depth knob goes from 0% to 100%, and the default is 0%. At 0%, the jack has no effect, so turn the depth up after you connect a cable.

| Depth knob | Jack | What the depth does |
|---|---|---|
| `EXP FM` | `EXP` | Octaves of pitch change for each volt |
| `LIN FM` | `LIN` | Fraction of the fundamental for each volt |
| `NOTCH CV` | `NOTCHES` | Scales the CV that is added to `NOTCHES`. The knob value of `NOTCHES` is not scaled. |
| `SKEW CV` | `SKEW` | Scales the CV that is added to `SKEW`. The knob value of `SKEW` is not scaled. |

The jacks `PART`, `TILT`, `STRETCH`, `SPLIT`, `MULT`, `RES`, `DETUNE`, `DECAY` and `BANDS` have no depth knob. They use the full scale.

---

## 13. Right-click menu

Right-click the panel. After the standard Rack items, the menu has these items, in this order:

| Item | Values | Default | Function |
|---|---|---|---|
| **Voice assignment** | Direct, 2, 3, 4 or 8 voices | Direct | Routes mono strikes in round robin when a voice count is selected. |
| **Pitch behavior** | Latch, Follow | Latch | Controls how the newest assigned note responds to pitch changes. |
| **Voice shown** | Newest note, Voice 1 | Newest note | Selects the voice that the knob arcs show in round robin, while the display shows the voice overview. |
| **Reset all band levels** | - | - | Sets all 16 band levels to 100%. One undo step. |
| **FUND output** | Sine, Square | Sine | Selects the wave at `FUND`. |
| **Restart phases and drift** | - | - | Restarts all sine waves at phase 0. Restarts the drift sequence. |
| **Show spectrum of OUT A** | On, Off (check mark) | Off | Shows the spectrum view in the display. |
| **Panel theme** | Light, Dark | Dark | Colors of the panel. |
| **Display color** | Green, Amber, Cyan, Magenta, White, Red | Green | Color of the display text and bars. |

Rack's **Initialize** item resets the knobs, the switches and the band levels. It also restores Direct, Latch and Newest note, and sets `FUND` to Sine, the display color to Green and the spectrum view to Off. It does not change the panel theme.

RackMCP can change the same settings with parameters. Their names are `Menu: Voice assignment`, `Menu: Pitch behavior`, `Menu: Voice shown`, `Menu: FUND output`, `Menu: Panel theme`, `Menu: Display color` and `Menu: Show spectrum`. The names `Action: Restart phases and drift` and `Action: Reset all band levels` run a command when you write 1. The [menu control guide](MCP_MENUS.md) has the rules.

---

## 14. What the patch saves

The patch saves everything that defines the sound:

- All knob and switch settings, including `MODEL`, `UNISON` and `SEED`.
- The 16 drawn band levels.
- The `FUND` shape (Sine or Square).
- The panel theme and the display color.
- The state of the spectrum view (on or off).

The patch does not save the things that are only true at one moment:

- The phases of the sine waves.
- The state of a strike or a decay.
- The position in the drift sequence. The sequence starts at its beginning after a load.
- The menu parameters of RackMCP. They follow the saved settings.

---

## 15. Patch examples

Five starting points. Each one shows a different side of the module, and the settings are easy to change once you hear the sound.

### Bell

See [Play a bell](#2-play-a-bell). For a longer bell, increase `DECAY`. For a duller bell, increase `DAMP`.

### Drawbar organ with Spin

Eight equal partials and a knob for each one is a drawbar organ. With Spin and a MIDI Fighter Twister, the drawbars are real knobs under your hands.

1. Click `MODEL` until it shows **STRING**.
2. Set `STRETCH` to 0%.
3. Set `PARTIALS` to 33%. The value is 8.
4. Set `TILT` to +100%. Now all partials have the same level.
5. Leave `TRIG` empty, so the module plays all the time.
6. Connect `OUT A` to a VCA. Control the VCA with the keyboard envelope.
7. Connect the `POLY CV` output of Spin to `BANDS`.
8. Set each Spin knob to the range 0 V to 10 V.
9. Turn the first eight Spin knobs. Knob 1 sets the fundamental, knob 2 sets partial 2, and so on.

Spin knobs start at 0 V, so all bands are silent until you turn a knob up.

### Pad

A slow, wide sound that keeps moving on its own.

1. Leave `TRIG` empty.
2. Click `UNISON` until it shows **5**.
3. Set `DETUNE` to 20%. The largest detune is about 10 cents.
4. Set `PARTIALS` to 50%. The value is about 23.
5. Set `TILT` to -30%.
6. Set `DRIFT` to 50%.
7. Try different `SEED` values until you like the movement.
8. Connect `OUT A` to the left channel of a mixer and `OUT B` to the right channel. Set `SPLIT` to +1 for a wide image.

For a chord, connect a polyphonic cable with 3 channels to `CHORD`. Set `DETUNE` to 10% to keep a soft beating.

### Struck drum

1. Click `MODEL` until it shows **SKIN**.
2. Connect a trigger to `TRIG`.
3. Set `DECAY` to about 0.5 seconds. The knob is at about 46% of its travel.
4. Set `DAMP` to 100%.
5. Set `PARTIALS` to 25%. The value is about 4.8.
6. Set `COARSE` to -2.

### Polyphonic struck notes

Each note is struck on its own and rings out on its own channel, so chords and overlapping notes work the way they do on a real struck instrument.

1. Connect a polyphonic pitch cable to `V/OCT`.
2. Connect a polyphonic trigger cable to `TRIG`.
3. Set `DECAY` to 2 seconds.
4. Connect `OUT A` to a polyphonic mixer.

With 4 notes, each note has up to 128 partials.

---

## 16. Problems

Most surprises with Onde Spectrale come from a cable at `TRIG`, a depth knob at 0%, or the partial budget. Find your symptom here.

| Symptom | Reason | What to do |
|---|---|---|
| No sound. | A cable is at `TRIG`, and no strike has come yet. | Send a trigger to `TRIG`, or remove the cable. |
| A second strike does nothing. | `TRIG` did not go down to 0.1 V or less. | Make the trigger go to 0 V between strikes. |
| `DECAY` or `DAMP` has no effect. | No cable is at `TRIG`, so the module plays all the time. | Connect a trigger to `TRIG`. |
| The `EXP` or `LIN` jack has no effect. | `EXP FM` or `LIN FM` is at 0%. | Turn the depth knob up. |
| A slow LFO at `LIN` has no effect. | `LIN` removes frequencies below 20 Hz. | Use `EXP` for slow modulation. |
| `NOTCHES` or `SKEW` has no effect from a cable. | `NOTCH CV` or `SKEW CV` is at 0%. | Turn the depth knob up. |
| The sound is silent after I connect `BANDS`. | The cable has channels at 0 V. | Send 10 V to the channels of the bands that you want. |
| A drawn band changes nothing. | The band has no partials that play. | Increase `PARTIALS`. Lower the pitch. Check the comb. See [Display](#8-display). |
| The output gets quieter when I lower a band. | Onde Spectrale sets the level before the band levels. | Raise the output level on the mixer. |
| The display shows fewer partials than the `PARTIALS` knob. | More notes give fewer partials for each note. | Use fewer notes. See [Polyphony and CPU limits](#9-polyphony-and-cpu-limits). |
| `UNISON` does not change the voice count. | A cable is at `CHORD`. | Remove the cable, or use the channels of `CHORD`. |
| 3 or 5 voices sound like 1 voice. | `DETUNE` is at 0% and `CHORD` has no cable. | Turn `DETUNE` up. |
| `MULT` has no effect on `OUT A`. | `SPLIT` is positive, so `MULT` changes `OUT B`. | Set `SPLIT` to a negative value. |
| `DRIFT` has no effect. | `DRIFT` is at 0%. | Turn `DRIFT` up. |
| All notes have the same `DETUNE`. | The cable at the `DETUNE` jack is mono. | Use a polyphonic cable. Channel n sets note n. |
| The spectrum view shows nothing. | `OUT A` channel 1 is silent. | Check for a strike at channel 1. |
| The waveform on a scope changes after I move `STRETCH`. | The phases moved. | Send a trigger to `SYNC`, or select **Restart phases and drift**. |
| A click at `SYNC`. | The restart of the phases makes a click. | Send `SYNC` only at the start of a note. |
| High notes sound thin. | The module makes no partials above 21 kHz. | Use a lower pitch. |
| The processor use is high. | Many voices with many partials. | Use fewer notes, voices or partials. |

---

## 17. Specifications

| Item | Value |
|---|---|
| Width | 28 HP |
| Notes | 1 to 16 |
| Voices for each note | 1, 3 or 5 |
| Partials | Up to 512 for 1 note. Up to 512 divided by the number of notes for each note. |
| Bands | 16 |
| Fundamental range | 0.5 Hz to 21 kHz |
| Highest partial | 21 kHz. At sample rates below 45.6 kHz, 0.46 times the sample rate. |
| Decay (-60 dB of the fundamental) | 40 ms to 10 s |
| Outputs | `OUT A`, `OUT B` (limit ±10 V), `FUND` (±3 V). All polyphonic. |
| Control rate | 32 samples |
| Spectrum view | 2048 samples, Hann window, 96 columns, 40 Hz to 20.5 kHz, 60 dB |
