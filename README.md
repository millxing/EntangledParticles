# Entangled Particles

Eleven modules for VCV Rack 2: a melody generator with two expanders, a curve instrument, an envelope, a bouncing-ball modulator, two scale tools, and two oscillators.

![All Entangled Particles modules](docs/screenshots/EntangledParticles.png)

Author: Spunoza · License: MIT · For VCV Rack 2

## Contents

- [The modules](#the-modules)
- [Common features](#common-features)
- [Install](#install)
- Melody: [Hosking](#hosking) · [Hosking CV](#hosking-cv) · [Hosking MIDI](#hosking-midi)
- Modulation: [SplineLab](#splinelab) · [Impulse](#impulse) · [Bounce](#bounce) · [Bounce View](#bounce-view)
- Pitch: [Quantizz](#quantizz) · [Quantizz Convert](#quantizz-convert)
- Sound: [Fourier](#fourier) · [Ripple](#ripple)
- [Build](#build)

## The modules

| Module | Width | Type | Function | Polyphony |
|---|---|---|---|---|
| [Hosking](#hosking) | 16 HP | Sequencer | Four-track melody generator. A statistical process (ARFIMA) makes the pitches. The tracks can be variations of one theme. | Mono, or up to 8 channels for each track |
| [Hosking CV](#hosking-cv) | 6 HP | Expander | Voltage control of the ten values of one Hosking track. | – |
| [Hosking MIDI](#hosking-midi) | 20 HP | Expander | Piano roll of the notes of all four Hosking tracks. | – |
| [SplineLab](#splinelab) | 16 HP | LFO, VCO, envelope, sequencer | You draw a curve with 2 to 16 nodes. The module plays it as a loop or one time. | Up to 16 voices |
| [Impulse](#impulse) | 8 HP | Envelope and VCA | Attack-decay envelope with a VCA. | Up to 16 voices |
| [Bounce](#bounce) | 6 HP | Modulation | A ball bounces in a bowl. Its position is a voltage. | Up to 16 balls |
| [Bounce View](#bounce-view) | 6 HP | Expander | Shows the ball. Gives its height and a trigger at each bounce. | Same as Bounce |
| [Quantizz](#quantizz) | 8 HP | Quantizer | 35 scales. Transposes in scale degrees. | Up to 16 channels |
| [Quantizz Convert](#quantizz-convert) | 8 HP | Expander | Converts notes from one scale to a different scale. | Same as Quantizz |
| [Fourier](#fourier) | 24 HP | Oscillator | Additive oscillator with up to 512 partials and 1 to 5 voices. | 1 to 5 voices, mono outputs |
| [Ripple](#ripple) | 26 HP | Oscillator | Formant oscillator with two decaying elements. | Up to 16 voices |

## Common features

- **Jacks:** the ring of a jack lights when a cable is connected. The ring is red on an input and green on an output. Bounce and Bounce View use a small light beside each jack.
- **Outputs:** on most modules, the outputs are on a darker grey plate.
- **Modulation marks:** on Hosking, Impulse, Fourier, and Ripple, a CV can change a knob. Then a ring shows the full travel of the knob. A blue arc goes from the knob setting to the value in use, and a blue dot shows the value in use. The knob itself does not move.
- **Expanders:** put an expander directly to the right of its main module. Hosking CV and Hosking MIDI go to the right of Hosking. Bounce View goes to the right of Bounce. Quantizz Convert goes to the right of Quantizz.
- **Knobs:** these are the standard Rack actions. Right-click a knob to type a value. Double-click a knob to reset it. Hold Cmd (Ctrl on Windows and Linux) while you turn a knob for fine adjustment.
- **Patches:** each module saves its right-click menu settings with the patch.

## Install

Entangled Particles is not in the VCV Library. To use it, build it from the source code (see [Build](#build)). `make install` copies the plugin into the Rack plugins folder. Then restart Rack.

## Hosking

<p align="center"><img src="docs/screenshots/Hosking.png" alt="Hosking panel" height="400"></p>

Hosking is a four-track melody sequencer (16 HP). A statistical process, ARFIMA(1, d, 0), generates the pitches. All four tracks start from the same theme, so each track can be a variation of the others.

The same settings always give the same melody.

### Basic use

1. Connect a clock to `CLK`. Each clock pulse moves each track one step (see `TEMPO`).
2. Connect `V1` and `G1` to a voice. `V1` to `V4` are the pitch outputs (V/oct). `G1` to `G4` are the gate outputs (+10 V).
3. A pulse at `RST` makes the next clock play step 1 on each track.

### Display and knobs

The display shows the values of all four tracks. Click a track column (the number or the values) to select that track. The ten knobs then show and change the values of the selected track.

- Each track has its own colour: track 1 is green, track 2 is amber, track 3 is cyan, and track 4 is magenta. The pointers of the knobs have the colour of the selected track.
- A dot beside a track number shows that the gate of that track is high.
- **Click the `M` beside a track number to mute the track.** The `M` gets a red box, and the track is grey and gives no gates. The track continues to count steps, so it is in the correct place when you click the `M` again. You can map a mute to MIDI, and Rack saves it with the patch.
- **Click the word `TRACK` to change all four tracks at the same time** (see "ALL mode" below).
- The values of a track with density 0 are dim, because that track is silent. The selected track keeps bright values.
- A white value is a value that a Hosking CV expander changes (see below).

Tracks 2 to 4 start with density 0. Increase `DENS` to hear them.

| Knob | Range | Function |
|---|---|---|
| `SEED` | 0 to 10000 | Selects the theme. Tracks with the same seed use the same random draws. |
| `STEPS` | 1 to 64 | Length of the loop. |
| `DENS` | 0 to 1 | Density: the probability of a gate on each step. A higher density keeps the gates of a lower density and adds more. |
| `DIFF` | -1 to 1 | Difference (d): the long-range shape. Positive values drift away from the first note. Negative values return to it. 0 is white noise. 1 is a random walk. |
| `AR` | -0.9 to 0.9 | The short-range shape. Positive values make smooth motion from note to note. Negative values make zigzag motion. |
| `DISP` | 0 to 1 | Dispersion: the pitch range. At 1, the limit is two octaves above and below the first note. At 0, the track plays one note. |
| `TEMPO` | x1/4 to x4 | Speed of the track in relation to the clock. |
| `TRANS` | -7 to 7 | Transpose, in scale degrees. |
| `SHIFT` | -8 to 8 | Moves the start point of the loop, in steps. |
| `VAR` | 0 to 1 | Variation: how often a step uses a random draw of its own and not the draw of the theme. The probability is the knob value squared (see the table below). |

To set an exact value, right-click a knob and type the value. Hold Cmd while you turn a knob for fine adjustment.

### ALL mode

Click the word `TRACK` at the top left of the display. The word changes to `ALL`, and all four tracks get a highlight. Click `ALL` to go back.

In ALL mode, a change of a knob makes the same change on all four tracks. The tracks keep their differences. For example, with `TRANS` at 0, +2, +4, and -7, a turn of one step up gives +1, +3, +5, and -6.

- The knobs show the selected track. The display shows the values of all four tracks.
- Tracks that have the same value keep the same value. Thus you can give all four tracks a new `SEED` with one knob.
- A track stops at the end of the knob range, and the other tracks continue. When you turn the knob back, that track starts to move again at the correct point, so the differences come back.
- A typed value and a double-click (reset) also move the other tracks by the same quantity. They do not put all four tracks on the same value. To do that, use the menu item **Copy track N to**.
- One Rack undo restores all four tracks.
- Mutes, randomize, and the Hosking CV expander do not use ALL mode.
- Rack saves the mode with the patch.

### How to make variations

Keep the same `SEED` on two tracks. Then use one of these methods:

- **Change a shape control.** Give the second track a different `DIFF`, `AR`, or `DISP`. The two tracks use the same random draws, so their contours stay related.
- **Increase `VAR`.** At 0, the track is the same as the theme. With a small value, the track starts the same as the theme and then takes a different turn. At 1, the track has no relation to the theme, but it still starts on the same note. Each track has its own variation. A higher value keeps the changed steps of a lower value and adds more.

  One new draw also moves the notes after it, so the knob has a curve that gives fine control at low values:

  | `VAR` | Steps with a new draw | Notes that change (default settings, 16 steps) |
  |---|---|---|
  | 0.10 | 1% | 4% |
  | 0.25 | 6% | 24% |
  | 0.50 | 25% | 60% |
  | 0.75 | 56% | 80% |
  | 1.00 | 100% | 90% |

  The last column is larger with a longer loop or a higher `DIFF`, and smaller with a lower `DISP`. It stops at 90% because two melodies with no relation have the same note on approximately 1 step in 10.
- **Change the rhythm.** `VAR` changes pitches only. Use `DENS`, `STEPS`, `SHIFT`, and `TEMPO` for rhythm.

To start a variation from an existing track, use the menu item **Copy track N to**.

### Tracks stay in sync

The module calculates the step of each track from the number of clocks since the last reset. It does not count steps one at a time. Thus two tracks with the same `TEMPO` and `STEPS` are always on the same step, whatever you changed before.

A change of `TEMPO` or `STEPS` moves the track to the step where it would be if it always had that setting.

### Right-click menu

- **Root note** and **Scale**: all tracks use the same root and scale.
- **Poly channels**: mono to 8 channels. Each new note goes to the next channel.
- **Outputs**:
  - **One track for each jack** (default): `V1` to `V4` and `G1` to `G4` each carry one track.
  - **All tracks on V1 and G1**: `V1` and `G1` carry all four tracks on one polyphonic cable. Channel 1 is track 1, channel 2 is track 2, and so on. Connect the two cables to a polyphonic voice to play all four tracks. The labels of the two jacks change to `V1-4` and `G1-4`.
    - There are always four channels. A muted track, or a track with density 0, keeps its channel with the gate low.
    - `V2` to `V4` and `G2` to `G4` continue to carry one track each.
    - Each track is mono in this mode. **Poly channels** is grey in the menu and shows `1 for each track`. Your setting comes back when you select **One track for each jack**.
- **Knobs change all tracks**: the same as a click on the word `TRACK` (ALL mode).
- **Copy track N to**: copies the ten values of the selected track to a different track, or to all other tracks. Rack undo restores the old values.

### Notes on the generator

- `DISP` sets the range and `DIFF` and `AR` set the shape. The module scales the series by its expected size, which it calculates from `DIFF`, `AR`, and `STEPS` only. Thus a change of `DIFF` or `AR` does not change the range.
- Because `STEPS` is part of that calculation, a change of `STEPS` can move some notes. This occurs mainly when `DIFF` is more than 0.5.
- The typical size of the melody is 40% of the dispersion limit. Approximately 1% to 3% of the notes hit the limit.

### Patch ideas

#### Theme and three variations

1. Click the track 1 column on the display. Track 1 has the default values.
2. Right-click the module. Select **Copy track 1 to**, then **All other tracks**.
3. Click the track 2 column. Set `VAR` to 0.25.
4. Set `VAR` to 0.50 on track 3. Set `VAR` to 0.75 on track 4.
5. Connect `V1` to `V4` and `G1` to `G4` to four voices.
6. Or select **Outputs**, then **All tracks on V1 and G1**. Connect the two cables to one polyphonic voice.

All four tracks start on the same note and play the same rhythm. Only the pitches change. Track 4 is the most different from the theme.

#### Bass and lead

1. Click the track 1 column. Right-click the module and select **Copy track 1 to**, then **Track 2**.
2. Click the track 2 column. Set `TEMPO` to x1/2.
3. Set `STEPS` to 8 on track 2. The loop of track 2 is now 16 clocks, the same as track 1.
4. Set `TRANS` to -7 on track 2. In a scale with seven notes, this is one octave down.
5. Connect `V1` and `G1` to a lead voice. Connect `V2` and `G2` to a bass voice.

#### Same rhythm, two melody shapes

1. Copy track 1 to track 2, as in the recipe above.
2. Set `AR` to 0.80 on track 1. Set `AR` to -0.80 on track 2.
3. Connect `V1` to one oscillator and `V2` to a second oscillator.
4. Connect `G1` to one envelope. Use this envelope for both voices.

Tracks with the same `SEED` and `DENS` have the same gates. Track 1 moves in smooth lines. Track 2 moves in a zigzag.

#### Long release without a cut

A gate lasts half a step. A long release can overlap the next note. Polyphonic channels prevent this cut.

1. Select **Poly channels**, then **2 channels**.
2. Connect `V1` to a polyphonic oscillator.
3. Connect `G1` to a polyphonic envelope. Set a long release.
4. Send the output of the VCA to a module that sums the channels into one cable.

Each new note goes to the next channel. The tail of one note continues on its own channel.

#### Loops that drift apart

1. Copy track 1 to track 2.
2. Set `STEPS` to 16 on track 1. Set `STEPS` to 12 on track 2.
3. Connect `V1` and `V2` to two voices.

Both loops start on the same note. They are out of step in between. They start together again after 48 clocks.

#### Restart each bar

1. Connect a clock to `CLK`.
2. Connect a clock divider to `RST`. Set it to send one pulse every 16 clocks.
3. Use tracks with different `STEPS` or `TEMPO`.

Each track plays step 1 on the first clock of each bar. Send the reset pulse at the same time as the clock, or before it. If you send it after the clock, the track restarts one clock later.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| Track 2, 3, or 4 gives no gates. | These tracks start with `DENS` at 0. Increase `DENS`. |
| A track gives no gates and its values are grey. | The track is muted. The `M` has a red box. Click the `M` again. |
| Nothing plays. | `CLK` has no clock. A clock pulse must go above 2 V. Hosking also plays nothing until the first clock after a reset. |
| A turn of a knob changes all four tracks. | ALL mode is on. The display shows `ALL`. Click `ALL`, or turn off **Knobs change all tracks**. |
| The knobs do not change the track that I hear. | The knobs change the selected track only. Click the column of the track that you want. |
| A value on the display is white and does not agree with the knob. | A Hosking CV expander changes this value. The display shows the value in use (knob plus voltage). |
| My mono voice plays only track 1 from `V1`. | **All tracks on V1 and G1** is on. `V1` has four channels, and a mono voice reads channel 1. Use a polyphonic voice, or select **One track for each jack**. |
| **Poly channels** is grey in the menu. | **All tracks on V1 and G1** is on. Each track is mono in this mode. Select **One track for each jack** to use polyphonic channels. |
| The notes are too low or too high. | The root note is at octave 3 (-1 V, with C4 at 0 V). Hosking has no octave setting. Use the octave control of the oscillator, or use `TRANS`. |
| The notes end too early. | A gate lasts half a step, and you cannot change it. Use a slower clock, or set `TEMPO` to x1/2 on the track. |

## Hosking CV

<p align="center"><img src="docs/screenshots/HoskingCV.png" alt="Hosking CV panel" height="400"></p>

Hosking CV (panel name: `hosking cv`) is an expander for Hosking (6 HP). It changes the ten values of one track with voltages.

### Basic use

1. Put Hosking CV directly to the right of Hosking. The display of the expander shows `NO HOSKING` if it does not find a Hosking.
2. Set the `TRACK` knob to the track that you want to change. The display and the knob pointer show the colour of that track.
3. Connect voltages to the inputs. Each input has the name of the knob that it changes.

### How a voltage changes a value

- The voltage adds to the knob value. It does not replace the knob value, and the knob does not move.
- 10 V moves a value through its full range. Thus, with a knob fully left, 10 V gives the same result as the knob fully right. 5 V moves a value through half of its range.
- A negative voltage moves a value down.
- The result stops at the ends of the knob range.
- An input with no cable has no effect.

### What you see on Hosking

- **On the knob:** a ring shows the full travel. A blue arc goes from the knob setting to the value in use, and a blue dot shows the value in use.
- **On the display:** the value in use is shown in white.

The knob marks show only for the track that is selected on Hosking.

### More than one track

To change more than one track at the same time, put more than one Hosking CV in a row to the right of Hosking. If two expanders select the same track, their voltages add.

Hosking reads up to eight expanders in a row. Hosking CV and Hosking MIDI modules can be in the same row, in any order.

### Patch ideas

#### Pitch range that moves

1. Put Hosking CV to the right of Hosking. Set `TRACK` to the track that you want to change.
2. Connect a slow LFO (0.05 to 0.2 Hz, -5 V to +5 V) to `DISP`.
3. Set `DISP` on Hosking to 0.50.

The pitch range moves between 0 and 1 in each LFO cycle. At the lowest point, the track plays one note. At the highest point, the limit is two octaves above and below the first note.

#### Melody that changes slowly

1. Set `TRACK` on the expander to the track that you want to change.
2. Set `VAR` on Hosking to 0.
3. Connect an envelope or a slow positive LFO (0 to 10 V) to `VAR`.

At 0 V, the track plays the theme. When the voltage increases, more steps change. A higher level keeps the changes of a lower level and adds more. The melody goes away from the theme and then comes back to it.

#### Rhythm that builds up

1. Set `TRACK` to 2.
2. Set `DENS` to 0 on track 2 (the default).
3. Connect a ramp or a slow envelope (0 to 10 V) to `DENS`.
4. Connect `V2` and `G2` to a voice.

Track 2 is silent at 0 V. More gates come in when the voltage increases. Each higher density keeps the gates of a lower density.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The display shows `NO HOSKING`. | Hosking is not to the left. Only Hosking CV and Hosking MIDI modules can be between them. Hosking reads up to eight modules in a row. |
| An input has no effect. | `TRACK` selects a different track from the one that you hear. Or the value is at the end of its range already. Select the correct track. |
| I do not see the blue arc on a knob. | The marks show only for the track that is selected on Hosking. Click that track on Hosking. |
| A polyphonic cable changes only one thing. | Hosking CV reads channel 1 only. Use a cable with one channel. |
| The melody changes at random. | A noisy or moving voltage is on an input. Each change of a value makes a new sequence. A small voltage on `SEED` makes a large change, because 10 V is 10000. |
| Fast modulation sounds stepped. | Hosking reads the inputs 1500 times each second at 48 kHz. Use slow signals, not audio-rate signals. |

## Hosking MIDI

<p align="center"><img src="docs/screenshots/HoskingMidi.png" alt="Hosking MIDI panel" height="400"></p>

Hosking MIDI (panel name: `hosking midi`) is an expander for Hosking (20 HP). It shows the notes of all four tracks on a piano roll. It has no jacks and no knobs, and it does not send MIDI data. There are two views: steps and time.

### Basic use

Put Hosking MIDI to the right of Hosking (Hosking CV modules can be between them). The display shows `NO HOSKING` if it does not find a Hosking.

### What the piano roll shows

- **Pitch** goes from bottom to top. A horizontal line with a name (for example `C4`) marks each root note. The range adjusts to the notes of the tracks on the roll.
- **Each track has its colour**: track 1 is green, track 2 is amber, track 3 is cyan, and track 4 is magenta.
- **Note length** is the gate length, which is half of a step. A note becomes brighter while it plays.
- If two tracks have the same note at the same place, each track is 1 pixel lower than the track before, so that you can see all of them.
- A track with density 0 has no notes, so it is not on the roll.

The roll calculates the notes from the settings, the same as Hosking does. When you change a setting, the roll changes immediately.

### Steps view (default)

The horizontal axis is the step number, as in Fugue Machine.

- The pattern of each track does not move. Step 1 of each track is in the same column, so you can see where a variation is different from the theme.
- Each track has a playhead in its colour. A playhead moves at the speed of its track (`TEMPO`) and goes back to the start at the end of its loop (`STEPS`).
- `SHIFT` moves the playhead. The pattern stays.
- The axis is as long as the largest `STEPS` of the tracks on the roll. A line in the colour of the track marks the end of a shorter loop.

### Time view

The horizontal axis is time in clocks. This view shows which notes sound at the same time.

- One white line shows the position.
- A fast track has notes that are near together. A slow track has notes that are far apart.
- One page is as long as the longest loop of the tracks on the roll. For example, 16 steps at x1/2 is 32 clocks.

### Mouse

- **Click a track number** at the top right to hide or show that track on the roll. The number of a hidden track is grey. The track continues to play.
- **Hold the mouse on a note** to see its track, step, and pitch, for example `Track 2, step 7, D#4`.

### Right-click menu

- **View**: **Steps (a playhead for each track)** or **Time (one playhead)**.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The display shows `NO HOSKING`. | Hosking is not to the left of this module. Only Hosking CV and Hosking MIDI modules can be between them. Hosking reads up to eight modules in a row. |
| A track is not on the roll. | The track has density 0, or you hid it. A hidden track has a grey number. Click the number to show the track. |
| There is no playhead or white line. | The clock has not started, or a reset pulse stopped it. The playhead shows on the next clock. |
| The notes of one track are dim. | The track is muted on Hosking. Click the `M` of that track on Hosking. |

## SplineLab

<p align="center"><img src="docs/screenshots/SplineLab.png" alt="SplineLab panel" height="400"></p>

SplineLab is a curve instrument (16 HP). You draw one cycle of a curve with 2 to 16 nodes. The module plays the curve as a loop. It can be an LFO, an oscillator, an envelope, or a step sequencer.

The display shows time from left to right (one cycle) and voltage from bottom to top (-5 V to +5 V). The curve is a closed loop: after the last node it goes back to the first node.

### Basic use

1. Connect `OUT` to a destination. With the default settings you get a slow wave (1 Hz) that is almost a sine wave.
2. Drag the nodes in the display to change the shape.
3. Turn `TENS`, `CONT`, and `BIAS` to change how the curve bends between the nodes.

### Mouse (in the display)

- **Drag a node** to move it. A node cannot go past the nodes beside it.
- **Double-click an empty area** to add a node there.
- **Double-click a node** to delete it. The minimum is 2 nodes.
- **Click `+` or `-`** at the bottom right of the display to change the number of nodes. `+` adds a node in the middle of the widest space between two nodes. The new node is on the curve, so the shape stays almost the same. `-` removes the node that has the least space around it. Thus `-` after `+` puts the curve back.
- **Right-click a node** to set its gate (see `GATE` below) or to delete it.
- **Hold the mouse on a node** to see its number, time, voltage, and gate setting at the bottom of the display.
- **Hold Cmd while you drag** to snap the node to the grid. If "Snap nodes to grid" is on in the menu, Cmd stops the snap.
- Rack undo (Cmd+Z) works for each change of the curve.

Node colours: a green node gives a trigger, an amber node gives a gate, and a hollow node gives no gate.

### Knobs

| Knob | Range | Function |
|---|---|---|
| `FREQ` | 0.016 Hz to 64 Hz (LFO), 4 Hz to 16.7 kHz (VCO) | Speed of the cycle. At the centre: 1 Hz (LFO) or C4 (VCO). In `LFO` range with a clock connected, it sets the ratio. |
| `TENS` | -1 to 1 | Tension. At +1 the curve is flat at each node and steep between the nodes. At -1 the bends are large and can go above a node. |
| `CONT` | -1 to 1 | Continuity. At 0 the curve is smooth through each node. At -1 there is a sharp corner at each node (straight lines). At +1 the corner points the opposite way. |
| `BIAS` | -1 to 1 | Bias. Leans each bend to before the node (negative) or to after the node (positive). |
| `LEVEL` | 0 % to 200 % | Output level of `OUT`. Above 100 %, the curve goes past ±5 V. The clip mode (right-click menu) then changes the shape, so `OUT` always stays in -5 V to +5 V. |

`TENS`, `CONT`, and `BIAS` have an effect only when `CURVE` is `SPLINE`.

Each knob has an input below it:

- `V/OCT` adds to `FREQ`, 1 V for each octave.
- The `CV` inputs of `TENS`, `CONT`, and `BIAS` add to the knob. 5 V is the full range of the knob. The sum can go to -2 or +2, which gives more extreme shapes than the knob alone. The display shows the curve in use.
- The `CV` input of `LEVEL` multiplies the level: 0 V is silent and 10 V is the level of the knob. Use it with an envelope as a VCA.

### Switches

Click a switch to go to the next setting.

- `RANGE`: `LFO` or `VCO`. In `VCO`, the module makes four points for each sample and filters them, to decrease aliasing. This adds a delay of 4 samples to `OUT`. In `VCO`, the module ignores the `CLK` input. The display does not show the playhead in `VCO`.
- `PLAY`: `LOOP` or `ONCE`. In `ONCE`, the curve plays one time for each pulse at `SYNC`, then stops. Use this for envelopes.
- `CURVE`: `SPLINE` (smooth curve), `LINEAR` (straight lines), or `STEP` (each node holds its voltage until the next node).

### Inputs and outputs

| Jack | Function |
|---|---|
| `SYNC` | A pulse starts the cycle from the beginning. |
| `CLK` | Clock input, for the `LFO` range only. With a cable here and `RANGE` at `LFO`, `FREQ` sets the speed as a ratio of the clock: /32, /16, /8, /4, /3, /2, x1, x2, x3, x4, x8, x16, x32. At x1, one clock pulse is one cycle. At /4, four clock pulses are one cycle. `V/OCT` has no effect, and the display shows `CLK` and the ratio. With `RANGE` at `VCO`, the clock has no effect: `FREQ` and `V/OCT` set the pitch. The cycle stays in step with the clock pulses. If the clock stops, the playhead stops. |
| `GATE` | +10 V gate or trigger, from the gate setting of each node. **Trigger**: a 1 ms pulse when the playhead gets to the node. **Gate**: high from this node until the next node. **Off**: nothing. A node that you add with a double-click starts as Trigger. A node that you add with `+` or **Number of nodes** gets the gate setting of the node before it. |
| `STEP` | The voltage of the last node that the playhead passed. Use it as a pitch sequence (see below). |
| `EOC` | A 1 ms pulse (+10 V) at the end of each cycle. |
| `OUT` | The curve, -5 V to +5 V. |

### Polyphony

SplineLab can play up to 16 voices. All voices play the same curve. Each voice has its own playhead.

- The number of voices is the largest number of channels on these inputs: `V/OCT`, `SYNC`, and the four `CV` inputs. With mono cables only, there is one voice.
- `OUT`, `GATE`, `STEP`, and `EOC` have one channel for each voice.
- A polyphonic cable gives channel N to voice N. A mono cable goes to all voices. For example, a mono `SYNC` pulse starts all voices together, and a polyphonic `SYNC` cable starts each voice with its own pulse.
- For a chord, set `RANGE` to `VCO` and connect a polyphonic pitch cable to `V/OCT`.
- For polyphonic envelopes, set `PLAY` to `ONCE` and connect a polyphonic gate cable to `SYNC`.
- `CLK` is mono. With a clock in `LFO` range, all voices have the speed of the clock.
- The display shows the playhead of voice 1. With more than one voice, the bottom line shows the number of voices (for example `POLY 4`).
- Each voice uses processor time. In `VCO` range, a voice uses more than in `LFO` range.

### Step sequencer

Each node is one step. The time between nodes is the length of the step, so steps can have different lengths.

1. Right-click the panel and select **Load shape > 8-step sequence**.
2. Connect a clock to `CLK` and set `FREQ` to `/8`: each step is then one clock pulse.
3. Connect `STEP` to the V/oct input of a voice and `GATE` to its gate input.
4. Drag the nodes up and down to change the notes.

The right-click menu has the settings of the `STEP` output:

- **STEP output range**: the voltage of a node at the top of the display: 1 V, 2 V, or 5 V. The bottom is the same voltage, negative. The default (1 V) gives two octaves from bottom to top.
- **STEP quantizer scale**: Off, Chromatic, Major, Minor, Dorian, Mixolydian, Major pentatonic, Minor pentatonic, Blues, Whole tone. With a scale, the display shows the note name of a node when you hold the mouse on it.
- **STEP quantizer root note**: C to B.

`LEVEL` has no effect on `STEP`.

### Right-click menu

- **Load shape**: Sine, Triangle, Saw, Square, Envelope, 8-step sequence, or Random. A shape replaces the nodes. The six fixed shapes also set the `CURVE` switch. **Random** makes 4 to 10 nodes with Trigger gates and does not change `CURVE`.
- **Number of nodes**: 2 to 16. This does the same as the `+` and `-` buttons, in one step.
- **Space nodes evenly in time**: puts the nodes at equal distances. The voltages and the gates stay the same. Use this for a step sequence.
- **Clipping (above 5 V)**: what happens when the curve goes outside -5 V to +5 V. **Hard** makes it flat. **Soft** makes it round. **Fold** sends it back in the opposite direction. **Wrap** brings it in at the opposite limit.
- **STEP output range**, **STEP quantizer scale**, **STEP quantizer root note**: see above.
- **Snap nodes to grid** and **Grid divisions**: with the snap on, a node that you drag goes to the nearest grid line in time (4 to 32 divisions of the cycle) and to the nearest 0.5 V. If the quantizer has a scale, the node goes to the nearest note of the scale.

Rack's Randomize makes random nodes. It does not change `RANGE`, `PLAY`, or `LEVEL`.

### Notes

- The spline is a Kochanek-Bartels spline. Tension, continuity, and bias are the three parameters of that spline.
- The idea of a curve of up to 16 nodes with tension, continuity, and bias comes from the Splines Eurorack module by Thorn Audio. SplineLab is not a copy of that module: the panel, the mouse editor, and the code are new, and many functions are different.

### Patch ideas

#### Envelope for a VCA

1. Right-click the panel. Select **Load shape > Envelope**.
2. Set `PLAY` to `ONCE`.
3. Connect a gate or a trigger to `SYNC`.
4. Connect `OUT` to the CV input of a VCA.
5. Use `FREQ` to set the length. At the centre, the cycle takes 1 s.
6. Drag the nodes to change the attack, the decay, and the sustain level.

The peak of this envelope is 5 V. For a polyphonic synth, connect a polyphonic gate to `SYNC`. Connect the velocity cable to the `CV` input of `LEVEL`. Each voice then gets its own envelope and its own level.

#### Wave folder oscillator

1. Set `RANGE` to `VCO`.
2. Select **Load shape > Sine**.
3. Select **Clipping (above 5 V) > Fold**.
4. Connect a pitch cable to `V/OCT`. Connect `OUT` to your mixer.
5. Turn `LEVEL` above 100 %. The curve goes above 5 V and folds back. More level gives more folds.

For a fold depth that moves, set `LEVEL` to 200 %. Connect an envelope (0 V to 10 V) to the `CV` input of `LEVEL`. The envelope also works as a VCA.

#### Oscillator with a changing wave

1. Set `RANGE` to `VCO`. Select **Load shape > Sine**.
2. Connect a pitch cable to `V/OCT`.
3. Connect a slow LFO to the `CV` input of `CONT`.

The wave changes between a smooth wave and a wave with straight lines. At -1 on `CONT`, the curve is straight lines between the nodes. Drag a node up or down to change the sound more. Try this with `TENS` and `BIAS` also.

#### Filter sweep that follows the clock

1. Select **Load shape > Sine**. Keep `RANGE` at `LFO`.
2. Connect a clock to `CLK`.
3. Set `FREQ` to `/16`. The display shows `CLK /16`. If the clock pulses are 16th notes, one cycle is one bar.
4. Connect `OUT` to the cutoff CV of a filter. Use `LEVEL` to set the depth.
5. Connect a reset pulse to `SYNC`. The sweep then starts again at each reset.

#### Random melody

1. Set `CURVE` to `STEP`.
2. Select **Load shape > Random**. Select **Number of nodes > 8**.
3. Select **Space nodes evenly in time**.
4. Set **STEP quantizer scale** to **Minor pentatonic**. Set **STEP quantizer root note** to your key.
5. Connect a clock to `CLK`. Set `FREQ` to `/8`. Each step is one clock pulse.
6. Connect `STEP` to the V/oct input of a voice. Connect `GATE` to its envelope.

Select **Load shape > Random** again for a new melody. Every node gives a trigger.

#### Vibrato that starts again on each note

1. Keep `RANGE` at `LFO` and `PLAY` at `LOOP`. Select **Load shape > Sine**.
2. Set `FREQ` to about 5 Hz. The display shows the value.
3. Connect the gate of your keyboard to `SYNC`. The wave starts from the first node on each key press.
4. Connect `OUT` to an attenuator. Connect the attenuator to the V/oct input of the oscillator.
5. Set the attenuator to a very low level. Full level gives a large pitch change.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| `OUT` stays at one voltage. | `PLAY` is `ONCE` and no pulse comes to `SYNC`. Connect a pulse, or set `PLAY` to `LOOP`. Also make sure that `LEVEL` is not at 0 %. A cable with 0 V at the `CV` input of `LEVEL` also gives silence. |
| `FREQ` shows a ratio, and `V/OCT` has no effect. | A cable is connected to `CLK` and `RANGE` is `LFO`. The clock sets the speed. Remove the cable, or set `RANGE` to `VCO`. |
| The cycle does not follow the clock. | The module needs two clock pulses to measure the speed. If the clock stops, the playhead stops. In `VCO` range, the module ignores `CLK`. |
| `TENS`, `CONT`, and `BIAS` have no effect. | They work only when `CURVE` is `SPLINE`. Set `CURVE` to `SPLINE`. |
| The peaks of the curve are flat, or the shape is not what I drew. | `LEVEL` is above 100 %, so the curve goes outside -5 V to +5 V. The clip mode changes the shape. Select a different mode in **Clipping (above 5 V)**, or turn `LEVEL` down. |
| `GATE` gives no pulse, or the pulse is too short. | A hollow node gives no gate. Right-click the node and select **Trigger** or **Gate**. A trigger is 1 ms long. Select **Gate** for a module that needs a longer signal. |
| The notes from `STEP` are out of tune. | **STEP quantizer scale** is **Off**. Select a scale and a root note. Also check **STEP output range**: a node at the top gives 1 V, 2 V, or 5 V. |
| I cannot add a node, or move a node past another node. | The maximum is 16 nodes. A node cannot go past the nodes beside it. Delete the node and add a new node where you want it. |

## Impulse

<p align="center"><img src="docs/screenshots/Impulse.png" alt="Impulse panel" height="400"></p>

Impulse is a polyphonic attack-decay envelope with a VCA (8 HP). A trigger starts a cycle: the level goes up to its peak, then down to zero. `ENV` gives the envelope. `OUT` gives the signal at `IN`, multiplied by the envelope.

The envelope curves agree with measurements of the NYSTHI Poly AD module.

### Basic use

1. Connect a trigger or a gate to `TRIG`. The length of a gate has no effect.
2. Connect a sound source to `IN` and connect `OUT` to your mixer. Each trigger gives one note.
3. Turn `ATTACK`, `DECAY`, and `SHAPE`. The display shows the shape of the cycle.

For polyphony, connect a polyphonic gate cable to `TRIG` (for example, from a MIDI module). Each channel gets its own envelope.

### Display

The display shows one cycle at full velocity. The width of each stage agrees with its time. `A` and `D` are the real times of the attack stage and the decay stage (see `SHAPE` below). The curve and the times are those of voice 1, with the CV voltages included.

Each voice that plays is a white dot. The height of the dot is the level of that voice, so a voice with a low velocity is below the curve.

When **Loop** is on (see the right-click menu), a circle with an arrow shows between the two times.

### Knobs

| Knob | Range | Function |
|---|---|---|
| `ATTACK` | 1 ms to 10 s | Time of the attack stage. Default: 2 ms. |
| `DECAY` | 35 ms to 10 s | Time of the decay stage. 108 ms is at 20 % of the knob. Default: 300 ms. |
| `SHAPE` | 0 to 1 | Shape of the two stages. At 0 the stages are almost straight lines. At 1 they are steep exponential curves. Default: 0.5. |

Each knob has a `CV` input below it. The voltage adds to the knob: 10 V moves the value through the full range of the knob, and a negative voltage decreases the value. With a polyphonic cable, each voice gets its own value.

The `SHAPE` CV has an effect at all times, not only at the start of a cycle. A slow voltage (for example, an LFO) bends the curve smoothly. A voltage that jumps during a cycle makes a jump in the envelope, which you can hear as a click. If you use a stepped voltage, change it at the same time as the trigger.

While a cable is connected to a `CV` input, marks around the knob show the modulation, the same as on Hosking: a ring shows the full travel, a blue arc goes from the knob setting to the value in use, and a blue dot shows the value in use. The marks show voice 1.

`SHAPE` also changes the time of a stage. A stage ends when its curve gets to its target. A steep curve gets there before the knob time has passed, so the stage is shorter:

| `SHAPE` | Attack stage | Decay stage |
|---|---|---|
| 0 to 0.5 | 99 % to 100 % of the knob time | 100 % of the knob time |
| 0.75 | 81 % | 96 % |
| 0.9 | 48 % | 64 % |
| 1 | 33 % | 44 % |

### Inputs and outputs

| Jack | Function |
|---|---|
| `CV` (three) | CV for `ATTACK`, `DECAY`, and `SHAPE`. See above. |
| `TRIG` | A pulse starts a cycle. The number of channels of this cable sets the number of voices (1 to 16). If a trigger comes during a cycle, the attack starts from the level at that moment, so there is no click. |
| `VEL` | Velocity. 0 V to 10 V sets the peak of the envelope, for `ENV` and for `OUT`. 10 V is full level, 5 V is half level. With no cable, the level is full. The module reads the velocity at the start of each cycle. With a polyphonic cable, each voice gets its own velocity. |
| `IN` | Audio input of the VCA. A mono signal goes to all voices. With a polyphonic signal, each voice gets its channel. If there is only one voice, the module mixes all the channels into it. |
| `EOC` | A 1 ms pulse (+10 V) at the end of each cycle, for each voice. |
| `ENV` | The envelope, 0 V to 10 V at full velocity. |
| `OUT` | Audio output of the VCA: `IN` multiplied by the envelope. At the peak of a cycle with full velocity, the level is the same as at `IN`. |

### Right-click menu

- **Loop**: a new cycle starts at the end of each cycle, so the envelope runs without a trigger. A trigger starts the cycle from the beginning. The display shows a loop mark while this option is on.
- **Monophonic**: one voice only. A trigger on any channel of `TRIG` starts it, and the velocity comes from the same channel of `VEL`. The module mixes all the channels of `IN`. All outputs have one channel.
- **Sum OUT to mono**: `OUT` gives the sum of all the voices on one channel, with no change of level (the same as the VCV Sum module). Each voice keeps its own envelope. `ENV` and `EOC` stay polyphonic.

When you bypass the module, `IN` goes directly to `OUT`.

Rack's Randomize does not change the options of the right-click menu.

### Patch ideas

#### Plucked sound

1. Connect a clock or a sequencer gate to `TRIG`.
2. Connect an oscillator to `IN`. Connect `OUT` to your mixer.
3. Keep `ATTACK` at 2 ms. Set `DECAY` to about 20 % (108 ms) for a short pluck.
4. Turn `SHAPE` up to about 0.8. The decay falls fast and has a long tail.
5. Connect `ENV` to the cutoff CV of a filter. The sound is then bright at the start.

#### Hi-hat

1. Connect a noise source to `IN`. Connect `OUT` to a high-pass filter.
2. Connect a clock to `TRIG`.
3. Set `DECAY` near the minimum (35 ms to 60 ms) for a closed hi-hat. Set it to about 40 % (about 340 ms) for an open hi-hat.
4. Set `SHAPE` to 1 for a sharp decay.
5. Connect a sequence of 0 V to 10 V to `VEL`. Steps with a higher voltage are louder.

#### Slow swell

1. Set `ATTACK` to about 80 % (1.6 s). Set `DECAY` to about 80 % (about 3 s).
2. Set `SHAPE` to 0. Both stages are almost straight lines.
3. Connect a pad sound to `IN`. Send a trigger to `TRIG`.

The length of the trigger has no effect. The envelope always plays the full cycle.

#### Envelope as an LFO

1. Right-click the panel. Select **Loop**.
2. Set `ATTACK` and `DECAY`. The display shows the real time of each stage.
3. Set `SHAPE` to 0 for a shape that is almost a triangle.
4. Connect `ENV` to the CV input of a filter or a different module.

The fastest cycle is about 36 ms. A trigger at `TRIG` starts the attack again. `EOC` gives a clock at the same rate.

#### Second envelope after the first

1. Connect a trigger to `TRIG` of the first Impulse.
2. Connect `EOC` of the first Impulse to `TRIG` of a second Impulse.

The second envelope starts when the first envelope ends. Use it for a delayed second sound.

#### Keyboard voice with velocity

1. Connect the polyphonic gate of a MIDI-CV module to `TRIG`.
2. Connect the velocity output to `VEL`.
3. Connect a polyphonic oscillator to `IN`.
4. Select **Sum OUT to mono**. `OUT` then has one channel with all the voices.
5. Connect `OUT` to your mixer.

To use separate channels for effects, keep **Sum OUT to mono** off.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| There is no sound. | No cable is connected to `TRIG`, or `IN` has no signal. Connect a trigger to `TRIG`. With **Loop** on, no trigger is necessary. A `VEL` cable at 0 V also gives silence. |
| `OUT` is quieter than `IN`. | A `VEL` cable is connected and its voltage is below 10 V. 5 V gives half level. A source with a range of 0 V to 1 V gives 10 % or less. Without a cable, the level is full. |
| A gate does not start the envelope. | The trigger must go above 1 V, and then below 0.1 V before the next trigger. A gate that is high when the patch loads does not count. |
| The stage is shorter than the knob time. | `SHAPE` is high. A steep curve gets to its target early. The display shows the real time of each stage. |
| I hear clicks. | A stepped voltage on the `SHAPE` `CV` input changed during a cycle. Change it at the same time as the trigger. A very short `ATTACK` on a loud sound can also click. |
| `IN` is polyphonic, but `OUT` has one channel. | The number of voices is the number of channels on `TRIG`. A mono `TRIG` cable gives one voice. **Monophonic** also gives one voice. Use a polyphonic cable on `TRIG` and turn off **Monophonic**. |
| The envelope runs without a trigger. | **Loop** is on. Turn off **Loop** in the right-click menu. |
| `EOC` gives no pulse. | A new trigger came before the end of the decay. The module then starts a new attack and gives no pulse. Use a longer time between triggers, or a shorter `DECAY`. |

## Bounce

<p align="center"><img src="docs/screenshots/Bounce.png" alt="Bounce panel" height="400"></p>

Bounce simulates a ball that bounces in a half-circle bowl (6 HP). The ball has no friction and loses no energy, so it bounces for ever. The module sends the left-to-right position of the ball as a voltage on `X`.

The start position sets the whole path. The same start position always gives the same path.

### Basic use

1. Connect `X` to a pitch or CV input, for example the `IN` of Quantizz.
2. Turn `SPEED` to set how fast the ball moves.
3. Connect a clock or a trigger to `S&H` to get a new held value at each pulse. Without a cable, `X` follows the ball all the time.
4. Connect a voltage (0 V to 10 V) to `INITIAL` to select the start position. Without a cable, the module selects a random start position.
5. Connect a trigger to `RESET` to drop the ball again from its start position.
6. Right-click the module to set the output range.

### Display

| Line | Meaning |
|---|---|
| `POLY` | The number of channels at `X`. |
| `OUT` | The output range of `X` (for example `0–10 V`). |
| `INIT` | The start position of channel 1, from 0 to 10000. |

0 is the left rim of the bowl. 10000 is the right rim. 5000 is the centre.

A ball that starts at 5000 falls straight down and straight up. It stays in the centre, so `X` does not change. Any other start position gives a more complex path.

A small light at the right of each jack comes on when a cable is connected.

### Knob

| Knob | Range | Function |
|---|---|---|
| `SPEED` | 0 to 100 | Speed of the ball. 0 stops the ball. Default: 10. |

`SPEED` has no CV input. At 10, the simulation runs at half of its natural speed. At 20, the simulated time is the same as real time. At 100, the simulation runs five times faster. The ball follows the same path at each speed.

The module calculates the ball in steps of 0.5 ms of simulated time. `X` changes 100 times each second for each unit of `SPEED`. At `SPEED` 10, this is 1000 times each second.

### Inputs and outputs

| Jack | Function |
|---|---|
| `INITIAL` | Start position. 0 V gives 0 and 10 V gives 10000. The module clamps other voltages to 0 V to 10 V. A new voltage drops the ball again from the new start position. The number of channels of this cable sets the number of balls. |
| `S&H` | A pulse (1 V or more) holds the position of the ball at that moment. `X` stays at that value until the next pulse. The ball continues to move. When you connect a cable, the module holds the position at that moment. |
| `RESET` | A pulse (1 V or more) drops the ball again from its start position. |
| `X` | The position of the ball as a voltage. The range comes from the right-click menu. |

A mono cable at `S&H` or `RESET` controls all channels. A polyphonic cable controls each channel separately.

If an `S&H` pulse and a `RESET` pulse come at the same time, `X` gets the position of the new drop.

### Right-click menu

- **Output range**: the voltage range of `X`: 0–10 V, 0–5 V, 0–3 V, 0–2 V, 0–1 V, ±10 V, ±5 V, ±3 V, ±2 V, or ±1 V. Default: 0–10 V. The `Y` output of Bounce View uses the same range.
- **Polyphony (when Initial unpatched)**: 1 to 16 channels. The module uses this setting only when `INITIAL` has no cable.

The patch saves the range and the polyphony. It does not save the position of the ball. When you load a patch, the ball starts again.

### Polyphony

- With a cable at `INITIAL`, the module has as many channels as the cable. Each channel is a separate ball with its own start position.
- Without a cable at `INITIAL`, the **Polyphony** setting gives the number of channels. Each channel gets a random start position.

### Repeat a path that you like

1. Read the number at `INIT` on the display.
2. Divide it by 1000. For example, 4821 gives 4.821 V.
3. Send this voltage to `INITIAL`.
4. Send a pulse to `RESET` at the start of each phrase.

The ball then follows the same path each time. `INIT` shows only channel 1.

A voltage that changes fast at `INITIAL` (for example an audio-rate signal) drops the ball again and again. Then the path cannot develop.

### Patch ideas

#### Random melody in a key

1. Connect a clock module to `S&H`.
2. Connect `X` to the `IN` of Quantizz.
3. Set the output range to 0–2 V. This gives two octaves.
4. Set `ROOT` and `SCALE` on Quantizz, for example Minor Pentatonic.
5. Connect `OUT` of Quantizz to the 1 V/oct input of a VCO.

Each clock pulse gives a new note of the scale.

#### Melody that repeats

1. Make the patch above.
2. Connect a constant voltage to `INITIAL` (for example 4.821 V).
3. Connect a clock with one pulse for each bar to `RESET`.
4. Use the same clock source for `S&H`.

The ball starts again at each bar, so the notes repeat. Change the voltage at `INITIAL` to get a different melody.

#### Slow movement of two parameters

1. Put Bounce View directly to the right of Bounce.
2. Set `SPEED` to about 5.
3. Do not connect `S&H`.
4. Connect `X` to the cutoff CV of a filter.
5. Connect `Y` of Bounce View to the level CV of a VCA, or to the pan CV of a mixer.

The two CVs move in a related way, because both come from one ball.

#### Chord from four balls

1. Right-click Bounce. Set **Polyphony (when Initial unpatched)** to 4.
2. Set the output range to 0–2 V.
3. Connect a mono clock to `S&H`.
4. Connect `X` to the `IN` of Quantizz.
5. Connect `OUT` of Quantizz to a polyphonic VCO.

The mono clock holds all four channels at the same time. Each pulse gives a four-note chord of the scale.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| `X` does not change. | `SPEED` is 0, or the start position is near 5000. Turn up `SPEED`. Use a different start position. |
| The module has only one channel. | A mono cable is at `INITIAL`. The cable sets the number of channels, and the **Polyphony** menu has no effect. Use a polyphonic cable, or remove the cable. |
| The path is different each time that I load the patch. | Without a cable at `INITIAL`, the start position is random. Read `INIT` and send that number divided by 1000 (in volts) to `INITIAL`. |
| The ball starts again and again. | The voltage at `INITIAL` is not steady. Each change of 1 mV or more drops the ball. Use a steady voltage, or a sample-and-hold module. |
| `S&H` does not give new values. | The pulse must go above 1 V, and then below 0.1 V before the next pulse. Check the level of the clock. |
| The melody is not the same at each bar. | The pulses for `RESET` and `S&H` come from different sources, or `SPEED` changed. Use one clock source for both. Keep `SPEED` constant. |
| `X` sounds stepped when I use it as audio. | `X` changes 100 times each second for each unit of `SPEED`. Use `X` as a CV, not as an audio signal. |

## Bounce View

<p align="center"><img src="docs/screenshots/BounceView.png" alt="Bounce View panel" height="400"></p>

Bounce View is an expander for Bounce (6 HP). It shows the ball and its path in the bowl. It also has two outputs: `Y` gives the height of the ball, and `HIT` gives a pulse at each bounce.

Put Bounce View directly to the right of Bounce. The two modules must touch. Bounce View has no inputs. It gets all its data from Bounce.

### Basic use

1. Put Bounce View directly to the right of Bounce. The display shows the ball and its path.
2. When Bounce has more than one channel, turn `CH` to see a different ball.
3. Connect `Y` or `HIT` to other modules.
4. To change the colour, right-click the module and select **Animation color**.

### Display

The display shows the bowl as a half circle. The picture is turned by 90 degrees to fit the narrow panel. The bottom of the bowl is on the left, so the ball falls to the left. Only the picture is turned. The motion of the ball is the same.

The ball is a bright dot with a glow. The trail behind the ball fades over the last four bounces. The trail starts again when you change `CH`, or when the ball drops again (a `RESET` pulse, or a new voltage at `INITIAL`).

`CH` and a number at the top left of the display show the channel that you see.

When no Bounce is at the left, the display shows the empty bowl without the ball.

### Knob

| Knob | Range | Function |
|---|---|---|
| `CH` | 1 to 16 | The channel that the display shows. Default: 1. |

If `CH` is higher than the number of channels of Bounce, the display shows the last channel. `CH` does not change the outputs.

### Inputs and outputs

| Jack | Function |
|---|---|
| `Y` | Height of the ball. The rim of the bowl is the top of the range, and the bottom of the bowl is the bottom of the range. The range is the same as the range of `X` on Bounce. It has the same number of channels as Bounce. |
| `HIT` | A 10 V pulse of 1 ms each time that the ball hits the wall of the bowl. It has the same number of channels as Bounce. |

A hit counts only when the ball hits the wall with a speed of 0.1 or more (in the units of the simulation). A ball near the rim makes many very small hops. These hops give no pulses.

Without Bounce at the left, both outputs have one channel at 0 V.

### Right-click menu

- **Animation color**: the colour of the display: **Green** (default), **Amber**, **Cyan**, **Magenta**, **White**, or **Red**.

### Patch ideas

#### Drum triggers from the bounces

1. Put Bounce View to the right of Bounce.
2. Set `SPEED` on Bounce to about 40.
3. Connect `HIT` to the trigger input of a drum module.

Each bounce makes one hit. The rhythm is not regular. Increase `SPEED` to make the hits faster.

#### Accent from the height

1. Connect `HIT` to an envelope generator.
2. Connect `Y` to the level CV of a VCA after the envelope.
3. Set the output range on Bounce to 0–10 V.

A bounce near the rim gives a louder hit than a bounce near the bottom.

#### One ball for each drum

1. Set **Polyphony (when Initial unpatched)** on Bounce to 4.
2. Connect `HIT` to a polyphonic envelope, or split it into four cables for four drums.
3. Turn `CH` to see each ball on the display.

Each ball has its own `HIT` channel.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The display has no ball. `Y` and `HIT` are 0 V. | Bounce is not directly at the left. Move Bounce View so that the two modules touch. No other module can be between them. |
| `HIT` gives fewer pulses than I expect. | Very small hops near the rim do not count. Also, `SPEED` on Bounce can be 0. |
| `CH` does not change the picture. | Bounce has one channel. Increase the number of channels on Bounce with a polyphonic cable at `INITIAL`, or with the **Polyphony** menu. |
| The trail is short, or it disappears. | The trail shows only the last four bounces. It starts again when you change `CH` or when the ball drops again. |

## Quantizz

<p align="center"><img src="docs/screenshots/Quantizz.png" alt="Quantizz panel" height="400"></p>

Quantizz is a 1 V/oct quantizer (8 HP) with 35 scales and transposition in scale degrees. It has up to 16 channels and needs no clock.

With the Quantizz Convert expander, it changes its function: it converts notes from one scale to a different scale (see "Quantizz Convert" below).

### Basic use

1. Connect a pitch voltage to `IN`.
2. Set `ROOT` and `SCALE`.
3. `OUT` gives the nearest note of the scale. If two notes are at the same distance, the module uses the lower note.

### Display

The display shows the root, the scale, and the number of notes of the scale. `TR` is the setting of the `TRANS` knob.

The small keyboard shows one octave, from C to B. The notes of the scale are green. The root is white.

The first line shows `QUANTIZE`. While a Quantizz Convert is connected, it shows `ORIGINAL`, and the name above the knobs changes in the same way.

### Knobs, inputs, and outputs

| Control | Range | Function |
|---|---|---|
| `ROOT` | C to B | The root of the scale. |
| `SCALE` | 35 scales | The scale. See the table below. |
| `TRANS` | -7 to 7 | Transpose, in degrees of the scale at the output. The module transposes after it quantizes or converts. |
| `CV` | | Adds to `TRANS`. 1 V is 1 degree. The module rounds the voltage to a full degree. The sum of the knob and the voltage stays in -7 to +7. |
| `IN` | | Pitch input (1 V/oct). The number of channels of this cable sets the number of channels of `OUT`. |
| `OUT` | | Pitch output (1 V/oct). |

A transposition goes into the next octave when necessary. Thus +7 degrees is one octave in a scale with seven notes, and +5 degrees is one octave in a scale with five notes.

A `CV` cable with one channel goes to all voices. With a polyphonic cable, channel N changes voice N. A voice with no channel gets no transposition from the voltage.

Right-click the module for menus with the names of the roots and the scales.

When you bypass the module, `IN` goes directly to `OUT`. A voltage that is not a number gives 0 V.

### Patch ideas

#### Random notes in a key

1. Connect a noise or random source to the input of a sample-and-hold module. Connect a clock to its trigger.
2. Attenuate the output to a range of about 3 V.
3. Connect it to `IN` of Quantizz.
4. Set `ROOT` and `SCALE`, for example Minor Pentatonic.
5. Connect `OUT` to the 1 V/oct input of a VCO.

Each clock pulse gives a new note of the scale.

#### A third above

1. Connect a sequencer to two Quantizz modules.
2. Set the same `ROOT` and `SCALE` on both. Use a scale with 7 notes, for example Major.
3. Set `TRANS` on the second module to +2.
4. Connect the two outputs to two VCOs.

In a scale with 7 notes, +2 degrees is a third. The second voice stays in the key.

#### Chord from one note

1. Send one pitch to three inputs of a merge module. Connect the three-channel cable to `IN`.
2. Connect 0 V, 2 V, and 4 V to three inputs of a second merge module. Connect its output to `CV`.
3. Connect `OUT` to a polyphonic VCO.

Channel N of `CV` changes voice N. The three voices play degrees 1, 3, and 5 of the scale, from the input note.

#### Walk up and down the scale

1. Connect a steady pitch (for example from a MIDI-CV module) to `IN`.
2. Connect a slow triangle LFO with a range of about ±3 V to `CV`.
3. Connect `OUT` to a VCO.

The module rounds `CV` to whole degrees. The output moves in steps up and down the scale, up to 3 degrees on each side of the note.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The module does not quantize. The display shows `ORIGINAL`. | A Quantizz Convert is at the right, and it is not bypassed. The module converts and does not quantize. Bypass Quantizz Convert or move it away. |
| `CV` has no effect. | The module rounds `CV` to whole degrees. A voltage of less than 0.5 V gives no step. Use 1 V for each degree. |
| The display shows `TR +0`, but the pitch moves. | `TR` shows only the `TRANS` knob. The `CV` input adds to it. |
| The output is a different note from the one that I expect. | The module uses the nearest note of the scale. If two notes are at the same distance, it uses the lower note. Check `ROOT` and `SCALE`. |
| Only some voices of a polyphonic cable change with `CV`. | A polyphonic `CV` cable with fewer channels than `IN` gives no transposition to the other voices. Use a cable with the same number of channels, or a mono cable. |

## Quantizz Convert

<p align="center"><img src="docs/screenshots/QuantizzConvert.png" alt="Quantizz with Quantizz Convert" height="400"></p>
<p align="center"><em>Quantizz (left) with Quantizz Convert (right)</em></p>

Quantizz Convert (panel name: `convert`) is an expander for Quantizz (8 HP). Put it directly to the right of Quantizz.

While it is there, Quantizz does not quantize. It converts:

- `ROOT` and `SCALE` on Quantizz give the **original** scale. This is the scale of the notes at `IN`.
- `ROOT` and `SCALE` on Quantizz Convert give the **target** scale.
- Each degree of the original scale becomes the same degree of the target scale.

Example: the original is C Minor and the target is F Major. Then C D D# F G G# A# becomes F G A A# C D E.

To make Quantizz quantize again, bypass Quantizz Convert or move it away. The knobs keep their settings.

### What the module does with the notes

- The input must already be in the original scale. A note that is not in the original scale goes to the output with no change. The module does not quantize it, and it gets no transposition.
- The module adds the interval of each degree to the input voltage. It does not move the voltage to an exact note. Thus a small tuning offset at the input (less than 0.1 cent) stays at the output.
- The notes stay in the same order. In the example above, C, D, and E of the target are in the next octave.
- `TRANS` and `CV` on Quantizz transpose in degrees of the target scale.

### The two scales must have the same number of notes

The `SCALE` knob of Quantizz Convert goes only to scales with the same number of notes as the original scale. In the right-click menu, the other scales are not available. For example, F Major Pentatonic can become A Minor Pentatonic (five notes each), but not D Dorian (seven notes).

If you change the original scale to a scale with a different number of notes, the target scale becomes the original scale. Then select a new target scale. The module keeps the old target scale in memory. While the number of notes is different, the knob shows the original scale. The old target scale comes back when the number of notes agrees again.

When Quantizz Convert is not connected to a Quantizz, its `SCALE` knob has no limits.

### Displays

The top display shows the root, the scale, and the keyboard of the target scale, the same as on Quantizz.

The `MAP` display has one line for each degree: the number of the degree, the note of the original scale, the note of the target scale, and the change in semitones. If no Quantizz is connected, it shows `NO QUANTIZZ`.

### Patch idea: a major tune becomes a minor tune

1. Put Quantizz Convert directly to the right of Quantizz.
2. Set `ROOT` to C and `SCALE` to Major on Quantizz.
3. Set `ROOT` to C and `SCALE` to Minor on Quantizz Convert.
4. Connect a sequencer that plays only notes of C Major to `IN` of Quantizz.

Each degree of C Major becomes the same degree of C Minor.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The pitch does not change. | A note changes only if it is in the original scale and in tune within 0.1 cent. A note outside the scale, a note with glide or pitch bend, or a wrong `ROOT` on Quantizz goes through with no change. Quantize the input first. |
| The `MAP` display shows `NO QUANTIZZ`. | Quantizz is not directly at the left, or Quantizz Convert is bypassed. Put the modules side by side and remove the bypass. |
| `SCALE` does not go to the scale that I want. | Only scales with the same number of notes as the original scale are available. Change the original scale on Quantizz, or select a different target scale. |
| The target scale changed when I changed the scale on Quantizz. | The new original scale has a different number of notes. The target becomes the original scale. Select a new target scale. |
| Quantizz still quantizes. | Quantizz Convert is not directly to the right of Quantizz, or it is bypassed. Put it directly to the right of Quantizz. |

### Scales of Quantizz and Quantizz Convert

Offsets are semitones above the root in 12-tone equal temperament, verified against the installed Ableton Live factory Scale presets. Melodic Minor uses the ascending form. The Japanese and Pelog scales use those presets' 12-TET representations.

| Scale | Notes | Semitone offsets |
| --- | ---: | --- |
| Major | 7 | 0, 2, 4, 5, 7, 9, 11 |
| Minor | 7 | 0, 2, 3, 5, 7, 8, 10 |
| Dorian | 7 | 0, 2, 3, 5, 7, 9, 10 |
| Mixolydian | 7 | 0, 2, 4, 5, 7, 9, 10 |
| Lydian | 7 | 0, 2, 4, 6, 7, 9, 11 |
| Phrygian | 7 | 0, 1, 3, 5, 7, 8, 10 |
| Locrian | 7 | 0, 1, 3, 5, 6, 8, 10 |
| Whole Tone | 6 | 0, 2, 4, 6, 8, 10 |
| Half-whole Dim. | 8 | 0, 1, 3, 4, 6, 7, 9, 10 |
| Whole-half Dim. | 8 | 0, 2, 3, 5, 6, 8, 9, 11 |
| Minor Blues | 6 | 0, 3, 5, 6, 7, 10 |
| Minor Pentatonic | 5 | 0, 3, 5, 7, 10 |
| Major Pentatonic | 5 | 0, 2, 4, 7, 9 |
| Harmonic Minor | 7 | 0, 2, 3, 5, 7, 8, 11 |
| Harmonic Major | 7 | 0, 2, 4, 5, 7, 8, 11 |
| Dorian #4 | 7 | 0, 2, 3, 6, 7, 9, 10 |
| Phrygian Dominant | 7 | 0, 1, 4, 5, 7, 8, 10 |
| Melodic Minor | 7 | 0, 2, 3, 5, 7, 9, 11 |
| Lydian Augmented | 7 | 0, 2, 4, 6, 8, 9, 11 |
| Lydian Dominant | 7 | 0, 2, 4, 6, 7, 9, 10 |
| Super Locrian | 7 | 0, 1, 3, 4, 6, 8, 10 |
| 8-Tone Spanish | 8 | 0, 1, 3, 4, 5, 6, 8, 10 |
| Bhairav | 7 | 0, 1, 4, 5, 7, 8, 11 |
| Hungarian Minor | 7 | 0, 2, 3, 6, 7, 8, 11 |
| Hirajoshi | 5 | 0, 2, 3, 7, 8 |
| In-Sen | 5 | 0, 1, 5, 7, 10 |
| Iwato | 5 | 0, 1, 5, 6, 10 |
| Kumoi | 5 | 0, 2, 3, 7, 9 |
| Pelog Selisir | 5 | 0, 1, 3, 7, 8 |
| Pelog Tembung | 5 | 0, 1, 5, 7, 8 |
| Messiaen 3 | 9 | 0, 2, 3, 4, 6, 7, 8, 10, 11 |
| Messiaen 4 | 8 | 0, 1, 2, 5, 6, 7, 8, 11 |
| Messiaen 5 | 6 | 0, 1, 5, 6, 7, 11 |
| Messiaen 6 | 8 | 0, 2, 4, 5, 6, 8, 10, 11 |
| Messiaen 7 | 10 | 0, 1, 2, 3, 5, 6, 7, 8, 9, 11 |

## Fourier

<p align="center"><img src="docs/screenshots/Fourier.png" alt="Fourier panel" height="400"></p>

Fourier is an additive oscillator (24 HP). It adds up to 512 sine waves (partials) in each voice, and it has 1 to 5 voices. Knobs change the number of partials, their levels, their frequencies, and a comb that removes some of them.

**Credit:** Fourier is inspired by the XAOC Devices [Odessa](https://xaocdevices.com/main/odessa/), a hardware harmonic-cluster oscillator. The design follows the published Odessa manual. Fourier is not a copy: the code and the control curves are new, so the sound is similar but not the same. Fourier is not connected with or endorsed by XAOC Devices.

**A similar VCV Rack module:** [Bogaudio Additator](https://library.vcvrack.com/Bogaudio/Bogaudio-Additator) by Matt Demanett (a free module in the Bogaudio plugin). It is an additive oscillator, but it is not inspired by Odessa. Fourier is a separate design and does not use its code.

The full manual is in [docs/FOURIER_MANUAL.md](docs/FOURIER_MANUAL.md). It also has an introduction to additive synthesis, patch ideas, problems and solutions, specifications, and the formulas.

### Basic use

1. Connect `ODD` (or `EVEN`) to your mixer. With the default settings, you hear a sawtooth wave at C4.
2. Connect a pitch voltage (1 V/oct) to `V/OCT`.
3. Turn `PARTIALS` down to make the sound darker. At the minimum you hear only a sine wave.
4. Turn `DENSITY` up. At the maximum, the sawtooth becomes a square wave.
5. Turn `TENSION` away from the centre to make metallic (up) or noisy (down) sounds.

### Display

The top line shows the frequency of voice 1, and the values in use (knob + CV): `P` partials, `V` voices, `T` tension, `BANK` bank length, and `F` harmonic factor.

The bars show the spectrum of voice 1 in 12 bands of about 0.8 octave each. The number below a bar is the centre of its band in Hz. Each segment is 6 dB, and the top segment is the level of a 5 V sine wave. The colour goes from blue (quiet) to red (loud). The bars do not show the effect of FM.

### Knobs

| Knob | Range | Function |
|---|---|---|
| `COARSE` | ±5 octaves | Frequency. The centre is C4 (261.6 Hz). |
| `FINE` | ±100 cents | Fine tuning. |
| `PARTIALS` | 1 to 512 | Number of partials in each voice. Partials above 21 kHz are not made, so at high pitches fewer partials play. The last partial fades in, so a CV gives a smooth change. You cannot turn off the fundamental. But `FUND` (sine) has the same phase as the fundamental in `ODD` and `EVEN`, so you can remove it with a patch: mix `FUND` in with inverted polarity, at the level that cancels it. |
| `TILT` | −100 % to +100 % | How fast the level falls for higher partials. Partial k has the level 1/k^γ. −100 %: γ = 3 (dull). 0 %: γ = 1 (sawtooth). +100 %: γ = 0 (all partials at the same level, very bright). |
| `TENSION` | −100 % to +100 % | 0 % (the centre has a small dead zone): partials at exact multiples of the fundamental. Up: partials spread apart (a metallic, bell sound). Down: partials come nearer together (a dense, noisy cluster). Near −100 % the series turns back and some partials go below the fundamental. |
| `DENSITY` | 0 to 256 notches | Number of notches of the comb across the 512 partials. 0: no comb. 256: every even partial is removed. |
| `WARP` | 0 to 100 % | 0: the notches have equal distances. Up: the notches come nearer together at the bottom of the spectrum (a phaser effect). |
| `PEAKING` | 0 to 100 % | Shape of the comb. 0: narrow notches. 100 %: wide notches with narrow, resonant peaks. |
| `BANK` | −8 to +8 | Splits the partials between `ODD` and `EVEN`. See "Banks" below. |
| `FACTOR` | 1:8 to x8 | Multiplies the frequencies of the partials of one bank (not the fundamental). See "Banks" below. |
| `SPREAD` | 0 to 100 % | Detune of the unison voices: 0 to 12 semitones. The start of the travel gives slow beating, the end gives intervals. Voices 2 and 4 go down, voices 3 and 5 go up. With 5 voices, voices 2 and 3 get half the detune. |
| `EXP FM` | 0 to 100 % | Depth of the `EXP` input. At 100 %, 1 V changes the pitch by one octave. |
| `LIN FM` | 0 to 100 % | Depth of the `LIN` input. At 100 %, 1 V changes the frequency by 100 % of the fundamental. |
| `DENS CV`, `WARP CV` | 0 to 100 % | Depth of the `DENS` and `WARP` inputs. Default: 100 %. |

The `VOICES` button selects 1, 3, or 5 voices (green, orange, red light). A push also restarts all the sine waves at phase 0 (see "Phase" below).

### Banks

When `BANK` is 0, `ODD` and `EVEN` give the same signal with all the partials.

When `BANK` is not 0, the partials from partial 2 up go in groups. The size of a group is the value of `BANK` (without the sign). The groups go to `EVEN` and `ODD` in turn. The fundamental is on both outputs. Examples:

- `BANK` 1: `ODD` has partials 1, 3, 5, 7 ... and `EVEN` has partials 1, 2, 4, 6 ...
- `BANK` 3: `ODD` has partials 1, 5, 6, 7, 11, 12, 13 ... and `EVEN` has partials 1, 2, 3, 4, 8, 9, 10 ...

`FACTOR` changes the frequencies of one bank. When `BANK` is positive, it changes `EVEN`. When `BANK` is negative, it changes `ODD`. When `BANK` is 0, it changes all partials. For example, with `BANK` 3 and `FACTOR` x2, the partials of `EVEN` (but not the fundamental) are at twice their frequency.

### Inputs and outputs

| Jack | Function |
|---|---|
| `V/OCT` | Pitch, 1 V/oct (−5 V to +10 V). |
| `EXP` | Exponential FM. Its depth is the `EXP FM` knob. |
| `LIN` | Linear FM, through zero: when the frequency goes below zero, the waveforms turn backwards. The input is AC-coupled (below 20 Hz is removed), so use it with audio signals. Its depth is the `LIN FM` knob. Turn the knob to 0 when you do not use FM. |
| `CHORD` | Polyphonic, 1 to 5 channels. Each channel sets the pitch of one voice relative to the module pitch, in semitones (1 V/oct, rounded to the nearest semitone). Channel 1 is voice 1. While a cable is connected, the number of channels sets the number of voices, and the `VOICES` button has no effect on it. `SPREAD` still detunes the voices. |
| `SYNC` | A trigger restarts all the sine waves at phase 0. |
| `SPRD`, `PART`, `TILT`, `TENS`, `BANK`, `FACT`, `DENS`, `WARP`, `PEAK` | CV for the knob with the same name. The voltage adds to the knob: 10 V moves the value through the full range of the knob. |
| `ODD`, `EVEN` | The two outputs (see "Banks"). About ±4.5 V for a sawtooth. |
| `FUND` | The fundamental of voice 1, ±3 V: a sine wave, or a square wave (right-click menu). Use it to sync other oscillators. |

All inputs are monophonic, except `CHORD`. The outputs are monophonic.

While a cable is connected to a CV input, marks around the knob show the modulation, the same as on Hosking.

### Level

A sum of many sine waves can be much louder than one sine wave. Fourier keeps the level of each output about the same for all spectra: when you add partials, the lower partials become quieter. For spectra with many partials at the same level (`TILT` near +100 %), the peaks can get near ±10 V. A soft limit above ±8 V keeps the output below ±10 V.

### Phase

When `TENSION` is not at the centre, the partials are not at exact multiples of the fundamental, so their phases move apart. When you return `TENSION` to the centre, the waveform does not return to its first shape. To get the first shape again, push `VOICES` (three times to keep the same number of voices), send a trigger to `SYNC`, or use **Resync phases** in the right-click menu. A resync can make a small click.

### Right-click menu

- **Voices (when CHORD has no cable)**: 1, 3, or 5. This is the same as the `VOICES` button, but it does not restart the phases.
- **FUND output**: sine or square wave.
- **Resync phases**: restarts all the sine waves at phase 0.

### CPU

With 5 voices and 512 partials at a low pitch, Fourier uses about 9 % of one CPU core (M4 Max, 48 kHz). It uses less at higher pitches, because it does not make partials above 21 kHz.

## Ripple

<p align="center"><img src="docs/screenshots/Ripple.png" alt="Ripple panel" height="400"></p>

Ripple is a 26 HP polyphonic formant oscillator.

**Credit:** Ripple is inspired by the XAOC Devices [Sofia](https://xaocdevices.com/main/sofia/), a hardware formant oscillator. The design follows the published Sofia manual. Ripple is not a copy: the code and the control curves are new, so the sound is similar but not the same. Ripple is not connected with or endorsed by XAOC Devices.

**Another VCV Rack module inspired by Sofia:** [Venom Sofia's Daughter](https://library.vcvrack.com/VenomOscillations/SofiasDaughter) by David Benham (a commercial module in the Venom Oscillations plugin). Ripple is a separate design and does not use its code.

The `V/OCT` input sets the number of voices (1 to 16). All six outputs carry one channel per voice. Mono modulation controls every voice. Polyphonic modulation controls each voice separately. The displays show voice 1.

The full manual is in [docs/RIPPLE_MANUAL.md](docs/RIPPLE_MANUAL.md). It also has patch ideas and problems and solutions.

### First patch

1. Connect a pitch sequence to `V/OCT`. Connect `MAIN` to a VCA and monitor its output.
2. Turn `FUND/ELEM` clockwise to hear the ripples. Turn `A/B MIX` left to isolate A.
3. Sweep A’s `RATIO` to move its formant. Turn `DAMP` clockwise to make each burst last longer. Turn `WARP` away from center to change the ripple spacing within each burst.
4. Click the switch below A’s ratio knob to select `FIXED`. Play different notes. The ripple frequency now stays in place as the fundamental moves.
5. For a self-patch, connect `IMP B` to the jack at the bottom of A’s `RATIO` column. Start with the small knob above that jack at zero and raise it slowly.

### Controls and signals

- Each column is one control: large knob, mode switch, CV depth knob, CV jack. The voltage at the jack adds to the large knob at the top of the same column.
- The `PITCH FM` and `GLOBAL FM` columns each have a mode switch, a depth knob and a jack. New modules default to linear through-zero FM (TZ). At full depth with one FM input in use, −1 V stops the fundamental and −2 V reverses it at the original speed. Select EXP for exponential FM. Older patches load in EXP mode.
- Each element has separate ratio and decay tracking switches. In `TRACK`, pitch CV and pitch FM scale the selected property with pitch. In `FIXED`, the reference is middle C. Global FM changes the rate at which bursts repeat while keeping the ripple frequency and decay time fixed.
- The `A FORMANT` and `B FORMANT` displays draw one burst of each element and show its nominal frequency. The `FUNDAMENTAL` display shows the frequency and the nearest note. Warp changes the instantaneous ripple frequency over the cycle. At high settings, the model rolls off ripples near the audio bandwidth limit.
- `MAIN` mixes a mildly saturated fundamental with the two decaying ripples. `FUND` provides the pure sine. `A OUT` and `B OUT` provide the ripples before decay. These four outputs have a ±5 V range. `IMP A` and `IMP B` provide the decay envelopes from 0 to +8 V.
- Mix inputs accept ±5 V. Other modulation inputs accept ±10 V. The small knob above each of these jacks sets the input depth. The ratio, damp and warp depth knobs are at full depth by default. A blue arc on a ripple or mix knob shows the value after modulation.

## Build

You need the [VCV Rack 2 SDK](https://vcvrack.com/manual/Building#Building-Rack-plugins) and a C++ compiler (on a Mac: the Xcode command line tools). The Makefile uses the Rack SDK at `~/VCV/Rack-SDK`. To use an SDK in a different folder, give its path: `make RACK_DIR=/path/to/Rack-SDK`.

```
make            # build
make install    # build and install into Rack (restart Rack afterward)
make test       # tests of the engines (no Rack code)
make test-rack  # tests of the Rack modules
```
