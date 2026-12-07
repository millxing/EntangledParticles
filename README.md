# Entangled Particles

VCV Rack 2 plugin by Spunoza. MIT license.

## Hosking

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
- The values of a track with density 0 are dim, because that track is silent.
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

## Hosking CV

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

## Hosking MIDI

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

- **View**: Steps or Time.

## SplineLab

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
| `LEVEL` | 0 % to 200 % | Output level of `OUT`. Above 100 %, the curve can go above 5 V, and the clip mode then changes the shape. |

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
| `GATE` | +10 V gate or trigger, from the gate setting of each node. **Trigger**: a 1 ms pulse when the playhead gets to the node. **Gate**: high from this node until the next node. **Off**: nothing. New nodes start as Trigger. |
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

- **Load shape**: Sine, Triangle, Saw, Square, Envelope, 8-step sequence, or Random. A shape replaces the nodes and sets the `CURVE` switch.
- **Number of nodes**: 2 to 16. This does the same as the `+` and `-` buttons, in one step.
- **Space nodes evenly in time**: puts the nodes at equal distances. The voltages and the gates stay the same. Use this for a step sequence.
- **Clipping (above 5 V)**: what happens when the curve goes outside -5 V to +5 V. **Hard** makes it flat. **Soft** makes it round. **Fold** sends it back in the opposite direction. **Wrap** brings it in at the opposite limit.
- **STEP output range**, **STEP quantizer scale**, **STEP quantizer root note**: see above.
- **Snap nodes to grid** and **Grid divisions**: with the snap on, a node that you drag goes to the nearest grid line in time (4 to 32 divisions of the cycle) and to the nearest 0.5 V. If the quantizer has a scale, the node goes to the nearest note of the scale.

Rack's Randomize makes random nodes. It does not change `RANGE`, `PLAY`, or `LEVEL`.

### Notes

- The spline is a Kochanek-Bartels spline. Tension, continuity, and bias are the three parameters of that spline.
- The idea of a curve of up to 16 nodes with tension, continuity, and bias comes from the Splines Eurorack module by Thorn Audio. SplineLab is not a copy of that module: the panel, the mouse editor, and the code are new, and many functions are different.

## Impulse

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

## Quantizz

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

## Quantizz Convert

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

If you change the original scale to a scale with a different number of notes, the target scale becomes the original scale. Then select a new target scale. The knob keeps its old scale, and that scale is in use again when the number of notes agrees.

When Quantizz Convert is not connected to a Quantizz, its `SCALE` knob has no limits.

### Displays

The top display shows the root, the scale, and the keyboard of the target scale, the same as on Quantizz.

The `MAP` display has one line for each degree: the number of the degree, the note of the original scale, the note of the target scale, and the change in semitones. If no Quantizz is connected, it shows `NO QUANTIZZ`.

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

Fourier is an additive oscillator (24 HP). It adds up to 512 sine waves (partials) in each voice, and it has 1 to 5 voices. Knobs change the number of partials, their levels, their frequencies, and a comb that removes some of them.

**Credit:** Fourier is inspired by the XAOC Devices [Odessa](https://xaocdevices.com/main/odessa/), a hardware harmonic-cluster oscillator. The design follows the published Odessa manual. Fourier is not a copy: the code and the control curves are new, so the sound is similar but not the same. Fourier is not connected with or endorsed by XAOC Devices.

**A similar VCV Rack module:** [Bogaudio Additator](https://library.vcvrack.com/Bogaudio/Bogaudio-Additator) by Matt Demanett (a free module in the Bogaudio plugin). It is an additive oscillator, but it is not inspired by Odessa. Fourier is a separate design and does not use its code.

The full manual is in [docs/FOURIER_MANUAL.md](docs/FOURIER_MANUAL.md).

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

Ripple is a 26 HP polyphonic formant oscillator.

**Credit:** Ripple is inspired by the XAOC Devices [Sofia](https://xaocdevices.com/main/sofia/), a hardware formant oscillator. The design follows the published Sofia manual. Ripple is not a copy: the code and the control curves are new, so the sound is similar but not the same. Ripple is not connected with or endorsed by XAOC Devices.

**Another VCV Rack module inspired by Sofia:** [Venom Sofia's Daughter](https://library.vcvrack.com/VenomOscillations/SofiasDaughter) by David Benham (a commercial module in the Venom Oscillations plugin). Ripple is a separate design and does not use its code.

The `V/OCT` input sets the number of voices (1 to 16). All six outputs carry one channel per voice. Mono modulation controls every voice. Polyphonic modulation controls each voice separately. The displays show voice 1.

The full manual is in [docs/RIPPLE_MANUAL.md](docs/RIPPLE_MANUAL.md).

![Ripple panel](docs/Ripple.png)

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

The Makefile uses the Rack SDK at `~/VCV/Rack-SDK`. To use an SDK in a different folder, give its path: `make RACK_DIR=/path/to/Rack-SDK`.

```
make            # build
make install    # build and install into Rack (restart Rack afterward)
make test       # tests of the engines (no Rack code)
make test-rack  # tests of the Rack modules
```
