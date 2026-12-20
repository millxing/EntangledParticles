<h1 align="center">Entangled Particles</h1>

<p align="center">
  <b>21 modules for VCV Rack 2</b><br>
  Generative melody, song arrangement, modulation, pitch, synthesis, effects, and hardware control. Polyphonic almost everywhere.
</p>

<p align="center">
  <a href="https://github.com/millxing/EntangledParticles/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/millxing/EntangledParticles?label=release&color=3fa46a"></a>
  <img alt="For VCV Rack 2" src="https://img.shields.io/badge/VCV%20Rack-2-2b2b2b">
  <img alt="macOS, Windows, Linux" src="https://img.shields.io/badge/macOS%20%C2%B7%20Windows%20%C2%B7%20Linux-2b2b2b">
  <a href="LICENSE"><img alt="MIT license" src="https://img.shields.io/badge/license-MIT-2b2b2b"></a>
</p>

<p align="center">
  <a href="#install"><b>Install</b></a> ·
  <a href="#the-modules"><b>Modules</b></a> ·
  <a href="#common-features"><b>Common features</b></a> ·
  <a href="#build"><b>Build</b></a> ·
  <a href="#versions"><b>Versions</b></a>
</p>

<p align="center"><img src="docs/screenshots/EntangledParticles.png" alt="All Entangled Particles modules" width="100%"></p>

<p align="center"><sub>All 21 modules in the default Dark theme. Author: Spunoza · License: MIT</sub></p>

Entangled Particles is a free, open-source collection of 21 modules. It is not another set of the usual oscillators, filters and LFOs. Most of the modules start from one unusual idea and follow it all the way through:

- **Melodies that remember where they have been.** [Hosking](#hosking) writes four tracks of melody with a long-memory statistical process, so a line wanders and comes back the way a tune does. All four tracks can grow from one theme, which gives you a lead, a bass and two more variations that belong together. The same settings always give the same melody.
- **A whole song in a text file.** [Songz](#songz) plays an arrangement from a file you can read: sections, drums with velocity, chords, ramps and one-time events on 48 outputs. It can build the melodic parts of the song from a single theme.
- **Sounds you draw.** Draw one cycle of a waveform in [SplineLab](#splinelab), then drag each node to where you want it to go and let four knobs or CVs move the wave. Draw the spectrum of a bell in [Onde Spectrale](#onde-spectrale). Sweep four formants through the vowels in [Onde Formantique](#onde-formantique).
- **Modulation with a shape of its own.** [Orbitz](#orbitz) makes random CV loops that close with no jump at the loop point. [Bounce](#bounce) drops a frictionless ball into a bowl and hands you its position as a voltage.
- **Polyphony almost everywhere.** 18 of the 21 modules work with polyphonic cables, most of them with up to 16 channels: voices, envelopes, effects, quantizers and modulation sources. You can build a complete polyphonic voice with one cable between each pair of modules. See [Polyphony](#polyphony).
- **Hardware you set up from the patch.** [Spin](#spin) makes a MIDI Fighter Twister part of the patch. Right-click a knob to change its range, push action, ring and color, and the hardware follows.
- **Open to AI agents.** Every right-click menu setting of every module is available to [RackMCP](#rackmcp-menu-controls), so an agent can set up the modules as completely as you can by hand.

## Contents

| Section | Go to |
|---|---|
| **Start** | [Install](#install) · [The modules](#the-modules) · [Common features](#common-features) |
| **Melody** | [Hosking](#hosking) · [Hosking CV](#hosking-cv) · [Hosking MIDI](#hosking-midi) · [Hosking Snap](#hosking-snap) |
| **Arrangement** | [Songz](#songz) ([manual](docs/SONGZ.md)) |
| **Modulation** | [Impulse](#impulse) · [Orbitz](#orbitz) · [Bounce](#bounce) · [Bounce View](#bounce-view) |
| **Pitch** | [Quantizz](#quantizz) · [Quantizz Convert](#quantizz-convert) |
| **Sound** | [SplineLab](#splinelab) ([guide](docs/SPLINELAB2.md)) · [Spool](#spool) · [Onde Spectrale](#onde-spectrale) ([manual](docs/ONDE_SPECTRALE_MANUAL.md)) · [Onde Formantique](#onde-formantique) ([manual](docs/ONDE_FORMANTIQUE_MANUAL.md)) · [Growl](#growl) · [Haas](#haas) · [Squish](#squish) |
| **Tools** | [Nob](#nob) · [Loupe](#loupe) |
| **Control** | [Spin](#spin) |
| **Project** | [Build](#build) · [Versions](#versions) |

## Install

1. Go to the [latest release](https://github.com/millxing/EntangledParticles/releases/latest) and download the file for your computer:

   | Computer | File | Folder in step 2 |
   |---|---|---|
   | Mac with Apple Silicon | `EntangledParticles-2.0.99-mac-arm64.vcvplugin` | `plugins-mac-arm64` |
   | Mac with Intel | `EntangledParticles-2.0.99-mac-x64.vcvplugin` | `plugins-mac-x64` |
   | Windows | `EntangledParticles-2.0.99-win-x64.vcvplugin` | `plugins-win-x64` |
   | Linux | `EntangledParticles-2.0.99-lin-x64.vcvplugin` | `plugins-lin-x64` |

2. In Rack, choose `Help` → `Open user folder`, then open the folder named in the table.
3. Drop the downloaded file into that folder.
4. Restart Rack. Rack unpacks the file, and the modules show up in the module browser under the brand **Entangled Particles**.

To update, repeat the same steps with the new file.

The files for Intel Macs, Windows and Linux come from an automatic build and have not been tested on those computers yet. If one doesn't work for you, please [open an issue](https://github.com/millxing/EntangledParticles/issues). You can also build the plugin from the source code (see [Build](#build)).

Entangled Particles is not in the VCV Library.

## The modules

| Module | Width | What it does | Polyphony |
|---|---|---|---|
| **Melody** | | | |
| [Hosking](#hosking) | 28&nbsp;HP | Four-track melody generator. A long-memory statistical process (ARFIMA) writes the pitches, and the four tracks can be variations of one theme: a lead, a bass and counter-lines that fit together. | Mono, or up to 8 channels for each track |
| [Hosking CV](#hosking-cv) | 6&nbsp;HP | Expander. Puts the ten values of a Hosking track under voltage control, so the melody itself can be modulated. A polyphonic cable reaches all four tracks. | Channel N goes to track N |
| [Hosking MIDI](#hosking-midi) | 20&nbsp;HP | Expander. A piano roll that shows the notes of all four Hosking tracks as they play. | – |
| [Hosking Snap](#hosking-snap) | 8&nbsp;HP | Expander. Catches the current state of all four Hosking tracks in eight slots and plays the slots back, so a generative patch can have a verse and a chorus. | – |
| **Arrangement** | | | |
| [Songz](#songz) | 40&nbsp;HP | Plays the arrangement of a whole song from a text file: sections, drums with velocity, written notes, ramps, gates and one-time events on 48 outputs. Loops a section, mutes and solos each lane, and shows the notes of the lanes. Runs from a clock module or from its own clock, where each section can have its own tempo. Builds the melodic parts from one theme: forms of the theme, chords, bass and counter-melody. The theme can come from a MIDI file. Saves a picture and MIDI files of the song. Selects the slots of Hosking Snap. Made for AI agents that use [RackMCP](#rackmcp-menu-controls). | Note lanes: up to 16 channels |
| **Modulation** | | | |
| [Impulse](#impulse) | 8&nbsp;HP | Attack-decay envelope with a VCA built in. One module turns an oscillator into a plucked voice. | Up to 16 voices |
| [Orbitz](#orbitz) | 12&nbsp;HP | Random CV loops that close without a jump: the voltage and the slope match at the loop point. A seed brings any loop back. | Up to 16 channels |
| [Bounce](#bounce) | 6&nbsp;HP | A ball bounces in a bowl, with no friction, for ever. Its position is your voltage. | Up to 16 balls |
| [Bounce View](#bounce-view) | 6&nbsp;HP | Expander. Shows the ball, and adds its height and a trigger at each bounce. | Same as Bounce |
| **Pitch** | | | |
| [Quantizz](#quantizz) | 8&nbsp;HP | Quantizer with 35 scales and a custom scale that you click on a keyboard. Transposes in scale degrees, so a transposed line stays in the key. | Up to 16 channels |
| [Quantizz Convert](#quantizz-convert) | 8&nbsp;HP | Expander. Moves notes from one scale to a different scale, degree for degree: play a major melody in minor. | Same as Quantizz |
| **Sound** | | | |
| [SplineLab](#splinelab) | 16&nbsp;HP | An oscillator you draw. Sketch one cycle with 2 to 16 nodes, give each node a destination, and move the nodes with four modulation controls or CV inputs. Hard sync, FM and a VCA input. | Up to 16 voices |
| [Spool](#spool) | 12&nbsp;HP | Sampler for WAV and AIFF files. Browses folders, shows the waveform, and plays mono or stereo files with pitch, trim, reverse, loop and velocity. | Up to 16 voices |
| [Onde Spectrale](#onde-spectrale) | 28&nbsp;HP | Additive voice for bells, struck tones and sustained chords, with partial decay, a spectrum you draw and three spacing models. | Up to 16 notes, each with up to 5 unison voices |
| [Onde Formantique](#onde-formantique) | 48&nbsp;HP | Four formants with a vowel sweep, burst masks and external waves. A voice that can sing a vowel pad or talk like a bass. | Up to 16 voices |
| [Growl](#growl) | 8&nbsp;HP | Distortion. One waveshaper with twelve curves, a tone tilt and a dry/wet mix. | Up to 16 voices |
| [Haas](#haas) | 4&nbsp;HP | Haas effect. A mono input becomes a wide stereo pair: R is L after a delay of 0 to 50 ms. A polyphonic CV turns it into a wide chorus that stays in the center. | Up to 16 voices |
| [Squish](#squish) | 8&nbsp;HP | Compressor with a sidechain input and a dry/wet mix. Each channel has its own detector, and you choose which channels are linked. | Up to 16 channels |
| **Tools** | | | |
| [Nob](#nob) | 6&nbsp;HP | One large knob that gives a constant voltage, in four ranges. | Mono, or 2 to 16 channels (right-click menu) |
| [Loupe](#loupe) | 3&nbsp;HP | A magnifying glass. Shows the module below the mouse pointer at a larger size, without a change to the zoom of the rack. | – |
| **Control** | | | |
| [Spin](#spin) | 28&nbsp;HP | Controller for the MIDI Fighter Twister that you set up from the panel. Set the range, push action, ring style and color of one knob, one row, one column or all 16 knobs. A CV output and a gate output for each knob. | 16-channel CV and gate outputs |

## Common features

The modules share one look and one set of habits. Learn them on one panel and you know them on all 21.

### Polyphony

Polyphony is not an extra on a few modules here. It runs through the whole collection: 18 of the 21 modules work with polyphonic cables, most of them with up to 16 channels. The three exceptions carry no signal of their own: Hosking MIDI is a display, Hosking Snap stores and recalls slots, and Loupe is a magnifying glass. Every module that makes or processes a signal is polyphonic.

The rule is the same nearly everywhere. A polyphonic cable gives channel 1 to voice 1, channel 2 to voice 2, and so on. A mono cable goes to all voices. So one mono LFO can move every voice together, and one polyphonic CV can give every voice its own value. The section of each module has the details.

That makes a full polyphonic patch short. For example: a MIDI keyboard into [SplineLab](#splinelab), into [Impulse](#impulse), into [Growl](#growl), into [Haas](#haas), into a mixer. That is a 16-voice synth with an envelope, distortion and stereo width for each voice, and the audio runs through one cable from each module to the next.

| Where | What polyphony gives you |
|---|---|
| **Melody** | Each [Hosking](#hosking) track can spread its notes over up to 8 channels, so a long release rings on while the next note plays. Or put all four tracks on one polyphonic cable and play them with one voice module. [Hosking CV](#hosking-cv) gives channel N of a polyphonic CV to track N, so one cable modulates all four melodies, each by its own amount. [Songz](#songz) writes chords of up to 16 notes on a note lane. |
| **Voices** | [SplineLab](#splinelab), [Spool](#spool) and [Onde Formantique](#onde-formantique) play up to 16 voices. [Onde Spectrale](#onde-spectrale) plays up to 16 notes, each with up to 5 unison voices. |
| **Envelopes** | [Impulse](#impulse) gives each voice its own envelope, its own VCA and its own velocity. It can also sum the voices to one mono output. |
| **Modulation for each voice** | The CV inputs of Impulse and [Growl](#growl) take a separate value for each voice from a polyphonic cable. |
| **Modulation sources** | One [Orbitz](#orbitz) gives up to 16 different random loops that share one timing. One [Bounce](#bounce) holds up to 16 balls, each on its own path. [Nob](#nob) sends its voltage on 2 to 16 channels. |
| **Pitch** | [Quantizz](#quantizz) and [Quantizz Convert](#quantizz-convert) quantize whole chords. A polyphonic CV at Quantizz transposes each voice by its own amount. |
| **Effects** | [Growl](#growl) distorts each voice separately. [Squish](#squish) has a detector for each channel and lets you link them as stereo pairs or all together. [Haas](#haas) turns one mono signal and a polyphonic CV into a wide chorus. |
| **Control** | [Spin](#spin) puts its 16 knobs on one `POLY CV` cable and its 16 gates on one `POLY GT` cable. Connect `POLY CV` to `BANDS` on Onde Spectrale and you have 16 physical drawbars. |

### RackMCP menu controls

RackMCP is a Model Context Protocol bridge that lets AI agents build and control VCV Rack patches. A lot of what makes these modules flexible lives in their right-click menus, where an agent normally cannot reach. Here it can: every custom menu setting on every Entangled Particles module is a parameter with the prefix `Menu: ` or `Action: `. The [menu control guide](docs/MCP_MENUS.md) has a Hosking example, the value lists, and instructions for commands and Undo.

### Factory presets

Hosking, Onde Spectrale and Onde Formantique come with factory presets, which are the quickest way to hear what each one can do: 20 melody settings for Hosking, 7 sounds for Onde Spectrale and 8 sounds for Onde Formantique. Right-click the module and choose **Preset**.

A factory preset changes only the sound. The panel theme, the display color and the spectrum view stay as you set them. A preset that you save yourself with **Preset → Save as** does include these three settings.

### Panel theme and display color

Right-click the panel of any module and choose **Panel theme → Dark** or **Light**. New modules start in **Dark**: a charcoal panel with off-white labels, a thin grey border around each dark LCD, and a solid grey outer ring on the jacks. Rack saves the theme for each module. Older patches that have no saved theme open in **Light**, so they look the way you left them.

<p align="center"><img src="docs/screenshots/PanelThemes.png" alt="Squish in Dark and Light with the same green display" height="320"><br><em>Squish in Dark (left) and Light (right), with the same display color.</em></p>

Choose **Display color** to change the color of the text, curve or animation on the screen: **Green** (default), **Amber**, **Cyan**, **Magenta**, **White** or **Red**. Rack saves this choice for each module, independently of its panel theme, so you can color-code the modules in a patch.

Hosking, Hosking CV, Hosking MIDI and Hosking Snap use fixed colors for the four tracks. The other 17 modules have the **Display color** menu. Some indicators keep their own colors. Spin, for example, shows the color that you set for each knob. [See the modules with Cyan selected wherever available.](docs/screenshots/DarkPanels.png)

| Feature | Description |
|---|---|
| **Output plates** | Every output jack sits on a grey plate, and input jacks do not. In a crowded patch you can tell at once where the signals come out. |
| **Modulation marks** | On Hosking, SplineLab, Impulse, Onde Spectrale, Onde Formantique, Growl and Haas, a CV can change a knob. When it does, a ring shows the full travel of the knob. A blue arc runs from the knob setting to the value in use, and a blue dot marks that value. The knob itself does not move, so you always see both your setting and what the CV is doing to it. |
| **CV depth knobs** | A small knob beside or above a CV input sets how much the voltage changes the value. It has the same polarity as the knob that it controls: 0 to 100 % for a knob that starts at one end, −100 % to +100 % for a knob with 0 in the center (below 0 %, the CV moves the knob in the opposite direction). Each one is at 0 % (no effect) in a new module, so turn it up after you connect a cable. These knobs are on Haas, Onde Spectrale and Onde Formantique. On the other modules, a CV adds to its knob at full depth. |
| **Text switches** | A small display with a word and position marks is a switch. Click it to go to the next setting. The marks below the word show how many settings there are. |
| **Expanders** | An expander needs no cable. Put it directly to the right of its main module. Hosking CV, Hosking MIDI and Hosking Snap go to the right of Hosking. Bounce View goes to the right of Bounce. Quantizz Convert goes to the right of Quantizz. |
| **Screws** | Look closely at the screws. The mark on each one is half of a "spin pair": the two screws on a diagonal always point in opposite directions, because they are entangled. Each time a panel is made, the pairs get a new random angle. |
| **Knobs** | The standard Rack actions all work. Right-click a knob to type a value. Double-click a knob to reset it. Hold Cmd (Ctrl on Windows and Linux) while you turn a knob for fine adjustment. |
| **Patches** | Each module saves its right-click menu settings with the patch. |

---

## Hosking

<p align="center"><img src="docs/screenshots/Hosking.png" alt="Hosking panel" height="420"></p>

<p align="center"><b>Four tracks of melody, grown from one theme</b><br><sub>28 HP · Sequencer · Mono, or up to 8 channels for each track</sub></p>

Hosking is a four-track melody sequencer (28 HP) that writes its own notes. A random sequencer rolls a new die for every step, so its lines have no direction. Hosking uses a statistical process with memory, ARFIMA(1, d, 0), and gives you a knob for each part of that memory. `DIFF` sets the long-range shape: whether a line drifts away from its first note or keeps returning to it. `AR` sets the short-range shape: smooth motion from note to note, or a zigzag. You are not picking notes. You are setting the character of a melody.

All four tracks start from the same theme, so each track can be a variation of the others. Tracks with the same `SEED` use the same random draws, which means a lead, a bass and two more lines can have related contours and the same rhythm, and still each go their own way. The `VAR` knob lets a track leave the theme a little or a lot.

The same settings always give the same melody. Nothing is lost when you close the patch, and a seed you liked last week still plays the same tune.

Hosking is polyphonic in two ways. Each track can spread its notes over up to 8 channels, so long releases ring on under the next note. Or you can put all four tracks on one polyphonic cable and play them with a single voice module.

### Basic use

1. Connect a clock to `CLK`. Each clock pulse moves every track one step (see `TEMPO`).
2. Connect `V1` and `G1` to a voice. `V1` to `V4` are the pitch outputs (V/oct), and `G1` to `G4` are the gate outputs (+10 V).
3. Send a pulse to `RST` when you want a fresh start: the next clock plays step 1 on each track.

### Display and knobs

The display shows the values of all four tracks side by side. Click a track column (the number or the values) to select that track. The ten knobs then show and change the values of the selected track. The knobs are in the same order as the rows of the display, from top to bottom.

- Each track has its own color: track 1 is green, track 2 is amber, track 3 is cyan, and track 4 is magenta. The pointers of the knobs take the color of the selected track, so you always know which track you are editing.
- A dot beside a track number shows that the gate of that track is high.
- **Click the `M` beside a track number to mute the track.** The `M` gets a red box, and the track turns grey and gives no gates. The track keeps counting steps, so it is in the correct place when you click the `M` again. You can map a mute to MIDI, and Rack saves it with the patch.
- **Click the word `TRACK` to change all four tracks at the same time** (see "ALL mode" below).
- The values of the selected track are bright, and the values of the other tracks are dim. In ALL mode, the values of all four tracks are bright.
- A white value is a value that a Hosking CV expander is changing (see below).
- Violet values belong to a slot that a Hosking Snap expander is playing (see [Hosking Snap](#hosking-snap)). The knobs do not change these values.

Hosking starts in F minor (Aeolian). All four tracks start with `DENS` at 0.70.

| Knob | Range | Function |
|---|---|---|
| `SEED` | 0 to 10000 | Selects the theme. Tracks with the same seed use the same random draws. |
| `STEPS` | 1 to 64 | Length of the loop. |
| `DENS` | 0 to 1 | Density: the probability of a gate on each step. A higher density keeps the gates of a lower density and adds more, so a rhythm fills in without losing its shape. |
| `DIFF` | -1 to 1 | Difference (d): the long-range shape. Positive values drift away from the first note. Negative values return to it. 0 is white noise. 1 is a random walk. |
| `AR` | -0.9 to 0.9 | The short-range shape. Positive values make smooth motion from note to note. Negative values make zigzag motion. |
| `DISP` | 0 to 1 | Dispersion: the pitch range. At 1, the limit is two octaves above and below the first note. At 0, the track plays one note. |
| `TEMPO` | x1/4 to x4 | Speed of the track in relation to the clock. |
| `TRANS` | -7 to 7 | Transpose, in scale degrees. |
| `SHIFT` | -8 to 8 | Moves the start point of the loop, in steps. |
| `VAR` | 0 to 1 | Variation: how often a step uses a random draw of its own and not the draw of the theme. The probability is the knob value squared (see the table below). |

To set an exact value, right-click a knob and type it. Hold Cmd while you turn a knob for fine adjustment.

### ALL mode

Click the word `TRACK` at the top left of the display. The word changes to `ALL`, and all four tracks get a highlight. Click `ALL` to go back.

In ALL mode, turning a knob makes the same change on all four tracks, and the tracks keep their differences. For example, with `TRANS` at 0, +2, +4, and -7, a turn of one step up gives +1, +3, +5, and -6. It is the quick way to move a whole arrangement at once.

- The knobs show the selected track. The display shows the values of all four tracks.
- Tracks that share a value keep sharing it. So you can give all four tracks a new `SEED` with one knob.
- A track stops at the end of the knob range while the other tracks continue. When you turn the knob back, that track starts to move again at the correct point, so the differences come back.
- A typed value and a double-click (reset) also move the other tracks by the same quantity. They do not put all four tracks on the same value. To do that, use the menu item **Copy track N to**.
- One Rack undo restores all four tracks.
- Mutes, randomize, and the Hosking CV expander do not use ALL mode.
- Rack saves the mode with the patch.

### How to make variations

This is where Hosking earns its four tracks. Keep the same `SEED` on two tracks, then use one of these methods:

- **Change a shape control.** Give the second track a different `DIFF`, `AR`, or `DISP`. The two tracks use the same random draws, so their contours stay related.
- **Increase `VAR`.** At 0, the track is the same as the theme. With a small value, the track starts out the same as the theme and then takes a different turn. At 1, the track has no relation to the theme, but it still starts on the same note. Each track has its own variation. A higher value keeps the changed steps of a lower value and adds more.

  One new draw also moves the notes after it, so the knob has a curve that gives you fine control at low values:

  | `VAR` | Steps with a new draw | Notes that change (default settings, 16 steps) |
  |---|---|---|
  | 0.10 | 1% | 4% |
  | 0.25 | 6% | 24% |
  | 0.50 | 25% | 60% |
  | 0.75 | 56% | 80% |
  | 1.00 | 100% | 90% |

  The last column is larger with a longer loop or a higher `DIFF`, and smaller with a lower `DISP`. It stops at 90% because two melodies with no relation still land on the same note on approximately 1 step in 10.
- **Change the rhythm.** `VAR` changes pitches only. Use `DENS`, `STEPS`, `SHIFT`, and `TEMPO` for rhythm.

To start a variation from an existing track, use the menu item **Copy track N to**.

### Tracks stay in sync

You can change anything while the patch plays and the tracks will not fall out of step. Hosking does not count steps one at a time. It calculates the step of each track from the number of clocks since the last reset. So two tracks with the same `TEMPO` and `STEPS` are always on the same step, whatever you changed before.

A change of `TEMPO` or `STEPS` moves the track to the step where it would be if it had always had that setting.

### Right-click menu

- **Root note** and **Scale** apply to all four tracks. The defaults are **F** and **Minor / Aeolian**.
- **Poly channels**: mono to 8 channels, set for each track. Select **Track 1** to **Track 4**, or **All tracks** to set the four tracks together.
  - **Mono**: a new note replaces the previous note. Use this for a mono voice.
  - **2 channels** to **8 channels**: each new note goes to the next channel, and earlier notes continue on their own channels. Use this for a polyphonic voice.
  - Example: track 1 is **Mono** for a mono bass voice, and track 2 is **4 channels** for a polyphonic pad.
- **Outputs**:
  - **One track for each jack** (default): `V1` to `V4` and `G1` to `G4` each carry one track.
  - **All tracks on V1 and G1**: `V1` and `G1` carry all four tracks on one polyphonic cable. Channel 1 is track 1, channel 2 is track 2, and so on. Connect the two cables to a polyphonic voice to play all four tracks. The labels of the two jacks change to `V1-4` and `G1-4`.
    - There are always four channels. A muted track, or a track with density 0, keeps its channel with the gate low.
    - `V2` to `V4` and `G2` to `G4` continue to carry one track each.
    - Each track is mono in this mode. **Poly channels** is grey in the menu and shows `1 for each track`. Your setting comes back when you select **One track for each jack**.
- **Knobs change all tracks**: the same as a click on the word `TRACK` (ALL mode).
- **Copy track N to**: copies the ten values of the selected track to a different track, or to all other tracks. Rack undo restores the old values.

### Notes on the generator

- `DISP` sets the range, and `DIFF` and `AR` set the shape. The module scales the series by its expected size, which it calculates from `DIFF`, `AR`, and `STEPS` only. So a change of `DIFF` or `AR` does not change the range: you can reshape a melody without it suddenly getting wider or narrower.
- Because `STEPS` is part of that calculation, a change of `STEPS` can move some notes. This happens mainly when `DIFF` is more than 0.5.
- The typical size of the melody is 40% of the dispersion limit. Approximately 1% to 3% of the notes hit the limit.

### Patch ideas

#### Theme and three variations

1. Click the track 1 column on the display. Track 1 has the default values.
2. Right-click the module. Select **Copy track 1 to**, then **All other tracks**.
3. Click the track 2 column. Set `VAR` to 0.25.
4. Set `VAR` to 0.50 on track 3. Set `VAR` to 0.75 on track 4.
5. Connect `V1` to `V4` and `G1` to `G4` to four voices.
6. Or select **Outputs**, then **All tracks on V1 and G1**, and connect the two cables to one polyphonic voice.

All four tracks start on the same note and play the same rhythm. Only the pitches change. Track 4 strays furthest from the theme.

#### Bass and lead that belong together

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

A gate lasts half a step, so a long release can overlap the next note and get cut off. Polyphonic channels prevent this cut.

1. Select **Poly channels**, then **Track 1**, then **2 channels**.
2. Connect `V1` to a polyphonic oscillator.
3. Connect `G1` to a polyphonic envelope. Set a long release.
4. Send the output of the VCA to a module that sums the channels into one cable.

Each new note goes to the next channel, and the tail of the note before it rings on in its own channel.

#### Loops that drift apart and meet again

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
| A track gives no gates. | Check that the track is unmuted and that `DENS` is above 0. |
| A track gives no gates and its values are grey. | The track is muted. The `M` has a red box. Click the `M` again. |
| Nothing plays. | `CLK` has no clock. A clock pulse must go above 2 V. Hosking also plays nothing until the first clock after a reset. |
| A turn of a knob changes all four tracks. | ALL mode is on. The display shows `ALL`. Click `ALL`, or turn off **Knobs change all tracks**. |
| The knobs do not change the track that I hear. | The knobs change the selected track only. Click the column of the track that you want. |
| A value on the display is white and does not agree with the knob. | A Hosking CV expander is changing this value. The display shows the value in use (knob plus voltage). |
| The values of a track are violet, and the knobs have no effect. | A Hosking Snap expander is playing a slot on this track. Set `PLAY` on the expander to `LIVE`, or turn off the `TRACKS` button of this track on the expander. |
| The root note or the scale in the menu is not the one that I hear. | A Hosking Snap slot is supplying the root note and the scale. The menu shows a line with the values in use. |
| My mono voice plays only track 1 from `V1`. | **All tracks on V1 and G1** is on. `V1` has four channels, and a mono voice reads channel 1. Use a polyphonic voice, or select **One track for each jack**. |
| **Poly channels** is grey in the menu. | **All tracks on V1 and G1** is on. Each track is mono in this mode. Select **One track for each jack** to use polyphonic channels. |
| The notes are too low or too high. | The root note is at octave 3 (-1 V, with C4 at 0 V). Hosking has no octave setting. Use the octave control of the oscillator, or use `TRANS`. |
| The notes end too early. | A gate lasts half a step, and you cannot change that. Use a slower clock, or set `TEMPO` to x1/2 on the track. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Hosking CV

<p align="center"><img src="docs/screenshots/HoskingCV.png" alt="Hosking CV panel" height="420"></p>

<p align="center"><b>Modulate the melody itself</b><br><sub>6 HP · Expander for Hosking · Polyphonic cable: channel N goes to track N</sub></p>

Hosking CV (panel name: `hosking cv`) is an expander for Hosking (6 HP). It puts the ten values of one track under voltage control. That means an LFO can open and close the pitch range, an envelope can pull a melody away from its theme and bring it back, and a ramp can build a rhythm up from silence. You are modulating the rules that write the notes, not the notes.

A mono cable changes the track that you select. A polyphonic cable changes all four tracks at once: channel 1 goes to track 1, channel 2 to track 2, and so on. One cable from a polyphonic modulation source then moves four melodies, each by its own amount.

### Basic use

1. Put Hosking CV directly to the right of Hosking. The display of the expander shows `NO HOSKING` if it does not find a Hosking.
2. Set the `TRACK` knob to the track that you want to change. The display and the knob pointer take the color of that track.
3. Connect voltages to the inputs. Each input has the name of the knob that it changes.

### How a voltage changes a value

- The voltage adds to the knob value. It does not replace the knob value, and the knob does not move.
- 10 V moves a value through its full range. So with a knob fully left, 10 V gives the same result as the knob fully right. 5 V moves a value through half of its range.
- A negative voltage moves a value down.
- The result stops at the ends of the knob range.
- An input with no cable has no effect.

### What you see on Hosking

Hosking shows you what each voltage is doing, in two places:

- **On the knob:** a ring shows the full travel. A blue arc runs from the knob setting to the value in use, and a blue dot marks the value in use.
- **On the display:** the value in use is shown in white.

The knob marks show only for the track that is selected on Hosking.

### More than one track

There are two ways to modulate more than one track at the same time.

**With a polyphonic cable.** Connect a polyphonic cable to an input, and channel N goes to track N: channel 1 changes track 1, channel 2 changes track 2, and so on up to track 4. Channels above 4 have no effect, and a cable with two channels changes only tracks 1 and 2. The `TRACK` knob does not matter for this input. Below the jack, one small dot in the color of each track shows which tracks the cable changes.

Each input decides for itself. A mono cable on the next input still goes to the track on the `TRACK` knob, so you can mix the two on one expander.

**With more than one expander.** Put more than one Hosking CV in a row to the right of Hosking, and set each one to its own track. If two voltages go to the same value of the same track, from two expanders or from a mono and a polyphonic cable, they add.

Hosking reads up to eight expanders in a row. Hosking CV, Hosking MIDI, and Hosking Snap modules can sit in the same row, in any order.

### Right-click menu

- **Polyphonic cables**: how an input uses a polyphonic cable.
  - **Channel N to track N** (default for a new module): as described above.
  - **Channel 1 only (track of the knob)**: only channel 1 of a cable is used, and it goes to the track on the `TRACK` knob. This is how Hosking CV worked before this setting, and a patch that was saved before the setting opens with it, so an older patch plays as it did.
- **Panel theme**: Dark or Light. See [Panel theme and display color](#panel-theme-and-display-color).

### Patch ideas

#### Four melodies that drift, each on its own path

1. Put Hosking CV to the right of Hosking.
2. Right-click [Orbitz](#orbitz) and set **Polyphony** to 4. Each channel is a different random loop, and all four share one timing.
3. Connect `CV` of Orbitz to `DIFF` on Hosking CV. Four dots appear below the jack.
4. Set `LENGTH` on Orbitz so that one loop lasts a few bars. With a clock at `CLK`, `LENGTH` counts clock pulses.

Each track now gets its own slow movement of `DIFF`, so the four melodies change shape independently and still come back together when the loops come around. One cable does the work of four expanders. A [Bounce](#bounce) with four balls or the `POLY CV` output of [Spin](#spin) works the same way.

#### Pitch range that opens and closes

1. Put Hosking CV to the right of Hosking. Set `TRACK` to the track that you want to change.
2. Connect a slow LFO (0.05 to 0.2 Hz, -5 V to +5 V) to `DISP`.
3. Set `DISP` on Hosking to 0.50.

The pitch range moves between 0 and 1 in each LFO cycle. At the lowest point, the track plays one note. At the highest point, the limit is two octaves above and below the first note.

#### Melody that leaves the theme and comes back

1. Set `TRACK` on the expander to the track that you want to change.
2. Set `VAR` on Hosking to 0.
3. Connect an envelope or a slow positive LFO (0 to 10 V) to `VAR`.

At 0 V, the track plays the theme. As the voltage rises, more steps change. A higher level keeps the changes of a lower level and adds more. The melody moves away from the theme and then comes back to it.

#### Rhythm that builds up from silence

1. Set `TRACK` to 2.
2. Set `DENS` to 0 on track 2.
3. Connect a ramp or a slow envelope (0 to 10 V) to `DENS`.
4. Connect `V2` and `G2` to a voice.

Track 2 is silent at 0 V. More gates come in as the voltage rises. Each higher density keeps the gates of a lower density, so the rhythm grows without changing what was already there.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The display shows `NO HOSKING`. | Hosking is not to the left. Only Hosking expanders can be between them. Hosking reads up to eight modules in a row. |
| An input has no effect, and the values of the track are violet on Hosking. | A Hosking Snap slot is playing on this track. A slot replaces the knobs and the voltages. |
| An input has no effect. | `TRACK` selects a different track from the one that you hear. Or the value is at the end of its range already. Select the correct track. |
| I do not see the blue arc on a knob. | The marks show only for the track that is selected on Hosking. Click that track on Hosking. |
| A polyphonic cable changes only one track. | **Polyphonic cables** is set to **Channel 1 only (track of the knob)** in the right-click menu. A patch from before this setting opens that way. Select **Channel N to track N**. |
| A cable changes tracks that I did not select. | The cable is polyphonic, so channel N goes to track N and the `TRACK` knob has no effect on that input. The dots below the jack show the tracks. Use a mono cable, or select **Channel 1 only (track of the knob)** in the right-click menu. |
| The melody changes at random. | A noisy or moving voltage is on an input. Each change of a value makes a new sequence. A small voltage on `SEED` makes a large change, because 10 V is 10000. |
| Fast modulation sounds stepped. | Hosking reads the inputs 1500 times each second at 48 kHz. Use slow signals, not audio-rate signals. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Hosking MIDI

<p align="center"><img src="docs/screenshots/HoskingMidi.png" alt="Hosking MIDI panel" height="420"></p>

<p align="center"><b>See what Hosking is playing</b><br><sub>20 HP · Expander for Hosking</sub></p>

Hosking MIDI (panel name: `hosking midi`) is an expander for Hosking (20 HP). It draws the notes of all four tracks on a piano roll, so you can see how a variation differs from its theme and which notes sound together, not only hear it. It has no jacks and no knobs, and it does not send MIDI data. It only shows. There are two views: steps and time.

### Basic use

Put Hosking MIDI to the right of Hosking (other Hosking expanders can sit between them). The display shows `NO HOSKING` if it does not find a Hosking.

### What the piano roll shows

- **Pitch** goes from bottom to top. A horizontal line with a name (for example `C4`) marks each root note. The range adjusts to the notes of the tracks on the roll.
- **Each track has its color**: track 1 is green, track 2 is amber, track 3 is cyan, and track 4 is magenta.
- **Note length** is the gate length, which is half of a step. A note becomes brighter while it plays.
- If two tracks have the same note at the same place, each track is drawn 1 pixel lower than the track before, so you can see all of them.
- A track with density 0 has no notes, so it is not on the roll.

The roll calculates the notes from the settings, the same way Hosking does. Change a setting and the roll changes immediately, so you see the new melody before it has played through. While a Hosking Snap slot plays, the roll shows the notes of the slot.

### Steps view (default)

The horizontal axis is the step number, as in Fugue Machine.

- The pattern of each track does not move. Step 1 of each track is in the same column, so you can see where a variation is different from the theme.
- Each track has a playhead in its color. A playhead moves at the speed of its track (`TEMPO`) and goes back to the start at the end of its loop (`STEPS`).
- `SHIFT` moves the playhead. The pattern stays.
- The axis is as long as the largest `STEPS` of the tracks on the roll. A line in the color of the track marks the end of a shorter loop.

### Time view

The horizontal axis is time in clocks. Use this view to see which notes sound at the same time.

- One white line shows the position.
- A fast track has notes that are near together. A slow track has notes that are far apart.
- One page is as long as the longest loop of the tracks on the roll. For example, 16 steps at x1/2 is 32 clocks.

### Mouse

- **Click a track number** at the top right to hide or show that track on the roll. The number of a hidden track is grey. The track keeps playing.
- **Hold the mouse on a note** to see its track, step, and pitch, for example `Track 2, step 7, D#4`.

### Right-click menu

- **View**: **Steps (a playhead for each track)** or **Time (one playhead)**.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The display shows `NO HOSKING`. | Hosking is not to the left of this module. Only Hosking expanders can be between them. Hosking reads up to eight modules in a row. |
| A track is not on the roll. | The track has density 0, or you hid it. A hidden track has a grey number. Click the number to show the track. |
| There is no playhead or white line. | The clock has not started, or a reset pulse stopped it. The playhead shows on the next clock. |
| The notes of one track are dim. | The track is muted on Hosking. Click the `M` of that track on Hosking. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Hosking Snap

<p align="center"><img src="docs/screenshots/HoskingSnap.png" alt="Hosking Snap panel" height="420"></p>

<p align="center"><b>Eight slots that give Hosking a memory</b><br><sub>8 HP · Expander for Hosking</sub></p>

A generative patch has no memory. You turn a knob, a great melody appears, you turn it again, and it is gone. Hosking Snap (panel name: `hosking snap`) is an 8 HP expander for Hosking that fixes this. When you hear something you like, click `SAVE`, and Snap keeps the values in use of all four tracks in a slot. There are eight slots. You can play any slot back, and a voltage or a trigger can select the slot for you.

A slot holds the values that are playing at the moment of the save: the knob values plus the voltages of the Hosking CV expanders. Because the same values always give the same melody in Hosking, a slot is a complete four-track pattern, and it plays back exactly. That is what turns slots into song sections. Save a verse in one slot and a chorus in another, then step through them with a clock divider, a sequencer or a random voltage.

### Basic use

1. Put Hosking Snap to the right of Hosking. Other Hosking expanders can sit between them. If Snap can't find a Hosking, the display shows `NO HOSKING`.
2. Click a slot button (`1` to `8`) to select a slot.
3. When you hear something that you like, click `SAVE`. The display shows `SAVED`, and the number of the slot lights up.
4. Change the knobs of Hosking, select a different slot, and click `SAVE` again.
5. Click the `PLAY` switch. It changes from `LIVE` to `PLAY`, and Hosking plays the selected slot.
6. Click a different slot button to play that slot. Click `PLAY` again to go back to `LIVE`.

### LIVE and PLAY

| `PLAY` switch | What Hosking uses |
|---|---|
| `LIVE` | The knobs of Hosking and the voltages of the Hosking CV expanders. The `SLOT`, `NEXT`, and `RST` inputs have no effect. |
| `PLAY` | The values of the selected slot. The knobs and the voltages have no effect, and the knobs do not move. |

- When you go from `PLAY` to `LIVE`, the music doesn't jump: Hosking carries on from the slot. See [LIVE continues from the slot](#live-continues-from-the-slot).
- An empty slot plays nothing. If you select an empty slot while `PLAY` is on, Hosking is live.
- `LIVE` is the mode where you change the knobs and save. That is why the `SLOT`, `NEXT`, and `RST` inputs work only in `PLAY`: in `LIVE`, the selected slot changes only when you click a slot button. `NEXT` does not count pulses in `LIVE`, so when you go back to `PLAY`, the slot that you selected is the one that plays.
- In `PLAY` with a cable at `SLOT`, the voltage selects the slot that plays, and the slot buttons do not. The voltage only goes to slots with data. See [The SLOT voltage](#the-slot-voltage).
- The tracks stay in time when the slot changes, because each track works out its step from the clock count. You don't need a reset.
- A slot does not hold the mutes or the poly channels. They stay as they are on Hosking.
- If you bypass Hosking Snap, Hosking is live.

### LIVE continues from the slot

This is the feature that lets you treat a slot as a starting point. When a track goes from a slot to live, Hosking sets the knobs of that track to the values of the slot. The track keeps playing the same pattern as before, and you can take it somewhere new with the knobs. The old knob positions are lost, but Rack undo (Cmd+Z) brings them back.

It happens when you make the change by hand:

| You do this | Result |
|---|---|
| Set the `PLAY` switch to `LIVE` | The knobs of all tracks that the slot played go to the slot values. The root note and the scale of the slot go to the menu of Hosking. |
| Turn off a `TRACKS` button | The knobs of that track go to the slot values. |
| Select an empty slot while `PLAY` is on | The same as `LIVE`: Hosking continues from the slot that played. Change the knobs and click `SAVE` to put a variation in the empty slot. |

It does not happen in these conditions, and then Hosking goes back to the knob positions:

- The gate at the `PLAY` input makes the change.
- A voltage at `SLOT` goes to an empty slot.
- You bypass or remove Hosking Snap.
- The menu item **LIVE continues from the slot** is off.

With a Hosking CV voltage on a knob, Hosking sets the knob to the slot value minus the voltage. The value in use is then the slot value, and the voltage keeps changing it from there. If the knob can't travel far enough, it stops at the end of its range, and the value in use is different from the slot.

### What a slot holds

- The ten values of each of the four tracks (40 values). `SAVE` always saves all four tracks.
- The root note and the scale.

If you save while a slot is playing, the new slot gets the values that play at that moment: the slot values for the tracks that the slot plays, and the live values for the other tracks.

### Slot buttons and display

| You see | Meaning |
|---|---|
| A dim number | The slot is empty. |
| A bright number | The slot has data. |
| A green frame | The selected slot. `SAVE` writes to this slot. |
| A violet square | Hosking is playing this slot right now. |
| A frame that blinks | Hosking is waiting for the next clock pulse to change to this slot. The frame is violet if a voltage at `SLOT` selected the slot and it is not the selected slot. |

The display shows the number of the slot in use, with one of the words below. The slot in use is the selected slot. In `PLAY` with a cable at `SLOT`, it is the slot that the voltage selects.

| Word | Meaning |
|---|---|
| `EMPTY` | The slot has no data. |
| `SAVED` | A save was made. For a moment, the display shows the number of the slot that got the save. |
| `WAIT` | Hosking is waiting for the next clock pulse to make a change. |
| `PLAY` | Hosking plays the slot. |
| `NO HOSKING` | The module did not find a Hosking to the left. |
| `NOT IN USE` | A different Hosking Snap is nearer to Hosking. Hosking uses only the first one in a row. |

### TRACKS buttons

The four `TRACKS` buttons choose which tracks the slots play on. A bright button in the color of the track means that the slots play on that track. Click a button to make its track live: that track then follows its knobs and its voltages while the other tracks play the slot. If the slot was playing on that track, the knobs of the track first go to the slot values (see [LIVE continues from the slot](#live-continues-from-the-slot)).

For example, turn off buttons `3` and `4`. Now the slots change tracks 1 and 2, and you keep playing tracks 3 and 4 with the knobs.

The buttons only have an effect during playback. `SAVE` always saves all four tracks.

### What you see on Hosking

Hosking shows you which values come from a slot, so you always know what is playing:

- **On the display:** the values of a track that a slot plays are violet.
- **On the knobs:** a ring shows the full travel. A blue arc runs from the knob setting to the slot value, and a blue dot marks the slot value. The knob marks show only for the track that is selected on Hosking.
- **In the right-click menu:** if the slot gives the root note and the scale, a line below **Scale** shows the values in use.
- **On Hosking MIDI:** the piano roll shows the notes of the slot.

### Inputs

| Input | Function |
|---|---|
| `PLAY` (below the switch) | Gate. While a cable is connected, the gate replaces the switch: above 2 V is `PLAY`, and 0 V is `LIVE`. The switch shows the condition of the gate. |
| `SAVE` (below the button) | Trigger. Does the same as the `SAVE` button. |
| `SLOT` | Voltage that selects the slot that plays. The range 0 V to 10 V is divided equally between the slots that have data. Only in `PLAY`. See [The SLOT voltage](#the-slot-voltage). |
| `NEXT` | Trigger. Selects the next slot that has data. After the last one, it goes back to the first. Only in `PLAY`. |
| `RST` | Trigger. Selects the first slot that has data. Only in `PLAY`. |

A trigger must go above 2 V. If `RST` and `NEXT` get a pulse at the same time, the result is the first slot.

In `LIVE`, the `SLOT`, `NEXT`, and `RST` inputs have no effect. The `SAVE` and `PLAY` inputs always work.

### The SLOT voltage

In `PLAY`, while a cable is connected to `SLOT`, the voltage selects the slot that plays. In `LIVE`, the voltage has no effect. The range 0 V to 10 V is divided into equal bands, one band for each slot that has data. The lowest band is the slot with the lowest number. The voltage never lands on an empty slot, so any LFO, sequencer or random source only ever picks patterns you saved.

For example, if slots 2, 4, and 7 have data:

| Voltage | Slot |
|---|---|
| 0 V to 3.33 V | 2 |
| 3.33 V to 6.67 V | 4 |
| 6.67 V to 10 V | 7 |

The width of a band depends on the number of slots that have data:

| Slots with data | Width of each band |
|---|---|
| 1 | All voltages give this slot. |
| 2 | 5 V |
| 3 | 3.33 V |
| 4 | 2.5 V |
| 5 | 2 V |
| 6 | 1.67 V |
| 7 | 1.43 V |
| 8 | 1.25 V |

- **LFO or random voltage:** a voltage of 0 V to 10 V gives each slot with data the same share of the range.
- **Slot buttons, `NEXT`, and `RST`:** while the voltage selects the slot, these do not change the slot that plays. They select the slot that `SAVE` writes to (the green frame), and that can be an empty slot. The display shows the slot that the voltage selects.
- **Save or clear:** when you save to an empty slot or clear a slot, the number of bands changes. The same voltage can then give a different slot. If a sequencer sends fixed voltages for specific slots, set its steps again, or turn off the menu item **NEXT, RST, and SLOT use only slots with data**. With that item off, there are always eight bands of 1.25 V, one for each slot: 0 V to 1.25 V is slot 1, and 8.75 V to 10 V is slot 8.
- **Outside 0 V to 10 V:** the bands continue, and after the last slot comes the first. A negative voltage counts back from the last slot. So a voltage of -5 V to +5 V also goes through all the slots with data.
- **Edge of a band:** at the edge between two bands, the slot stays where it is until the voltage is 0.125 V into the adjacent band. This keeps a noisy voltage from flipping between two slots. For a fixed slot, use a voltage near the middle of its band.
- **No slot has data:** the voltage has no effect.

### When a slot change occurs

A change of the slot, of `PLAY`, or of a `TRACKS` button happens at the next clock pulse of Hosking, before the step of that pulse plays. A new slot therefore always starts on a step, and a section change lands in time. Until that pulse, the display shows `WAIT` and the frame of the slot blinks.

- If the clock has stopped, a change happens immediately. Hosking decides that the clock has stopped when no pulse comes for more than two times the clock interval.
- While a Hosking Snap in this mode is connected, Hosking plays each clock pulse 8 samples late (0.17 ms at 48 kHz). That way a slot change that arrives at the same time as the clock pulse, or some samples after it, is still in time for that pulse. You can't hear this delay.
- To make every change happen immediately, select **Slot change** → **Immediately** in the menu. Then there is no delay of the clock.

### Right-click menu

- **Slot change**: **At the next clock pulse of Hosking** (default) or **Immediately**.
- **Slots set the root note and the scale** (default: on). When this is off, a slot changes only the track values, and Hosking uses the root note and the scale of its own menu. The root note and the scale apply to all four tracks, including the tracks that stay live.
- **LIVE continues from the slot** (default: on). When a track goes from a slot to live, the knobs of Hosking go to the slot values. When this is off, the slots never move the knobs, and `LIVE` goes back to the knob positions. See [LIVE continues from the slot](#live-continues-from-the-slot).
- **NEXT, RST, and SLOT use only slots with data** (default: on). When this is off, `NEXT` goes to each of the eight slots, `RST` goes to slot 1, and the `SLOT` voltage has eight bands of 1.25 V, one for each slot. An empty slot can then be selected, and Hosking is live while it is.
- **Copy slot N to the Hosking knobs**: sets the knobs of Hosking to the values of the selected slot, for the tracks that have their `TRACKS` button on. Use this when `PLAY` is at `LIVE` and you want the values of a slot on the knobs. If a Hosking CV voltage is connected, it adds to the knobs again, so the result can be different from the slot.
- **Clear slot**: makes one slot, or all slots, empty.

Rack undo restores a slot after a save with the `SAVE` button and after **Clear slot**. It also restores the knobs after **Copy slot N to the Hosking knobs** and after a change to live that moved the knobs. A save from the `SAVE` input makes no undo step.

Rack saves the slots with the patch. **Initialize** makes all slots empty.

### Patch ideas

#### Catch a good moment

1. Connect slow LFOs to some inputs of a Hosking CV expander, so that the melody never stops changing.
2. Leave `PLAY` at `LIVE`. Each time you hear a pattern that you like, select an empty slot and click `SAVE`.
3. Set `PLAY` to `PLAY` and click the slots to hear the patterns again.

#### Make a variation of a slot

1. Set `PLAY` to `PLAY` and select the slot that you want to change.
2. Click an empty slot. Hosking is live, and it keeps playing the pattern of the first slot.
3. Change the knobs of Hosking.
4. Click `SAVE`. The empty slot now has the variation, and the first slot is not changed.

To change a slot and keep its number, set `PLAY` to `LIVE`, change the knobs, and click `SAVE`.

#### A song with sections

1. Save a pattern in each of slots 1 to 4.
2. Connect a pulse for each 16 or 32 clocks (from a clock divider) to `NEXT`.
3. Connect your reset pulse to `RST`, and set `PLAY` to `PLAY`.

Each pulse starts the next section. The sections play in the order 1, 2, 3, 4, and then around again.

#### Sections in an order of your choice

1. Save all the slots that you want to use.
2. Connect the pitch output of a step sequencer to `SLOT`.
3. Turn the knob of each step until the display of Hosking Snap shows the slot that you want (see [The SLOT voltage](#the-slot-voltage)).
4. Clock the sequencer one time for each bar.

If you save one more slot later, the bands change. Set the steps again when that happens.

#### Sections in a random order

1. Save some slots.
2. Connect a random voltage of 0 V to 10 V (for example, from a sample and hold) to `SLOT`, and set `PLAY` to `PLAY`.
3. Clock the random source one time for each bar.

Each slot with data has the same probability. Empty slots do not play.

#### Fixed bass under a melody that changes

1. Turn off the `TRACKS` button of the bass track.
2. Play slots as in the ideas above. The bass track stays live, and the slots change the other tracks.

#### The same pattern in a different key

1. Save slot 1.
2. Change **Root note** or **Scale** in the menu of Hosking, and save slot 2.

The two slots have the same track values, so they play the same pattern in two keys.

#### Frozen sections and live sections

1. Connect a slow gate to the `PLAY` input.
2. While the gate is high, Hosking plays the slot. While the gate is low, Hosking is live, and the Hosking CV voltages change the melody again.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The display shows `NO HOSKING`. | Hosking is not to the left of this module. Only Hosking expanders can sit between them. Hosking reads up to eight modules in a row. |
| The display shows `NOT IN USE`. | There is a different Hosking Snap between this module and Hosking. Hosking uses only the first one. Remove one of them. |
| `PLAY` is on, but the knobs of Hosking still change the melody. | The selected slot is empty (the display shows `EMPTY`), or the `TRACKS` button of that track is off. |
| The knobs of Hosking have no effect. | A slot is playing on that track (violet values on Hosking). Set `PLAY` to `LIVE`, or turn off the `TRACKS` button of the track. |
| The knobs of Hosking moved when I set `PLAY` to `LIVE`. | This is **LIVE continues from the slot**: the knobs go to the slot values, so that the music doesn't jump. Rack undo (Cmd+Z) restores the old positions. To stop this, turn off the menu item. |
| The pattern changed when I set `PLAY` to `LIVE`. | **LIVE continues from the slot** is off, or the gate at the `PLAY` input made the change. Or a Hosking CV voltage is so large that the knob cannot compensate for it. |
| The slot does not change when I click a button. | The change is waiting for the next clock pulse (`WAIT`). If you want an immediate change, select **Slot change** → **Immediately**. |
| `NEXT` does nothing. | `PLAY` is at `LIVE`: the `SLOT`, `NEXT`, and `RST` inputs work only in `PLAY`. Or no slot has data, or only one slot has data. `NEXT` goes only to slots with data. To change this, turn off **NEXT, RST, and SLOT use only slots with data**. |
| The `PLAY` switch does not change when I click it. | A cable is connected to the `PLAY` input. The gate replaces the switch. |
| The key changes when a slot plays. | The slot holds the root note and the scale from the moment of the save. Turn off **Slots set the root note and the scale**. |
| A slot does not sound the same as at the save. | A slot does not hold the mutes or the poly channels. Or the `TRACKS` button of a track is off, so that track is live. |
| The slot that plays is not the slot that I clicked. | A cable is connected to `SLOT`. In `PLAY`, the voltage selects the slot that plays. The slot buttons select only the slot that `SAVE` writes to (the green frame). |
| The `SLOT` voltage gives a different slot after a save or a clear. | The voltage range is divided between the slots that have data, so the bands changed. See [The SLOT voltage](#the-slot-voltage). |
| The `SLOT` voltage has no effect. | `PLAY` is at `LIVE`. Or no slot has data, or only one slot has data. |
| I saved on top of a slot that I wanted to keep. | Use Rack undo (Cmd+Z). This works for a save with the button. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Songz

<p align="center"><img src="docs/screenshots/Songz.png" alt="Songz panel" height="420"></p>

<p align="center"><b>A whole song from a text file</b><br><sub>40 HP · Arrangement · 48 outputs · Note lanes: up to 16 channels</sub></p>

A modular patch is good at a loop and bad at a song. Songz fixes that. It plays the arrangement of a song from a text file that sits beside your patch. The file says which sections the song has, which voices play in each one, and what happens at which bar: a drum fill, a filter ramp, a pad that stops two beats before the chorus, one bell note in bar 51.

Songz makes no sound of its own. Its 48 outputs play drums with velocity, written notes and chords, ramps, gates, one-time events, and the end of the song. It runs from a clock module or from its own clock, where each section can have its own tempo. You can loop one section while you work on it, and mute or solo each lane.

It can also write the melodic parts for you from one **theme**: forms of the theme for each section (higher, mirrored, backwards, slower), the chords, a bass from the chords, and a counter-melody. The theme can come from a MIDI file. And it works with Hosking: Songz tells each Hosking Snap which slot to play.

Songz reads the file again whenever it changes, so you edit the text and hear the result. It was made for AI agents that write songs through [RackMCP](#rackmcp-menu-controls), which can patch modules but cannot write an arrangement into one. A text file solves that, and a person can read it too.

Read the [Songz manual](docs/SONGZ.md) for the score language, the score tool, pictures and MIDI files of the song, and the steps for an agent.

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## SplineLab

<p align="center"><img src="docs/screenshots/SplineLab2.png" alt="SplineLab oscillator" height="420"></p>

<p align="center"><b>The oscillator you draw, then set in motion</b><br><sub>16 HP · Oscillator · Up to 16 voices</sub></p>

Most oscillators give you a few fixed waves and a shape knob. SplineLab gives you the pencil. Draw one cycle of a waveform in **DRAW** mode with 2 to 16 nodes. Then select **A**, **B**, **C** or **D** and drag a node to where you want it to end up. Turn the matching knob and the node travels there, and the wave changes shape as it goes. With a cable connected, the knob sets the depth of the 0–10 V input instead.

That gives you four independent ways to bend one drawing, each under a knob or a CV. The oscillator has hard sync, linear FM and a VCA input, always runs at 4× oversampling, and plays up to 16 voices: `V/OCT`, `SYNC`, `FM`, `VCA` and the four modulation inputs all take polyphonic cables. If you'd like a starting point, right-click and choose **Load waveform** to try Bend, Pinch, Hollow, Teeth, Fold or Vowel.

Read the [SplineLab guide](docs/SPLINELAB2.md) for editing, sync and FM. Rack loads patches saved with the SplineLab 2 prototype directly. For RackMCP, use model ID `SplineLab2` and audio output 0.

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## SplineLab Legacy

This is the first SplineLab. Rack keeps its original model ID `SplineLab` so that your existing patches load as before, but this version is hidden from the module browser. For new patches, use the [SplineLab](#splinelab) oscillator.

<p align="center"><img src="docs/screenshots/SplineLab.png" alt="SplineLab panel" height="420"></p>

<p align="center"><b>Curve instrument: LFO, oscillator, envelope, and sequencer</b><br><sub>16 HP · Up to 16 voices</sub></p>

SplineLab Legacy is a curve instrument (16 HP). You draw one cycle of a curve with 2 to 16 nodes, and the module plays that curve as a loop. What the curve becomes is up to you: play it slowly and it's an LFO, play it at audio rate and it's an oscillator, play it once per gate and it's an envelope, or read its nodes one at a time and it's a step sequencer.

It plays up to 16 voices. All voices share the curve you drew, but each one has its own playhead, so a polyphonic pitch cable gives you a chord and a polyphonic gate cable gives each note its own envelope.

The display shows time from left to right (one cycle) and voltage from bottom to top (-5 V to +5 V). The curve is a closed loop: after the last node it runs back to the first node.

### Basic use

1. Connect `OUT` to a destination. With the default settings you get a slow wave (1 Hz) that is almost a sine wave.
2. Drag the nodes in the display to change the shape.
3. Turn `TENS`, `CONT`, and `BIAS` to change how the curve bends between the nodes.

### Mouse (in the display)

- **Drag a node** to move it. A node cannot go past its neighbors.
- **Double-click an empty area** to add a node there.
- **Double-click a node** to delete it. The minimum is 2 nodes.
- **Click `+` or `-`** at the bottom right of the display to change the number of nodes. `+` adds a node in the middle of the widest space between two nodes. The new node lands on the curve, so the shape stays almost the same. `-` removes the node that has the least space around it. That means `-` right after `+` puts the curve back.
- **Right-click a node** to set its gate (see `GATE` below) or to delete it.
- **Hold the mouse on a node** to read its number, time, voltage, and gate setting at the bottom of the display.
- **Hold Cmd while you drag** to snap the node to the grid. If "Snap nodes to grid" is on in the menu, Cmd does the opposite and stops the snap.
- Rack undo (Cmd+Z) works for each change of the curve, so you can experiment freely.

Right-click the panel and choose **Display color** to change the color of the curve and its nodes together. Right-click an individual node to set its gate mode.

<p align="center"><img src="docs/screenshots/SplineLabNodes.png" alt="Cyan SplineLab curve with a filled circle, a square at the peak, and a hollow circle at the trough" width="440"><br><em>A filled circle sends a trigger. A filled square holds the gate high until the next node. A hollow circle sends no gate.</em></p>

### Knobs

| Knob | Range | Function |
|---|---|---|
| `FREQ` | 0.016 Hz to 64 Hz (LFO), 4 Hz to 16.7 kHz (VCO) | The speed of the cycle. At the center you get 1 Hz (LFO) or C4 (VCO). In `LFO` range with a clock connected, it sets the ratio to the clock. |
| `TENS` | -1 to 1 | Tension. At +1 the curve sits flat at each node and runs steep between the nodes. At -1 the bends are large and can swing above a node. |
| `CONT` | -1 to 1 | Continuity. At 0 the curve passes smoothly through each node. At -1 there is a sharp corner at each node (straight lines). At +1 the corner points the opposite way. |
| `BIAS` | -1 to 1 | Bias. Leans each bend toward the time before the node (negative) or after the node (positive). |
| `LEVEL` | 0 % to 200 % | The output level of `OUT`. Above 100 %, the curve goes past ±5 V. The clip mode (right-click menu) then changes the shape, so `OUT` always stays in -5 V to +5 V. |

`TENS`, `CONT`, and `BIAS` only have an effect when `CURVE` is `SPLINE`.

Each knob has an input below it:

- `V/OCT` adds to `FREQ`, 1 V for each octave.
- The `CV` inputs of `TENS`, `CONT`, and `BIAS` add to the knob. 5 V covers the full range of the knob. The sum can reach -2 or +2, which gives more extreme shapes than the knob alone. The display shows the curve in use, so you can watch the modulation bend it.
- The `CV` input of `LEVEL` also adds to the knob. 5 V is 100 %, and a negative voltage lowers the level. The sum stays in 0 % to 200 %. To use an envelope as a VCA, set `LEVEL` to 0 %: an envelope of 5 V then gives 100 %. The display shows the level in use.
- The right-click menu item **LEVEL CV input → VCA** turns this input into a VCA control: the voltage multiplies the level of the knob. 0 V is silent and 10 V is the level of the knob. Use this for an envelope or a velocity of 0 V to 10 V.
- While a cable is connected to one of these inputs, modulation marks appear around its knob: a blue arc runs from the knob setting to the value in use (voice 1). If the value in use goes past the end of the knob, the mark stops at the end. With a clock in `LFO` range, `FREQ` shows no marks, because `V/OCT` has no effect there.

### Switches

Click a switch to go to the next setting.

- `RANGE`: `LFO` or `VCO`. In `VCO`, the module makes four points for each sample and filters them to reduce aliasing. This adds a delay of 4 samples to `OUT`. In `VCO`, the module ignores the `CLK` input, and the display does not show the playhead.
- `PLAY`: `LOOP` or `ONCE`. In `ONCE`, the curve plays one time for each pulse at `SYNC`, then stops. This is the setting for envelopes.
- `CURVE`: `SPLINE` (smooth curve), `LINEAR` (straight lines), or `STEP` (each node holds its voltage until the next node).

### Inputs and outputs

| Jack | Function |
|---|---|
| `SYNC` | A pulse starts the cycle from the beginning. |
| `CLK` | Clock input, for the `LFO` range only. With a cable here and `RANGE` at `LFO`, `FREQ` sets the speed as a ratio of the clock: /32, /16, /8, /4, /3, /2, x1, x2, x3, x4, x8, x16, x32. At x1, one clock pulse is one cycle. At /4, four clock pulses are one cycle. `V/OCT` has no effect, and the display shows `CLK` and the ratio. With `RANGE` at `VCO`, the clock has no effect: `FREQ` and `V/OCT` set the pitch. The cycle stays in step with the clock pulses. If the clock stops, the playhead stops. |
| `GATE` | +10 V gate or trigger, taken from the gate setting of each node. **Trigger**: a 1 ms pulse when the playhead reaches the node. **Gate**: high from this node until the next node. **Off**: nothing. A node that you add with a double-click starts as Trigger. A node that you add with `+` or **Number of nodes** gets the gate setting of the node before it. |
| `STEP` | The voltage of the last node that the playhead passed. Use it as a pitch sequence (see below). |
| `EOC` | A 1 ms pulse (+10 V) at the end of each cycle. |
| `OUT` | The curve, -5 V to +5 V. |

### Polyphony

SplineLab can play up to 16 voices. All voices play the same curve, and each voice has its own playhead.

- The number of voices is the largest number of channels on these inputs: `V/OCT`, `SYNC`, and the four `CV` inputs. With mono cables only, there is one voice.
- `OUT`, `GATE`, `STEP`, and `EOC` have one channel for each voice.
- A polyphonic cable gives channel N to voice N. A mono cable goes to all voices. For example, a mono `SYNC` pulse starts all voices together, and a polyphonic `SYNC` cable starts each voice with its own pulse.
- For a chord, set `RANGE` to `VCO` and connect a polyphonic pitch cable to `V/OCT`.
- For polyphonic envelopes, set `PLAY` to `ONCE` and connect a polyphonic gate cable to `SYNC`.
- `CLK` is mono. With a clock in `LFO` range, all voices run at the speed of the clock.
- The display shows the playhead of voice 1. With more than one voice, the bottom line shows the number of voices (for example `POLY 4`).
- Each voice uses processor time. In `VCO` range, a voice uses more than in `LFO` range.

### Step sequencer

Each node is one step. The time between two nodes is the length of the step, so your steps don't all have to be the same length.

1. Right-click the panel and select **Load shape → 8-step sequence**.
2. Connect a clock to `CLK` and set `FREQ` to `/8`: each step is then one clock pulse.
3. Connect `STEP` to the V/oct input of a voice and `GATE` to its gate input.
4. Drag the nodes up and down to change the notes.

The right-click menu has the settings of the `STEP` output:

- **STEP output range**: the voltage of a node at the top of the display: 1 V, 2 V, or 5 V. The bottom is the same voltage, negative. The default (1 V) gives two octaves from bottom to top.
- **STEP quantizer scale**: Off, Chromatic, Major, Minor, Dorian, Mixolydian, Major pentatonic, Minor pentatonic, Blues, Whole tone. With a scale selected, the display shows the note name of a node when you hold the mouse on it.
- **STEP quantizer root note**: C to B.

`LEVEL` has no effect on `STEP`.

### Right-click menu

- **Load shape**: Sine, Triangle, Saw, Square, Envelope, 8-step sequence, or Random. A shape replaces the nodes. The six fixed shapes also set the `CURVE` switch. **Random** makes 4 to 10 nodes with Trigger gates and leaves `CURVE` alone.
- **Number of nodes**: 2 to 16. This does the same as the `+` and `-` buttons, in one step.
- **Space nodes evenly in time**: puts the nodes at equal distances. The voltages and the gates stay the same. Use this for a step sequence.
- **Clipping (above 5 V)**: what happens when the curve goes outside -5 V to +5 V. **Hard** makes it flat. **Soft** makes it round. **Fold** sends it back in the opposite direction. **Wrap** brings it in at the opposite limit.
- **LEVEL CV input**: **Adds to the knob** (default): 5 V is 100 %, and a negative voltage lowers the level. **VCA**: the voltage multiplies the level of the knob. 0 V is silent and 10 V is the level of the knob.
- **STEP output range**, **STEP quantizer scale**, **STEP quantizer root note**: see above.
- **Snap nodes to grid** and **Grid divisions**: with the snap on, a node that you drag goes to the nearest grid line in time (4 to 32 divisions of the cycle) and to the nearest 0.5 V. If the quantizer has a scale, the node goes to the nearest note of the scale.

Rack's Randomize makes random nodes. It does not change `RANGE`, `PLAY`, or `LEVEL`.

### Notes

- The spline is a Kochanek-Bartels spline. Tension, continuity, and bias are the three parameters of that spline.
- Inspired by the Splines Eurorack module by Thorn Audio (independent panel, editor, and implementation).

### Patch ideas

#### Envelope for a VCA

1. Right-click the panel. Select **Load shape → Envelope**.
2. Set `PLAY` to `ONCE`.
3. Connect a gate or a trigger to `SYNC`.
4. Connect `OUT` to the CV input of a VCA.
5. Use `FREQ` to set the length. At the center, the cycle takes 1 s.
6. Drag the nodes to change the attack, the decay, and the sustain level.

The peak of this envelope is 5 V. For a polyphonic synth, connect a polyphonic gate to `SYNC`, and each voice gets its own envelope. To give each voice its own level too, set `LEVEL` to 0 % and connect the velocity cable to the `CV` input of `LEVEL`. A velocity of 5 V gives the full level. A higher velocity goes above 5 V, and the clip mode limits it. For a velocity of 0 V to 10 V, select **LEVEL CV input → VCA** in the right-click menu and set `LEVEL` to 100 %.

#### Wave folder oscillator

1. Set `RANGE` to `VCO`.
2. Select **Load shape → Sine**.
3. Select **Clipping (above 5 V) → Fold**.
4. Connect a pitch cable to `V/OCT`. Connect `OUT` to your mixer.
5. Turn `LEVEL` above 100 %. The curve goes above 5 V and folds back. More level gives more folds.

For a fold depth that moves, set `LEVEL` to 0 % and connect an envelope (0 V to 10 V) to the `CV` input of `LEVEL`. The level then travels from 0 % to 200 %, so the envelope works as a VCA at the same time.

#### Oscillator with a changing wave

1. Set `RANGE` to `VCO`. Select **Load shape → Sine**.
2. Connect a pitch cable to `V/OCT`.
3. Connect a slow LFO to the `CV` input of `CONT`.

The wave moves between a smooth wave and a wave made of straight lines. At -1 on `CONT`, the curve is straight lines between the nodes. Drag a node up or down to change the sound further. Try the same thing with `TENS` and `BIAS`.

#### Filter sweep that follows the clock

1. Select **Load shape → Sine**. Keep `RANGE` at `LFO`.
2. Connect a clock to `CLK`.
3. Set `FREQ` to `/16`. The display shows `CLK /16`. If the clock pulses are 16th notes, one cycle is one bar.
4. Connect `OUT` to the cutoff CV of a filter. Use `LEVEL` to set the depth.
5. Connect a reset pulse to `SYNC`. The sweep then starts again at each reset.

#### Random melody in a scale

1. Set `CURVE` to `STEP`.
2. Select **Load shape → Random**. Select **Number of nodes → 8**.
3. Select **Space nodes evenly in time**.
4. Set **STEP quantizer scale** to **Minor pentatonic**. Set **STEP quantizer root note** to your key.
5. Connect a clock to `CLK`. Set `FREQ` to `/8`. Each step is one clock pulse.
6. Connect `STEP` to the V/oct input of a voice. Connect `GATE` to its envelope.

Don't like the tune? Select **Load shape → Random** again for a new melody. Every node gives a trigger.

#### Vibrato that starts again on each note

1. Keep `RANGE` at `LFO` and `PLAY` at `LOOP`. Select **Load shape → Sine**.
2. Set `FREQ` to about 5 Hz. The display shows the value.
3. Connect the gate of your keyboard to `SYNC`. The wave starts from the first node on each key press.
4. Connect `OUT` to an attenuator. Connect the attenuator to the V/oct input of the oscillator.
5. Set the attenuator to a very low level. Full level gives a large pitch change.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| `OUT` stays at one voltage. | `PLAY` is `ONCE` and no pulse arrives at `SYNC`. Connect a pulse, or set `PLAY` to `LOOP`. Also make sure that `LEVEL` is not at 0 %. A negative voltage at the `CV` input of `LEVEL` can also bring the level down to 0 %. |
| `FREQ` shows a ratio, and `V/OCT` has no effect. | A cable is connected to `CLK` and `RANGE` is `LFO`, so the clock sets the speed. Remove the cable, or set `RANGE` to `VCO`. |
| The cycle does not follow the clock. | The module needs two clock pulses to measure the speed. If the clock stops, the playhead stops. In `VCO` range, the module ignores `CLK`. |
| `TENS`, `CONT`, and `BIAS` have no effect. | They work only when `CURVE` is `SPLINE`. Set `CURVE` to `SPLINE`. |
| The peaks of the curve are flat, or the shape is not what I drew. | `LEVEL` is above 100 %, so the curve goes outside -5 V to +5 V and the clip mode changes the shape. Select a different mode in **Clipping (above 5 V)**, or turn `LEVEL` down. |
| `GATE` gives no pulse, or the pulse is too short. | A hollow node gives no gate. Right-click the node and select **Trigger** or **Gate**. A trigger is 1 ms long. Select **Gate** for a module that needs a longer signal. |
| The notes from `STEP` are out of tune. | **STEP quantizer scale** is **Off**. Select a scale and a root note. Also check **STEP output range**: a node at the top gives 1 V, 2 V, or 5 V. |
| I cannot add a node, or move a node past another node. | The maximum is 16 nodes, and a node cannot go past its neighbors. Delete the node and add a new one where you want it. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Impulse

<p align="center"><img src="docs/screenshots/Impulse.png" alt="Impulse panel" height="420"></p>

<p align="center"><b>Attack-decay envelope with a VCA, for every voice</b><br><sub>8 HP · Up to 16 voices</sub></p>

Impulse is an attack-decay envelope with a VCA built in, so one 8 HP module turns an oscillator into a plucked voice. Every trigger starts a cycle: the level rises to its peak and falls back to zero. `ENV` gives you the envelope, and `OUT` gives you the signal at `IN`, multiplied by the envelope.

It is polyphonic all the way through. Feed it a polyphonic gate and each voice gets its own envelope, its own VCA and its own velocity, on up to 16 channels. A keyboard, an oscillator and one Impulse are a complete playable voice.

The envelope curves agree with measurements of the NYSTHI Poly AD module, so the response will feel familiar if you know that one.

### Basic use

1. Connect a trigger or a gate to `TRIG`. The length of a gate has no effect.
2. Connect a sound source to `IN` and connect `OUT` to your mixer. Each trigger gives one note.
3. Turn `ATTACK`, `DECAY`, and `SHAPE`. The display shows the shape of the cycle as you go.

For polyphony, connect a polyphonic gate cable to `TRIG` (for example, from a MIDI module). Each channel gets its own envelope.

### Display

The display shows one cycle at full velocity. The width of each stage matches its time. `A` and `D` are the real times of the attack stage and the decay stage (see `SHAPE` below). The curve and the times are those of voice 1, with the CV voltages included.

Each voice that plays is a white dot. The height of the dot is the level of that voice, so a voice with a low velocity rides below the curve. With a chord held, you see every voice move through its own envelope.

When **Loop** is on (see the right-click menu), a circle with an arrow appears between the two times.

### Knobs

| Knob | Range | Function |
|---|---|---|
| `ATTACK` | 1 ms to 10 s | The time of the attack stage. Default: 1 ms. |
| `DECAY` | 35 ms to 10 s | The time of the decay stage. 108 ms is at 20 % of the knob. Default: 300 ms. |
| `SHAPE` | 0 to 1 | The shape of the two stages. At 0 the stages are almost straight lines. At 1 they are steep exponential curves. Default: 0.5. |

Each knob has a `CV` input below it. The voltage adds to the knob: 10 V moves the value through the full range of the knob, and a negative voltage lowers the value. With a polyphonic cable, each voice gets its own value, so every note of a chord can have a different attack, decay or shape.

The `SHAPE` CV works at all times, not only at the start of a cycle. A slow voltage (an LFO, for example) bends the curve smoothly. A voltage that jumps during a cycle makes a jump in the envelope, which you can hear as a click. If you use a stepped voltage, change it at the same time as the trigger.

While a cable is connected to a `CV` input, marks around the knob show the modulation, the same as on Hosking: a ring shows the full travel, a blue arc runs from the knob setting to the value in use, and a blue dot marks the value in use. The marks show voice 1.

`SHAPE` also changes the time of a stage. A stage ends when its curve reaches its target, and a steep curve gets there before the knob time has passed, so the stage is shorter:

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
| `TRIG` | A pulse starts a cycle. The number of channels of this cable sets the number of voices (1 to 16). If a trigger arrives during a cycle, the attack starts from the level at that moment, so there is no click. |
| `VEL` | Velocity. 0 V to 10 V sets the peak of the envelope, for `ENV` and for `OUT`. 10 V is full level, 5 V is half level. With no cable, the level is full. The module reads the velocity at the start of each cycle. With a polyphonic cable, each voice gets its own velocity. |
| `IN` | Audio input of the VCA. A mono signal goes to all voices. With a polyphonic signal, each voice gets its own channel. If there is only one voice, the module mixes all the channels into it. |
| `EOC` | A 1 ms pulse (+10 V) at the end of each cycle, for each voice. |
| `ENV` | The envelope. At full velocity, the peak is 10 V by default. Use **ENV output range** to set the peak. |
| `OUT` | Audio output of the VCA: `IN` multiplied by the envelope. At the peak of a cycle with full velocity, the level is the same as at `IN`. |

### Right-click menu

- **Loop**: a new cycle starts at the end of each cycle, so the envelope runs without a trigger. A trigger starts the cycle from the beginning. The display shows a loop mark while this option is on.
- **Monophonic**: one voice only. A trigger on any channel of `TRIG` starts it, and the velocity comes from the same channel of `VEL`. The module mixes all the channels of `IN`. All outputs have one channel.
- **Sum OUT to mono**: `OUT` gives the sum of all the voices on one channel, with no change of level (the same as the VCV Sum module). Each voice keeps its own envelope. `ENV` and `EOC` stay polyphonic.
- **ENV output range** sets the voltage at `ENV` for all voices. Select 0–2.5 V, 0–5 V, or 0–10 V. The range applies at full velocity. The patch saves your selection.

When you bypass the module, `IN` goes directly to `OUT`.

Rack's Randomize does not change the options of the right-click menu.

### Patch ideas

#### Plucked sound with a bright start

1. Connect a clock or a sequencer gate to `TRIG`.
2. Connect an oscillator to `IN`. Connect `OUT` to your mixer.
3. Keep `ATTACK` at 1 ms. Set `DECAY` to about 20 % (108 ms) for a short pluck.
4. Turn `SHAPE` up to about 0.8. The decay falls fast and has a long tail.
5. Connect `ENV` to the cutoff CV of a filter. The sound is then bright at the start.

#### Hi-hat with accents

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

The fastest cycle is about 36 ms. A trigger at `TRIG` starts the attack again. `EOC` gives you a clock at the same rate.

#### Second envelope after the first

1. Connect a trigger to `TRIG` of the first Impulse.
2. Connect `EOC` of the first Impulse to `TRIG` of a second Impulse.

The second envelope starts when the first envelope ends. Use it for a delayed second sound.

#### Polyphonic keyboard voice with velocity

1. Connect the polyphonic gate of a MIDI-CV module to `TRIG`.
2. Connect the velocity output to `VEL`.
3. Connect a polyphonic oscillator to `IN`.
4. Select **Sum OUT to mono**. `OUT` then has one channel with all the voices.
5. Connect `OUT` to your mixer.

Every key you play gets its own envelope and its own velocity. To keep the voices on separate channels for effects, leave **Sum OUT to mono** off.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| There is no sound. | No cable is connected to `TRIG`, or `IN` has no signal. Connect a trigger to `TRIG`. With **Loop** on, no trigger is necessary. A `VEL` cable at 0 V also gives silence. |
| `OUT` is quieter than `IN`. | A `VEL` cable is connected and its voltage is below 10 V. 5 V gives half level. A source with a range of 0 V to 1 V gives 10 % or less. Without a cable, the level is full. |
| A gate does not start the envelope. | The trigger must go above 1 V, and then below 0.1 V before the next trigger. A gate that is already high when the patch loads does not count. |
| The stage is shorter than the knob time. | `SHAPE` is high. A steep curve reaches its target early. The display shows the real time of each stage. |
| I hear clicks. | A stepped voltage on the `SHAPE` `CV` input changed during a cycle. Change it at the same time as the trigger. A very short `ATTACK` on a loud sound can also click. |
| `IN` is polyphonic, but `OUT` has one channel. | The number of voices is the number of channels on `TRIG`. A mono `TRIG` cable gives one voice. **Monophonic** also gives one voice. Use a polyphonic cable on `TRIG` and turn off **Monophonic**. |
| The envelope runs without a trigger. | **Loop** is on. Turn off **Loop** in the right-click menu. |
| `EOC` gives no pulse. | A new trigger arrived before the end of the decay. The module then starts a new attack and gives no pulse. Leave more time between triggers, or use a shorter `DECAY`. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Spool

<p align="center"><img src="docs/screenshots/Spool.png" alt="Spool panel" height="420"></p>

<p align="center"><b>Point it at a folder and play</b><br><sub>12 HP · Sampler for WAV and AIFF files · Up to 16 voices</sub></p>

Spool is a sampler that works the way you browse sounds: you give it a folder, not a single file. It reads WAV and AIFF files, mono or stereo, straight from your disk, and the screen shows the folder, the file name and the waveform. Step through the folder with `PREV` and `NEXT`, or hit `RAND` and see what comes up.

From there it is a playable instrument in 12 HP. A trigger starts the sample and `V/OCT` sets the pitch. `START` and `END` cut the sample down to the part you want, by knob or by CV. A voltage at `LEVEL` sets the volume of each hit, so a sequencer can send velocity.

It is polyphonic too. Send polyphonic cables to `TRIG` and `V/OCT` and you get up to 16 voices of the same file, each with its own pitch, trim, level and trigger, so one sample becomes a chord or a kit of overlapping hits.

### Basic use

1. Click `OPEN` and choose a folder that has WAV or AIFF files.
2. Click `PLAY`. You hear the first file.
3. Click `NEXT` or `PREV` to move to a different file, or `RAND` for a random one.
4. Patch `L/M` to your mixer. For stereo, patch `R` as well.
5. To play the sample from a sequencer, send a gate or trigger to `TRIG` and a pitch CV to `V/OCT`.

You can also drop a folder or a file onto the panel. It does the same thing as `OPEN`.

### Screen

| Part of the screen | Display |
|---|---|
| Top line | The name of the folder, with a small triangle at the right. With no folder it shows `SAMPLE FOLDER`. |
| Second line | The name of the file. With no folder it shows `Drop a file or folder`. While Spool reads a file it shows `Loading...`. If Spool can't use the file, it shows the error (see Problems). |
| Waveform | The shape of the file. Vertical lines mark the start and the end that you set. The part between the lines is bright, and the part outside them is dim. A white line follows the play position of the first voice that plays. |
| Bottom left | The number of the file and the number of files in the list, for example `3/12`. |
| Bottom right | The length in seconds, and `ST` (stereo file) or `MO` (mono file). |

The screen is also a file browser. Click it with the left mouse button:

| Where you click | Result |
|---|---|
| The top line (the folder name) | Opens a window where you choose a folder. |
| Below the top line, when the list has files | Opens a menu with every file in the list. Each entry shows its number and its path, and a check mark shows the file in use. Click an entry to load it. A long list is split into submenus of up to 20 entries each. |
| Below the top line, when the list is empty | Opens the window where you choose a folder. |

The screen has no drag or scroll action. To change the trim, turn `START` and `END`.

### Buttons

| Button | Function |
|---|---|
| `OPEN` | Opens a window where you choose a folder. |
| `PREV` | Loads the previous file in the list. From the first file, it wraps around to the last file. |
| `NEXT` | Loads the next file in the list. From the last file, it wraps around to the first file. |
| `RAND` | Loads a random file that is different from the file in use. With only one file, it does nothing. |
| `PLAY` | Starts the sample in all voices, the way a trigger does. It lights while a voice plays. |
| `STOP` | Stops all voices. |

`PREV`, `NEXT` and `RAND` do nothing while the list is empty. `PLAY` waits until the file has loaded. If you step past a sound you liked, Rack Undo reverses a change of file.

### Knobs and switches

| Control | Range | Function |
|---|---|---|
| `TUNE` | −24 to +24 semitones | Pitch of the sample. Default: 0. The `V/OCT` input adds to it, and the total stays between −96 and +96 semitones. At 0 the sample plays at the pitch of the file. Spool changes the pitch and the speed together, like a tape. |
| `START` | 0 % to 100 % | Where the sample starts, as a part of the file length. Default: 0 %. |
| `END` | 0 % to 100 % | Where the sample ends, as a part of the file length. Default: 100 %. |
| `LEVEL` | 0 % to 100 % | Volume. Default: 100 %. The voltage at `LEVEL` (the input) multiplies this value. |
| Mode switch (below `END`) | `ONCE`, `LOOP`, `GATE` | Click it to go to the next setting. Default: `ONCE`. See "Playback modes". |
| Direction switch (below `LEVEL`) | `FWD`, `REV` | `FWD` plays forward and `REV` plays backward. Default: `FWD`. |

While a cable is in `START`, `END`, `LEVEL` or `V/OCT`, a ring around the matching knob shows the value in use for voice 1. The knob itself does not move, so you can still see your own setting.

Randomize changes only `TUNE`.

### Inputs and outputs

| Jack | Function |
|---|---|
| `V/OCT` | Pitch, 1 V per octave. Each channel of a polyphonic cable sets the pitch of one voice. A mono cable sets the pitch of all voices. |
| `START` (input) | Adds to the `START` knob. 10 V is 100 % of the file length (1 V is 10 %). The result stays between 0 % and 100 %. |
| `END` (input) | Adds to the `END` knob in the same way. |
| `LEVEL` (input) | Volume of each voice, 0 V to 10 V (0 % to 100 %). A voltage outside the range goes to the nearest end. With no cable, the level is 100 %. See "Velocity". |
| `TRIG` | Trigger or gate. A rising voltage above 1 V starts the sample. The signal must fall below 0.1 V before the next trigger. Each channel of a polyphonic cable starts one voice. In `GATE` mode, this jack is also the gate. |
| `STOP` | Stop trigger. A rising voltage above 1 V stops the voice. A mono cable stops all voices. A polyphonic cable stops each voice from its own channel. |
| `EOC` | End of cycle. A 10 V pulse of 1 ms when a voice reaches the end of the sample, or the end of one loop. Spool does not send it when a voice is stopped. It has one channel for each voice. |
| `L/M` | Left channel. When nothing is connected to `R`, this output gives the mix of left and right (mono mix). |
| `R` | Right channel. |

A sample at full level gives a signal of ±5 V peak. The outputs have the same number of channels as there are voices (see "Polyphony").

### Playback modes

| Mode | Behavior |
|---|---|
| `ONCE` | A trigger plays the sample from the start to the end one time. The length of the gate does not matter. |
| `LOOP` | A trigger starts the sample, and it repeats between the start and the end until `STOP`, a new file, or the `STOP` button. A new trigger starts the sample again from the start. `EOC` sends a pulse at each repeat. |
| `GATE` | The sample loops while `TRIG` is high and stops when `TRIG` goes low. A start with `PLAY` plays one time, as in `ONCE`. If nothing is connected to `TRIG`, `GATE` works like `ONCE`. |

With `REV`, the sample starts at the end and plays toward the start.

### Trim

`START` and `END` choose the part of the file that plays. Spool always uses the smaller of the two values as the start, so you can turn `START` above `END` and the part stays the same. Two CVs can cross each other freely without the sample falling silent. The part is always at least one sample long.

The trim is live. Both knobs and both CV voltages change it while a voice plays, which makes `START` and `END` good modulation targets. If the play position ends up outside the new part, the voice goes back to the start of the part (or to the end, with `REV`).

### Velocity

The `LEVEL` input sets the volume of each voice. Spool reads it all the time, not only at the trigger, so it also applies to the sound that is still ringing from an earlier hit. For velocity, connect a sequencer that gives a voltage from 0 V to 10 V with each trigger. With a polyphonic cable, each voice follows its own channel. A mono cable controls all voices.

The right-click item **Level CV slew** sets how fast the level can change. The time you pick is the time for a change across the full 0 V to 10 V range (a smaller change takes less time).

### Polyphony

Spool counts the channels at `TRIG` and at `V/OCT` and uses the larger number as its number of voices. The minimum is 1 and the maximum is 16. All outputs have this number of channels. Each voice plays the same file, with its own pitch, trim, level and trigger. A trigger on one voice does not stop the other voices, so hits can overlap and ring out. A mono cable at an input goes to all voices.

When you load a different file, or when the list is read again, all voices stop and Spool is silent until the new file is ready.

### Files and folders

- Spool plays WAV files (`.wav`) and AIFF files (`.aif`, `.aiff`, `.aifc`). The case of the letters in the extension does not matter.
- A file must have 1 channel (mono) or 2 channels (stereo). It must also be smaller than 256 MB after Spool decodes it to 32-bit values.
- You don't have to match sample rates. Spool changes the speed of a file to fit the sample rate of Rack.
- When you choose a folder, Spool lists all the files in it and in its subfolders. The list is in alphabetical order of the path, with capital letters before small letters. Files and folders with a name that starts with a dot are left out.
- When you choose a file, Spool uses the folder of that file as the list, and the file is the one in use. `PREV`, `NEXT` and `RAND` then move through that folder.
- Spool does not read the list again when the files on the disk change. Use **Rescan folder** to read it again.
- Spool reads the file in a separate task, so the sound of Rack does not stop while a file loads. Spool itself is silent until the file is ready.

### Right-click menu

| Item | Function |
|---|---|
| **Open folder...** | Choose a folder. |
| **Open WAV or AIFF...** | Choose one file. The window shows WAV and AIFF files. |
| **Include subfolders** | On (default): the list includes files in subfolders. Off: the list has only the files of the folder itself. A change reads the folder again. |
| **Rescan folder** | Reads the folder again. Spool keeps the file in use if it is still there. |
| **Level CV slew** | Time for the level to change over the full range of 0 V to 10 V: `Off`, `1 ms`, `3 ms`, `5 ms` (default), `10 ms`. |
| **De-click** | Length of a short fade that prevents clicks. It applies at the start of a cut, a stop, a new trigger, a loop repeat, and the end of a one-shot sample: `Off`, `1 ms`, `3 ms` (default), `5 ms`, `10 ms`. At the end of a short sample, the fade is never longer than one quarter of the part that plays. |
| **Panel theme** | **Light** or **Dark**. See [Common features](#common-features). |
| **Display color** | The color of the screen. See [Common features](#common-features). |

### Saved with the patch

The patch keeps the position of all knobs and switches, the folder, the relative path of the file in use, the number of the file, **Include subfolders**, **De-click**, **Level CV slew**, the panel theme and the display color. The patch does not keep the audio. It keeps the path of the folder. When you open the patch on a different computer, put the same folder at the same path, or choose the folder again.

When Spool opens a patch, it looks for the saved file name first. If the folder has a file with that name, Spool uses it, even when its number has changed, so adding files to a folder does not break your patches. If the file is not there, Spool shows `File not found` and does not play. It does not fall back on the saved number in that case. If the folder is not there, Spool shows `Folder unavailable`. A patch with no folder starts with an empty screen. Initialize removes the folder and plays nothing.

### RackMCP

An AI agent can do everything here that you can do with the mouse: RackMCP can load a folder or file and select a sample. See the [menu control guide](docs/MCP_MENUS.md) for the general rules. The table gives the parameter IDs of this version. Use `inspect_module` to check them.

| Parameter | Use |
|---|---|
| `Folder or sample file path` (ID 0) | Send an absolute path as display text. A path of a folder loads that folder. A path of a WAV or AIFF file loads the file and uses its folder as the list. A relative path gives `Folder unavailable`. Reading the display text gives the folder, or `No folder`. Do not write a raw number to this parameter. |
| `Sample number or name` (ID 1) | To select by number, write a whole number from 1. A number above the number of files gives `Index out of range`. To select by name, send the display text. Use the path relative to the folder, for example `B/snare.wav`. A bare name such as `snare.wav` also works when only one file in the list has this name. If two files have the name, Spool shows `Use subfolder/name`. Reading the display text gives `number/total` and the path, or `Loading`, `No sample`, or the error. Display text is a name only: Spool does not read a number from display text. |
| `Action: Previous sample` (ID 8), `Action: Next sample` (ID 9), `Action: Random sample` (ID 10) | Write 1. These do the same as `PREV`, `NEXT` and `RAND`. |
| `Action: Play sample` (ID 11), `Action: Stop playback` (ID 12) | Write 1. These do the same as `PLAY` and `STOP`. |
| `Action: Rescan folder` (ID 13) | Write 1. This reads the folder again. |
| `Menu: Include subfolders` (ID 14) | 0 is Off. 1 is On. |
| `Menu: Panel theme` (ID 15), `Menu: Display color` (ID 16) | Same as the right-click menu. |
| `Menu: De-click` (ID 17), `Menu: Level CV slew` (ID 18) | 0 to 4, in the order `Off`, `1 ms`, `3 ms`, `5 ms`, `10 ms`. |

To play a sample by name:

1. Set `Folder or sample file path` to the absolute path of the folder.
2. Wait for the display text of `Sample number or name` to change from `Loading`.
3. Set `Sample number or name` to the name, or to the number.
4. Send a trigger to `TRIG`, or write 1 to `Action: Play sample`.

Write one command value at a time. Do not send a command as a ramp. See the [menu control guide](docs/MCP_MENUS.md).

### Notes

- After a file changes, Spool is silent until the new file has loaded. A large file takes more time.
- A trigger on a voice that is already playing starts the sample again from the start, with a short crossfade.
- With a mono file, `L/M` and `R` carry the same signal.
- Spool does not change the loop points for you. Use `START` and `END` to set the loop.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The screen shows `Drop a file or folder`. | No folder is chosen. Click `OPEN`, or drop a folder on the panel. |
| `Folder unavailable` | The folder is not there, or the path is not absolute. Choose the folder again. |
| `No WAV or AIFF files` | The folder has no usable files. Check the extensions, and check **Include subfolders**. |
| `File not found` | The file in the patch is not in the folder. Choose a file again, or put the file back and use **Rescan folder**. |
| `Use subfolder/name` | Two files have the same name in different subfolders. Use a path such as `A/hit.wav`. |
| `Index out of range` | The number is larger than the number of files. |
| `Cannot read file` | The file is damaged, or it has a format that Spool can't read. |
| `Need mono/stereo file` | The file has more than 2 channels, or it has no audio. |
| `Over 256 MB decoded` | The file is too long. Cut it in a different program. |
| `Incomplete file` | The file ends before the length that its header gives. |
| I hear nothing after a trigger. | Check that the screen shows a waveform, that `LEVEL` and the level CV are above 0, and that `START` and `END` are not equal. In `GATE` mode, connect a gate to `TRIG`. |
| A new file does not appear in the list. | Click **Rescan folder** in the right-click menu. |
| A sample clicks. | Set **De-click** to a longer time. |
| Velocity changes make a click. | Set **Level CV slew** to a longer time. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Onde Spectrale

<p align="center"><img src="docs/screenshots/OndeSpectrale.png" alt="Onde Spectrale panel" height="420"></p>

<p align="center"><b>Additive voice for bells, struck tones and chords</b><br><sub>28 HP · Oscillator · Up to 16 notes, each with up to 5 unison voices</sub></p>

Onde Spectrale builds a sound by adding sine waves, called partials. It can hold a chord for as long as you like, or play a struck note with a bright attack and a soft tail, because the partials can decay on their own. You draw the spectrum, and three spacing models set where the partials sit.

It is polyphonic in depth: up to 16 notes, each with up to 5 unison voices, and most of its CV inputs take one value for each note. For hands-on control, connect the `POLY CV` output of [Spin](#spin) to `BANDS` and you have physical drawbars for the bands of the spectrum.

Onde Spectrale has 7 [factory presets](#factory-presets). It was inspired by the XAOC Devices Odessa hardware oscillator (an independent implementation, not affiliated with XAOC Devices).

Read the [Onde Spectrale manual](docs/ONDE_SPECTRALE_MANUAL.md). It starts with a bell in a few steps and has patch examples at the end.

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Onde Formantique

<p align="center"><img src="docs/screenshots/OndeFormantique.png" alt="Onde Formantique panel" height="420"></p>

<p align="center"><b>Four formants that sing</b><br><sub>48 HP · Oscillator · Up to 16 voices</sub></p>

Onde Formantique is a voice made of four formants. A formant is a short burst of a wave, and its frequency gives the sound a strong tone in that region. Put four together and the ear hears a vowel. One control sweeps the sound through A, E, I, O and U.

You can shape each formant on its own, switch bursts on and off in a pattern with the masks, and replace the built-in wave of a formant with an external signal. The manual ends with four patches to try: a vowel pad, a talking bass, an external carrier and a slow rhythm. The module plays up to 16 voices, and each voice has its own fundamental, its own four bursts and its own mask pattern.

Onde Formantique has 8 [factory presets](#factory-presets). The name comes from FOF synthesis (*fonction d'onde formantique*), a method from Xavier Rodet and his group at IRCAM. The module was inspired by the XAOC Devices Sofia hardware oscillator (an independent implementation, not affiliated with XAOC Devices).

Read the [Onde Formantique manual](docs/ONDE_FORMANTIQUE_MANUAL.md). Its first sound takes six steps.

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Orbitz

<p align="center"><img src="docs/screenshots/Orbitz.png" alt="Orbitz panel" height="420"></p>

<p align="center"><b>Random CV loops that close without a seam</b><br><sub>12 HP · Modulation · Up to 16 channels</sub></p>

A random source never repeats, and a looped random source usually jumps where the loop starts over. Orbitz gives you random movement that loops cleanly. It follows a circle through a smooth field of random values, and because a circle ends where it began, the curve has the same voltage and the same slope at both ends. You hear a modulation that comes around again, with no click or step at the loop point.

The dot on the display shows the current position. With `EVOLVE` at zero and the other knobs fixed, each pass gives the same curve, so a loop you like stays put, and its seed number brings it back later. Turn `EVOLVE` up and the loop slowly drifts into something new.

One Orbitz can also drive a whole patch. Set it to as many as 16 channels and every channel gets its own pattern, all locked to the same timing.

### Polyphony

Right-click Orbitz and select **Polyphony** to set 1–16 channels on the `CV` output. The default is one channel. Each channel has its own pattern, and all channels share the timing and the knob settings. For Clock, Reset and Phase, Orbitz reads only the first channel.

Right-click and select **Display channels** to choose what you see. **All channels** (default) draws each curve in a different color. Channel 1 uses the selected display color and has the moving dot. **First channel** hides the other curves. Both settings keep all output channels active. The top row shows the timing and seed for channel 1. The bottom row shows the selected voltage range and the active channel count. A change of the channel count keeps the existing patterns, and **New** changes all patterns together. Use a VCV Split module to send individual channels to different destinations.

### Seed CV and sample and hold

- **SEED CV** overrides the Seed knob and the New button, so a sequencer can call up patterns for you. The pointer takes the display color and follows the seed on channel 1. You cannot turn the knob while the cable is connected. Unplug it to restore the manual setting. Each millivolt selects one seed. For example, 5.285 V selects 5285. The limits are 0000 and 9999. A seed change can cause a voltage jump. It does not restart the loop.
- A mono seed cable keeps the channel count from the Polyphony menu. A polyphonic seed cable sets the channel count and supplies a seed for each channel. Each channel still has its own pattern, even with equal seed voltages. The display shows the first channel’s seed. Disconnect the cable to use the knob and menu settings again.
- **S&H** turns the smooth curve into steps. It holds the current value when you connect a cable, and each rising edge samples the curve again. A mono trigger samples all channels together. Polyphonic triggers sample each channel separately. When Reset and S&H arrive together, Orbitz applies Reset first.
- The dot continues to follow the curve while S&H holds the output. Disconnect S&H for continuous CV.

### Make a four-bar loop

1. Send one trigger every four bars to `RESET`. Leave `CLK` and `PHASE` empty.
2. Patch `CV` into a filter cutoff input. Start with a small modulation amount.
3. The display shows **LEARNING**. The output holds the first voltage until the second trigger arrives. Then the display shows the measured time and playback starts.
4. Press `NEW` to try another pattern. To recall one you like, use the seed number on the display and the same knob settings.

### Timing

Orbitz works out how long a loop is from whatever you connect:

| Connected input | Operation |
|---|---|
| None | `LENGTH` sets 1–128 seconds per loop. |
| `RESET` alone | Each pair of triggers sets the loop time. Playback continues if the triggers stop. |
| `CLK` | `LENGTH` sets 1–128 pulses per loop. For four bars of 4/4, use 16 with a quarter-note clock or 64 with a sixteenth-note clock. The first two pulses establish the tempo. If the clock stops, the output holds at the next pulse position. |
| `CLK` and `RESET` | Reset returns to the start. A pulse at the same time or the next clock pulse counts as the first beat. |
| `PHASE` | Overrides all timing inputs, and puts the playhead in your hands. A 0–10 V ramp plays one loop. A steady voltage holds the position. A falling ramp plays backward. |

For a smooth join, keep the trigger interval steady. An early reset, a sudden tempo change or a seed change can cause a jump. Use `PHASE` for continuous tempo changes.

### Shape and output

- **Density** sets the size of the circle. A larger circle usually gives more movement in each loop.
- **Detail** adds smaller variations. **Smooth** reduces those variations and slows the changes within the curve.
- **Seed** selects one of 10,000 fields. **New** selects a different seed.
- **Evolve** moves the circle through the field as the playhead advances, so the loop changes a little on every pass. Set it to zero to freeze the current curve. Initialize the module to clear the accumulated movement. Patches save the knob settings, not the playback position or the accumulated movement.
- Right-click and select **Output range**. The choices are 0–10 V, 0–5 V, 0–3 V, 0–2 V, 0–1 V, ±10 V, **±5 V** (default), ±3 V, ±2 V and ±1 V. A curve can use only part of the selected range.

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Bounce

<p align="center"><img src="docs/screenshots/Bounce.png" alt="Bounce panel" height="420"></p>

<p align="center"><b>A ball in a bowl, as a voltage</b><br><sub>6 HP · Modulation · Up to 16 balls</sub></p>

Drop a ball into a half-circle bowl and watch where it goes. That is the whole idea of Bounce (6 HP). The ball has no friction and loses no energy, so it bounces for ever, and the module sends its left-to-right position as a voltage on `X`. What you get is modulation with the logic of a real object in motion, and not the fixed shape of an LFO.

The start position sets the whole path, so a path you like is one you can have again. Leave `INITIAL` unplugged for a random start. Save the patch to keep that start for each channel, and when you reopen it, each ball begins its path again. With a cable in `INITIAL`, the incoming voltage sets the start.

One Bounce can hold up to 16 balls. Each one is a channel of the polyphonic `X` output with its own start position and its own path, which is enough for a chord, or for a separate modulation source for every voice of a polyphonic patch.

### Basic use

1. Patch `X` into a pitch or CV input, for example the `IN` of Quantizz.
2. Turn `SPEED` to set how fast the ball moves.
3. Patch a clock or a trigger into `S&H` to get a new held value at each pulse. Without a cable, `X` follows the ball all the time.
4. Send a voltage (0 V to 10 V) to `INITIAL` to choose the start position. Without a cable, the module picks a random start position.
5. Send a trigger to `RESET` to drop the ball again from its start position.
6. Right-click the module to set the output range.

### Display

| Line | Meaning |
|---|---|
| `POLY` | The number of channels at `X`. |
| `OUT` | The output range of `X` (for example `0–10 V`). |
| `INIT` | The start position of channel 1, from 0 to 10000. |

The three-line LCD sits above `SPEED` and `INITIAL`. Below them, `S&H` is on the left and `RESET` is on the right. Choose **Display color** to change the readout.

0 is the left rim of the bowl, 10000 is the right rim, and 5000 is the center.

A ball that starts at 5000 falls straight down and bounces straight back up. It stays in the center, so `X` does not change. Any other start position gives a more complex path.

### Knob

| Knob | Range | Function |
|---|---|---|
| `SPEED` | 0 to 100 | Speed of the ball. 0 stops the ball. Default: 10. |

`SPEED` has no CV input. At 10, the simulation runs at half of its natural speed. At 20, simulated time is the same as real time. At 100, the simulation runs five times faster. The ball follows the same path at every speed, so you can slow a path down or hurry it along without changing it.

The module calculates the ball in steps of 0.5 ms of simulated time. `X` changes 100 times each second for each unit of `SPEED`. At `SPEED` 10, that is 1000 times each second.

### Inputs and outputs

| Jack | Function |
|---|---|
| `INITIAL` | Start position. 0 V gives 0 and 10 V gives 10000. The module clamps other voltages to 0 V to 10 V. A new voltage drops the ball again from the new start position. The number of channels of this cable sets the number of balls. |
| `S&H` | A pulse (1 V or more) holds the position of the ball at that moment. `X` stays at that value until the next pulse. The ball keeps moving. When you connect a cable, the module holds the position at that moment. |
| `RESET` | A pulse (1 V or more) drops the ball again from its start position. |
| `X` | The position of the ball as a voltage. The range comes from the right-click menu. |

A mono cable at `S&H` or `RESET` controls all channels. A polyphonic cable controls each channel separately.

If an `S&H` pulse and a `RESET` pulse arrive at the same time, `X` gets the position of the new drop.

### Right-click menu

- **Output range**: the voltage range of `X`: 0–10 V, 0–5 V, 0–3 V, 0–2 V, 0–1 V, ±10 V, ±5 V, ±3 V, ±2 V, or ±1 V. Default: 0–10 V. The `Y` output of Bounce View uses the same range.
- **Polyphony (when Initial unpatched)**: 1 to 16 channels. The module uses this setting only when `INITIAL` has no cable.

The patch saves the range, polyphony, panel theme, and display color along with the random start positions.

### Polyphony

- With a cable at `INITIAL`, the module has as many channels as the cable. Each channel is a separate ball with its own start position.
- Without a cable at `INITIAL`, the **Polyphony** setting gives the number of channels. Each channel gets its own random start position.

### Repeat a path that you like

To repeat the path in the same patch, send a pulse to `RESET`. To take channel 1’s path to a different patch, copy its starting voltage like this:

1. Read the number at `INIT` on the display.
2. Divide it by 1000. For example, 4821 gives 4.821 V.
3. Send this voltage to `INITIAL`.
4. Send a pulse to `RESET` at the start of each phrase.

The ball then follows the same path each time. `INIT` shows only channel 1.

A voltage that changes fast at `INITIAL` (for example an audio-rate signal) drops the ball again and again, so the path never gets a chance to develop.

### Patch ideas

#### Random melody in a key

1. Patch a clock module into `S&H`.
2. Patch `X` into the `IN` of Quantizz.
3. Set the output range to 0–2 V. This gives two octaves.
4. Set `ROOT` and `SCALE` on Quantizz, for example Minor Pentatonic.
5. Connect `OUT` of Quantizz to the 1 V/oct input of a VCO.

Each clock pulse gives a new note of the scale.

#### Melody that repeats every bar

1. Make the patch above.
2. Send a constant voltage to `INITIAL` (for example 4.821 V).
3. Patch a clock with one pulse for each bar into `RESET`.
4. Use the same clock source for `S&H`.

The ball starts again at each bar, so the notes repeat. Change the voltage at `INITIAL` and you have a different melody.

#### Two parameters that drift together

1. Put Bounce View directly to the right of Bounce.
2. Set `SPEED` to about 5.
3. Do not connect `S&H`.
4. Patch `X` into the cutoff CV of a filter.
5. Patch `Y` of Bounce View into the level CV of a VCA, or into the pan CV of a mixer.

The two CVs move in a related way, because both come from one ball.

#### Chord from four balls

1. Right-click Bounce. Set **Polyphony (when Initial unpatched)** to 4.
2. Set the output range to 0–2 V.
3. Patch a mono clock into `S&H`.
4. Patch `X` into the `IN` of Quantizz.
5. Connect `OUT` of Quantizz to a polyphonic VCO.

The mono clock holds all four channels at the same moment, so each pulse gives a four-note chord of the scale.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| `X` does not change. | `SPEED` is 0, or the start position is near 5000. Turn up `SPEED`. Use a different start position. |
| The module has only one channel. | A mono cable is at `INITIAL`. The cable sets the number of channels, and the **Polyphony** menu has no effect. Use a polyphonic cable, or remove the cable. |
| An older patch opens with a different start position. | Older versions did not save random start positions. Save the patch again to keep the new positions. If you know the original `INIT` number, send that number divided by 1000 (in volts) to `INITIAL`. |
| The ball starts again and again. | The voltage at `INITIAL` is not steady. Each change of 1 mV or more drops the ball. Use a steady voltage, or a sample-and-hold module. |
| `S&H` does not give new values. | The pulse must go above 1 V, and then below 0.1 V before the next pulse. Check the level of the clock. |
| The melody is not the same at each bar. | The pulses for `RESET` and `S&H` come from different sources, or `SPEED` changed. Use one clock source for both. Keep `SPEED` constant. |
| `X` sounds stepped when I use it as audio. | `X` changes 100 times each second for each unit of `SPEED`. Use `X` as a CV, not as an audio signal. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Bounce View

<p align="center"><img src="docs/screenshots/BounceView.png" alt="Bounce View panel" height="420"></p>

<p align="center"><b>See the ball, and get its height and its hits</b><br><sub>6 HP · Expander for Bounce</sub></p>

Bounce on its own gives you a voltage and leaves the ball to your imagination. Bounce View (6 HP) is the window: it shows the ball and its path in the bowl. It also turns the same ball into two more signals. `Y` gives the height of the ball, and `HIT` gives a pulse at each bounce, so one ball can supply two related CVs and a rhythm.

Put Bounce View directly to the right of Bounce. The two modules must touch. Bounce View has no inputs: it gets all its data from Bounce, and it follows however many balls Bounce has, with one channel of `Y` and `HIT` for each.

### Basic use

1. Put Bounce View directly to the right of Bounce. The display shows the ball and its path.
2. Turn `SMOOTH` up to smooth both `X` (on Bounce) and `Y` (on Bounce View).
3. Patch `Y` or `HIT` into other modules.
4. Right-click the module to select **Channel shown** (when Bounce has more than one channel) or **Display color**.

### Display

The display shows the bowl as a half circle. The picture is turned by 90 degrees to fit the narrow panel, which puts the bottom of the bowl on the left, so the ball falls to the left. Only the picture is turned. The motion of the ball is the same.

The ball, its trail, and the bowl use Bounce View’s **Display color**, so you can give Bounce’s text and Bounce View’s animation different colors. The ball is a bright dot with a glow. The trail behind it fades over the last four bounces. The trail starts again when you change **Channel shown**, or when the ball drops again (a `RESET` pulse, or a new voltage at `INITIAL`).

`CH` and a number at the top left of the display tell you which channel you are looking at.

When no Bounce is at the left, the display shows the empty bowl without the ball.

### Knob

| Knob | Range | Function |
|---|---|---|
| `SMOOTH` | 0 to 100 % | Smooths both the `X` output on Bounce and the `Y` output on Bounce View (2-pole low-pass with automatic range compensation; 0 % = off, 100 % = 2.5 s). Default: 0 %. |

`SMOOTH` does not change `HIT` or the display. If you take Bounce View away from Bounce, smoothing on `X` turns off.

### Inputs and outputs

| Jack | Function |
|---|---|
| `Y` | Height of the ball. The rim of the bowl is the top of the range, and the bottom of the bowl is the bottom of the range. The range is the same as the range of `X` on Bounce. It has the same number of channels as Bounce. |
| `HIT` | A 10 V pulse of 1 ms each time the ball hits the wall of the bowl. It has the same number of channels as Bounce. |

A hit counts only when the ball hits the wall with a speed of 0.1 or more (in the units of the simulation). A ball near the rim makes many very small hops, and these hops give no pulses.

Without Bounce at the left, both outputs have one channel at 0 V.

### Right-click menu

- **Channel shown**: 1 to 16 (default: 1). The channel that the display shows. If it is higher than the number of channels of Bounce, the display shows the last channel. It does not change the outputs.
- **Display color**: the color of the display: **Green** (default), **Amber**, **Cyan**, **Magenta**, **White**, or **Red**.

### Patch ideas

#### Drum triggers from the bounces

1. Put Bounce View to the right of Bounce.
2. Set `SPEED` on Bounce to about 40.
3. Patch `HIT` into the trigger input of a drum module.

Each bounce makes one hit. The rhythm is not regular, which is the point: it speeds up and slows down the way a real bouncing object does. Increase `SPEED` to make the hits faster.

#### Accent from the height

1. Patch `HIT` into an envelope generator.
2. Patch `Y` into the level CV of a VCA after the envelope.
3. Set the output range on Bounce to 0–10 V.

A bounce near the rim gives a louder hit than a bounce near the bottom.

#### One ball for each drum

1. Set **Polyphony (when Initial unpatched)** on Bounce to 4.
2. Patch `HIT` into a polyphonic envelope, or split it into four cables for four drums.
3. Right-click Bounce View and change **Channel shown** to see each ball on the display.

Each ball has its own `HIT` channel, so four balls give you four independent rhythms.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The display has no ball. `Y` and `HIT` are 0 V. | Bounce is not directly at the left. Move Bounce View so that the two modules touch. No other module can be between them. |
| `HIT` gives fewer pulses than I expect. | Very small hops near the rim do not count. Also, `SPEED` on Bounce can be 0. |
| **Channel shown** does not change the picture. | Bounce has one channel. Increase the number of channels on Bounce with a polyphonic cable at `INITIAL`, or with the **Polyphony** menu. |
| The trail is short, or it disappears. | The trail shows only the last four bounces. It starts again when you change **Channel shown** or when the ball drops again. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Quantizz

<p align="center"><img src="docs/screenshots/Quantizz.png" alt="Quantizz panel" height="420"></p>

<p align="center"><b>Quantizer that transposes in the key</b><br><sub>8 HP · Up to 16 channels</sub></p>

Quantizz is a 1 V/oct quantizer (8 HP) that thinks in scale degrees. It has 35 scales, plus a custom scale that you make by clicking keys on the display. Its transposition counts degrees of the scale and not semitones, so a line that you move up by two steps is still in the key. That turns one knob and one CV input into harmonies, chords and walking lines.

It needs no clock, and it handles up to 16 channels. Send it a polyphonic cable and it quantizes the whole chord, and a polyphonic CV can transpose each voice by its own amount.

Add the Quantizz Convert expander and the module changes its job: it converts notes from one scale to a different scale (see "Quantizz Convert" below).

### Basic use

1. Patch a pitch voltage into `IN`.
2. Set `ROOT` and `SCALE`.
3. `OUT` gives the nearest note of the scale. If two notes are at the same distance, the module uses the lower note.

### Display

The display shows the root, the scale, and the number of notes of the scale. `TR` is the setting of the `TRANS` knob.

The small keyboard shows one octave, from C to B: C#, D#, F#, G#, and A# in the top row, and C, D, E, F, G, A, and B in the bottom row. The notes of the scale light up in the selected display color. The first note is white with a dark center mark, so you can still find it when **White** is selected. Click a key to add or remove that note (see "Custom scale" below).

The first line shows `QUANTIZE`. While a Quantizz Convert is connected, it shows `ORIGINAL`, and the name above the knobs changes in the same way.

### Custom scale

The keyboard on the display is also an editor. Click a key to add a note to the scale or to remove it.

- If the new set of notes is one of the 35 scales (with the root of the `ROOT` knob), the `SCALE` knob goes to that scale and the display shows its name.
- If not, the `SCALE` knob goes to its last position, `Custom`. The display shows `CUSTOM` and the number of notes. It shows no root and no scale name.

Example: `ROOT` is C and `SCALE` is Major. Click B to remove it, then click A#. The notes are now C Mixolydian, and the display shows `Mixolydian`. Click E to remove it. No scale of the list has these notes, so the display shows `CUSTOM`.

More about the custom scale:

- A custom scale can have 1 to 12 notes. You cannot remove the last note.
- A custom scale does not need the root. You can remove the note of the `ROOT` knob.
- `ROOT` moves a custom scale up or down, the same as it moves a scale of the list. To keep your notes where they are, leave `ROOT` alone.
- The white key is degree 1: the first note at or above the note of the `ROOT` knob. This matters only for Quantizz Convert.
- The module has one custom scale. It stays in memory while you use a scale of the list. Turn `SCALE` fully clockwise to get it back. A click on a key while a scale of the list is in use starts a new custom scale from that scale.
- Before the first click, the custom scale has all 12 notes.
- Undo (Ctrl+Z, or Cmd+Z on a Mac) reverses a click.

To save a custom scale:

- Rack saves it with the patch.
- To use it in other patches, right-click the module and select `Preset` → `Save as`. The preset contains the knobs and the custom scale.

### Knobs, inputs, and outputs

| Control | Range | Function |
|---|---|---|
| `ROOT` | C to B | The root of the scale. |
| `SCALE` | 35 scales and `Custom` | The scale. See the table below. The last position is the custom scale. |
| `TRANS` | -7 to 7 | Transpose, in degrees of the scale at the output. The module transposes after it quantizes or converts. |
| `CV` | | Adds to `TRANS`. 1 V is 1 degree. The module rounds the voltage to a full degree. The sum of the knob and the voltage stays in -7 to +7. |
| `IN` | | Pitch input (1 V/oct). The number of channels of this cable sets the number of channels of `OUT`. |
| `OUT` | | Pitch output (1 V/oct). |

A transposition carries into the next octave when it has to. So +7 degrees is one octave in a scale with seven notes, and +5 degrees is one octave in a scale with five notes.

A `CV` cable with one channel goes to all voices. With a polyphonic cable, channel N changes voice N. A voice with no channel gets no transposition from the voltage.

Right-click the module for menus with the names of the roots and the scales.

When you bypass the module, `IN` goes directly to `OUT`. A voltage that is not a number gives 0 V.

### Patch ideas

#### Random notes in a key

1. Patch a noise or random source into the input of a sample-and-hold module. Patch a clock into its trigger.
2. Attenuate the output to a range of about 3 V.
3. Patch it into `IN` of Quantizz.
4. Set `ROOT` and `SCALE`, for example Minor Pentatonic.
5. Connect `OUT` to the 1 V/oct input of a VCO.

Each clock pulse gives a new note of the scale.

#### A harmony a third above

1. Send a sequencer to two Quantizz modules.
2. Set the same `ROOT` and `SCALE` on both. Use a scale with 7 notes, for example Major.
3. Set `TRANS` on the second module to +2.
4. Connect the two outputs to two VCOs.

In a scale with 7 notes, +2 degrees is a third. The second voice stays in the key, major third or minor third as the scale requires.

#### Chord from one note

1. Send one pitch to three inputs of a merge module. Connect the three-channel cable to `IN`.
2. Send 0 V, 2 V, and 4 V to three inputs of a second merge module. Connect its output to `CV`.
3. Connect `OUT` to a polyphonic VCO.

Channel N of `CV` changes voice N. The three voices play degrees 1, 3, and 5 of the scale, counted from the input note, so every note you play becomes a triad that fits the key.

#### Walk up and down the scale

1. Patch a steady pitch (for example from a MIDI-CV module) into `IN`.
2. Patch a slow triangle LFO with a range of about ±3 V into `CV`.
3. Connect `OUT` to a VCO.

The module rounds `CV` to whole degrees. The output moves in steps up and down the scale, up to 3 degrees on each side of the note.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The module does not quantize. The display shows `ORIGINAL`. | A Quantizz Convert is at the right, and it is not bypassed. The module converts and does not quantize. Bypass Quantizz Convert or move it away. |
| `CV` has no effect. | The module rounds `CV` to whole degrees. A voltage of less than 0.5 V gives no step. Use 1 V for each degree. |
| The display shows `TR +0`, but the pitch moves. | `TR` shows only the `TRANS` knob. The `CV` input adds to it. |
| The output is a different note from the one that I expect. | The module uses the nearest note of the scale. If two notes are at the same distance, it uses the lower note. Check `ROOT` and `SCALE`. |
| The notes of my custom scale moved. | You turned `ROOT`. It moves all the notes of the scale. Turn it back, or use undo. |
| The display shows `CUSTOM`, but my notes are a scale of the list. | The module compares the notes with the root of the `ROOT` knob only. For example, D E F# G A B C# is D Major, but with `ROOT` at C it is a custom scale. Set `ROOT` to the root of the scale. |
| My custom scale is gone. | A click on a key while a scale of the list was in use replaced it. Use undo. To keep a custom scale, save it as a preset. |
| Only some voices of a polyphonic cable change with `CV`. | A polyphonic `CV` cable with fewer channels than `IN` gives no transposition to the other voices. Use a cable with the same number of channels, or a mono cable. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Quantizz Convert

<p align="center"><img src="docs/screenshots/QuantizzConvert.png" alt="Quantizz with Quantizz Convert" height="420"></p>
<p align="center"><em>Quantizz (left) with Quantizz Convert (right)</em></p>

<p align="center"><b>Play the same tune in a different scale</b><br><sub>8 HP · Expander for Quantizz</sub></p>

A quantizer pulls each note to the nearest note of a scale. Quantizz Convert does something more musical: it takes a melody that is already in one scale and plays it in a different scale, degree for degree. The second note of the old scale becomes the second note of the new one, the fifth becomes the fifth, and so on. The shape of the tune stays. Its mood changes. A major tune turns minor, or an F Major Pentatonic riff becomes A Minor Pentatonic, and you didn't touch the sequencer. Or connect a MIDI keyboard, play only the white keys, and land in any seven-note scale you choose (see the [patch idea](#patch-idea-play-any-scale-on-the-white-keys)).

Quantizz Convert (panel name: `convert`) is an expander for Quantizz (8 HP). Put it directly to the right of Quantizz. Like Quantizz, it works on every channel of a polyphonic cable, so it converts chords as well as single lines.

While it is there, Quantizz does not quantize. It converts:

- `ROOT` and `SCALE` on Quantizz give the **original** scale. This is the scale of the notes at `IN`.
- `ROOT` and `SCALE` on Quantizz Convert give the **target** scale.
- Each degree of the original scale becomes the same degree of the target scale.

Example: the original is C Minor and the target is F Major. Then C D D# F G G# A# becomes F G A A# C D E.

To make Quantizz quantize again, bypass Quantizz Convert or move it away. The knobs keep their settings, so you can switch between the two jobs.

### What the module does with the notes

- The input must already be in the original scale. A note that is not in the original scale goes to the output with no change. The module does not quantize it, and it gets no transposition.
- The module adds the interval of each degree to the input voltage. It does not snap the voltage to an exact note, so a small tuning offset at the input (less than 0.1 cent) is still there at the output.
- The notes stay in the same order, so the melody keeps its contour. In the example above, C, D, and E of the target are in the next octave.
- `TRANS` and `CV` on Quantizz transpose in degrees of the target scale.

### The two scales must have the same number of notes

Degree-for-degree conversion only makes sense when every degree has a partner. So the `SCALE` knob of Quantizz Convert goes only to scales with the same number of notes as the original scale. In the right-click menu, the other scales are not available. For example, F Major Pentatonic can become A Minor Pentatonic (five notes each), but not D Dorian (seven notes).

The two counts can still come apart in two ways: you change the original scale on Quantizz, or you click keys on the display of Quantizz Convert. While they differ:

- The display of Quantizz Convert shows `NEED n NOTES` in orange, where n is the number of notes of the original scale.
- Quantizz uses the original scale as the target scale, with the target root. The `MAP` display shows this.
- The knob and the display of Quantizz Convert keep the target scale that you set. It comes back into use as soon as the number of notes agrees.

When Quantizz Convert is not connected to a Quantizz, its `SCALE` knob has no limits.

### Custom scales

The original scale and the target scale can each be a custom scale, so you are not limited to the 35 scales of the list. Click the keys on the display of Quantizz for the original scale, and on the display of Quantizz Convert for the target scale. The rules are the same as in "Custom scale" of Quantizz, and each module saves its own custom scale.

To make a custom target scale, add and remove notes until the orange `NEED n NOTES` goes off. For a moment or two along the way, the number of notes is different and Quantizz uses the original scale, so the pitch can change briefly while you click.

Degree 1 of a custom scale is the first note at or above the note of its `ROOT` knob. The white key shows it. The `MAP` display shows which note goes to which note.

### Displays

The top display shows the root, the scale, and the keyboard of the target scale, the same as on Quantizz. Click a key to add or remove a note.

The `MAP` display spells out the conversion. It has one line for each degree: the number of the degree, the note of the original scale, the note of the target scale, and the change in semitones. If no Quantizz is connected, it shows `NO QUANTIZZ`.

### Patch idea: a major tune becomes a minor tune

1. Put Quantizz Convert directly to the right of Quantizz.
2. Set `ROOT` to C and `SCALE` to Major on Quantizz.
3. Set `ROOT` to C and `SCALE` to Minor on Quantizz Convert.
4. Connect a sequencer that plays only notes of C Major to `IN` of Quantizz.

Each degree of C Major becomes the same degree of C Minor. The sequence is the one you wrote, and now it is a minor tune. Turn `SCALE` on Quantizz Convert to hear it in the other seven-note scales.

### Patch idea: play any scale on the white keys

You don't need piano training to play in D Dorian or F# Harmonic Minor. Play only the white keys of a MIDI keyboard and let Quantizz Convert put each one on the right note. The white keys are the seven notes of C Major, so every seven-note scale has one note for each of them, degree for degree.

1. Put Quantizz Convert directly to the right of Quantizz.
2. Set `ROOT` to C and `SCALE` to Major on Quantizz. This is the scale of the white keys.
3. Set `ROOT` and `SCALE` on Quantizz Convert to the scale you want to play in. Choose any scale with seven notes, or make a custom scale with seven notes.
4. Connect the pitch output of a MIDI module (for example VCV MIDI to CV) to `IN` of Quantizz.
5. Connect `OUT` of Quantizz to the pitch input of your voice, and connect the gate of the MIDI module to the voice as usual.
6. Play the white keys.

The C key now plays the root of your scale, the D key plays its second note, and so on up the keyboard. Steps, skips and chord shapes that you know on the white keys keep their shape in the new scale. Change `ROOT` or `SCALE` on Quantizz Convert and the same fingers play in a new key.

- It works for chords too. With a polyphonic cable from the MIDI module, each voice is converted.
- A black key is not in C Major, so it goes through with no change. Stay on the white keys.
- If you use pitch bend, add it to the pitch after Quantizz. A note that is bent before Quantizz is off the scale, and it is not converted.
- The `MAP` display shows which white key plays which note.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The pitch does not change. | A note changes only if it is in the original scale and in tune within 0.1 cent. A note outside the scale, a note with glide or pitch bend, or a wrong `ROOT` on Quantizz goes through with no change. Quantize the input first. |
| The `MAP` display shows `NO QUANTIZZ`. | Quantizz is not directly at the left, or Quantizz Convert is bypassed. Put the modules side by side and remove the bypass. |
| `SCALE` does not go to the scale that I want. | Only scales with the same number of notes as the original scale are available. Change the original scale on Quantizz, or select a different target scale. |
| The display shows `NEED n NOTES`, and the notes do not change as the target scale says. | The target scale does not have the same number of notes as the original scale, so Quantizz does not use it. Add or remove notes on the display, select a different target scale, or change the original scale. |
| `SCALE` does not go to `Custom`. | The custom target scale does not have the same number of notes as the original scale. Before the first click it has 12 notes. Click keys on the display to make it. |
| Quantizz still quantizes. | Quantizz Convert is not directly to the right of Quantizz, or it is bypassed. Put it directly to the right of Quantizz. |

### Scales of Quantizz and Quantizz Convert

Both modules share the same 35 scales. Offsets are semitones above the root in 12-tone equal temperament, matching Ableton Live's factory Scale presets. Melodic Minor uses the ascending form. The Japanese and Pelog scales use those presets' 12-TET representations.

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

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Growl

<p align="center"><img src="docs/screenshots/Growl.png" alt="Growl panel" height="420"></p>

<p align="center"><b>Distortion with twelve waveshaper curves</b><br><sub>8 HP · Up to 16 voices</sub></p>

Growl is a distortion built around one waveshaper (8 HP). A waveshaper bends the wave along a curve, and here you choose that curve from a list of twelve, from a smooth sine clip to a wavefolder to a curve that breaks into moving pieces. The display draws the curve in use, so you see what each knob does to it while you listen.

The layout is short and clear. `DRIVE` and `TONE` prepare the signal, `AMOUNT` and `BIAS` control the curve, and `MIX` blends the result with the clean signal. A small punch compressor sits after the curve for when you want the distorted sound to hit harder.

Growl is polyphonic. Each channel of a polyphonic cable at `IN` is its own voice, up to 16, so a chord distorts note by note and not as one mixed signal. The CV inputs are polyphonic too, so each voice can have its own drive, tone or amount.

**Credit:** Inspired by the Single routing stage (Drive, Tone, Amount, Bias, and Dry/Wet) of Ableton Live 12's [Roar](https://www.ableton.com/en/packs/roar/) effect (independent implementation; not affiliated with Ableton).

### Basic use

1. Patch a sound source into `IN` and send `OUT` to your mixer.
2. Click the display and pick a curve from the list.
3. Turn `AMOUNT` up. Watch the display to see how the curve changes.
4. Use `DRIVE` to push more level into the curve, and `MIX` to bring some of the clean signal back.

The signal runs through the module in this order: `IN` → `DRIVE` → `TONE` → curve (`AMOUNT`, `BIAS`) → compressor (`COMP`) → `MIX` → `OUT`.

### Display

The display shows the curve in use. The input level runs from left (−7.5 V) to right (+7.5 V), and the output level runs from bottom to top. A straight diagonal line through the center means the signal passes with no change.

The faint vertical line marks the input with no signal. The white dot on it is the point of the curve where the signal rests. `BIAS` slides the curve left or right, so the dot moves along the curve.

With Noise, the line shows the noise for a 5 V signal. With Shards, the curve never stops moving.

What you see is the curve of voice 1, with the CV voltages included. Click the display to select a curve. The name of the curve is below the plot.

### Knobs

| Knob | Range | Function |
|---|---|---|
| `DRIVE` | −24 dB to +24 dB | Level of the signal before `TONE` and the curve. More level means more distortion. Default: 0 dB. |
| `TONE` | −100 % to +100 % | Tilt filter before the curve. Above 0 %, the highs get louder and the lows get quieter (9 dB each at 100 %), so the curve distorts the highs more. Below 0 %, it works the other way. At 0 %, the filter is off. Default: 0 %. |
| `HZ` | 80 Hz to 2000 Hz | The frequency where `TONE` divides the lows from the highs. It does nothing while `TONE` is at 0 %, and very little while the switch shows `EQ OFF` (see below). This is not a filter cutoff. Default: 180 Hz. |
| `AMOUNT` | 0 % to 100 % | How much the curve changes the signal. It does something different on each curve (see the table below). Default: 0 %. |
| `BIAS` | −100 % to +100 % | Moves the signal up or down on the curve, so the top half and the bottom half of the wave get different shapes. This adds even harmonics. Near the two ends, a 5 V signal sits fully on the flat part of some curves, so the sound stops. Default: 0 %. |
| `MIX` | 0 % to 100 % | Dry/wet. 0 % is the clean signal only. 100 % is the effect only. Default: 100 %. |

Each knob has a CV input below it. The voltage adds to the knob: 10 V moves the value through the full range of the knob, and a negative voltage lowers it. With a polyphonic cable, each voice gets its own value.

While a cable is connected to a CV input, marks around the knob show the modulation, the same way they do on Hosking and Impulse. The marks show voice 1.

### Switches

Two small displays sit below the knobs. Click one to change its setting.

**`EQ ON` / `EQ OFF`** (tone compensation, on in a new module). This switch decides what `TONE` and `HZ` do:

- `EQ ON`: a second tilt filter comes after the curve, and it is the mirror of `TONE`. `TONE` now chooses which part of the sound gets more distortion, and `HZ` sets where that part starts. For example, with `TONE` above 0 %, the sound below `HZ` stays cleaner and the sound above it distorts more. `HZ` has a clear effect on the sound.
- `EQ OFF`: `TONE` is only an equalizer before the curve. It changes the tone and the level that go into the curve. The curve evens the level out again, so `HZ` has only a small effect.

With `EQ ON`, the level of the output also changes when you turn `TONE` or `HZ`.

**`ACTIVE` / `BYPASS`**. In bypass, `OUT` gives the clean signal, the same as `MIX` at 0 %, and the curve in the display goes dim. The change takes 10 ms, so the switch makes no click. The `MIX` knob keeps its setting.

### Compressor

The small `COMP` knob between `IN` and `OUT` controls a punch compressor. It comes after the curve and before `MIX`, so `MIX` blends the compressed effect with the clean signal. At 0 % (default) the compressor is off.

- Turn `COMP` up to compress more. The threshold drops by up to 24 dB, and the ratio goes from 4:1 to 8:1.
- The attack is fast (6 ms) and the release is short (35 ms). The start of each note comes through, and the body of the sound gets louder.
- The knee is soft (10 dB), so the compression comes in gradually.
- Makeup gain is automatic. It gives back most of the level that the compressor takes away.
- Above 8 V, a soft limit rounds the peaks. The compressed signal stays below 10 V.
- The compressor fades in over the first 5 % of the knob, so going from off to on is gradual.

While `COMP` is above 0 %, a thin bar at the right edge of the display shows the gain reduction. The bar grows down from the top, and its full height is 18 dB. With a polyphonic signal, the bar shows the voice with the most reduction.

### Curves

Most curves start to clip at 5 V. A quiet signal gets less distortion than a loud one, so use `DRIVE` to set the level.

| Curve | Sound | Function of `AMOUNT` |
|---|---|---|
| Soft sine | Smooth clip with the shape of a sine wave. | Gain before the curve, 0 dB to 36 dB. |
| Hard clip | Flat cut at 5 V. Harsh. | Gain before the curve, 0 dB to 36 dB. |
| Bit crush | Fewer bits, so the wave has steps. | Number of bits: 12 at 0 % (almost no change), 8 at 25 %, 5 at 50 %, 1 at 100 %. |
| Diode | Clip that flattens slowly, with softer highs. | Gain before the curve, 0 dB to 36 dB. |
| Tube | The top half of the wave clips at a lower level than the bottom half. | Gain before the curve, 0 dB to 36 dB. |
| Half rectify | Keeps only the top half of the wave. | Gain before the curve, 0 dB to 18 dB. |
| Full rectify | Flips the bottom half of the wave up. A simple wave goes up one octave. | Gain before the curve, 0 dB to 18 dB. |
| Polynomial | Turns a 5 V sine wave into one of its harmonics. | The harmonic: 1 at 0 % (no change), 3 at 25 %, 5 at 50 %, 7 at 75 %, 9 at 100 %. Between two of these values, you get a mix of the two harmonics. |
| Fractal | A hard clip with triangle folds on its slope, in two sizes. Lots of highs. | Height of the folds. From 0 % to 50 %, the large folds come in. From 50 % to 100 %, the small folds grow to the same height. At 0 %, the curve is a hard clip. |
| Tri fold | Wavefolder: the wave folds back each time it reaches 5 V. | Number of folds (gain of 0 dB to 26 dB). |
| Noise | Adds a small quantity of noise to the signal, then a very soft clip. The noise follows the level of the signal, so there is no noise when there is no signal. | Level of the noise, and a gain of 0 dB to 40 dB. At 50 %, the noise is approximately 20 dB below the signal. |
| Shards | A hard clip with its slope cut into nine pieces. Each piece turns around its center at its own speed (0.5 Hz to 5 Hz). Where two pieces meet, the curve has a jump, so the wave breaks apart and the sound keeps changing. | How far the pieces turn, and a gain of 0 dB to 20 dB. At 0 %, the curve is a hard clip that does not move. |

With Noise and Shards, each voice is different. That is worth using: two voices on a polyphonic cable give a wide stereo sound if you send them left and right.

### Inputs and outputs

| Jack | Function |
|---|---|
| CV (six, below the knobs) | CV for the knob above. See above. |
| `IN` | Audio input. Each channel of a polyphonic cable is one voice (1 to 16). |
| `COMP` (small knob between `IN` and `OUT`) | Punch compressor after the curve. See [Compressor](#compressor). It has no CV input. |
| `OUT` | Audio output, with the same number of channels as `IN`. The effect signal stops at ±12 V. |

### Notes

- When you bypass the module with the Rack menu (not with the switch on the panel), `IN` goes directly to `OUT` with no delay. This change is immediate, so it can make a click.
- The module calculates the curve at four times the sample rate of Rack. This reduces aliasing, the false tones that distortion makes at high frequencies.
- The delay from `IN` to `OUT` is 16 samples (0.33 ms at 48 kHz). The clean signal of `MIX` has the same delay, so the mix has no phase error.
- A filter removes DC (a constant voltage) from the effect signal. Because of this, Growl is for audio and not for slow control voltages.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The effect does nothing. | The switch below the knobs shows `BYPASS`. Click it. |
| `HZ` does almost nothing. | `TONE` is near 0 %, or the switch shows `EQ OFF`. Turn `TONE` away from the center and set the switch to `EQ ON`. |
| No sound. | `BIAS` is near one of its ends. Turn `BIAS` nearer to the center, or increase `DRIVE`. |
| The effect is very small. | The signal is too quiet for the curve. Increase `DRIVE` or `AMOUNT`. |
| The output is much louder than the input. | The gain of `AMOUNT` brings a quiet signal up to the clip level. Lower the level after the module, or turn `MIX` down. |
| Polynomial does not give a clean harmonic. | The input must be a sine wave with a peak of 5 V. Set the level with `DRIVE`. |
| Full rectify gets thin at a high `AMOUNT`. | With a lot of gain, the rectified wave is almost flat. Turn `AMOUNT` or `DRIVE` down. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Haas

<p align="center"><img src="docs/screenshots/Haas.png" alt="Haas panel" height="420"></p>

<p align="center"><b>Haas effect: mono to wide stereo, and a chorus that stays centered</b><br><sub>4 HP · Up to 16 voices</sub></p>

Haas turns a mono sound into a wide stereo sound in 4 HP. `L` gives the input with no change, and `R` gives the input after a short delay. When that delay is approximately 1 ms to 35 ms, your ear hears one wide sound that seems to come from the `L` side. This is the Haas effect, also known as the precedence effect. With a longer delay, you start to hear the delayed sound as a separate echo.

The usual Haas trick has a cost: the sound leans to one side. Haas has a way around it. Patch a polyphonic CV into `CV` with a mono sound at `IN`, and the module makes one delayed copy of the input for each CV channel, alternating between the two sides and corrected in level. Mixed down, that is a wide, chorus-like sound that stays in the center. With a polyphonic input, each voice gets its own delay instead. The Polyphony part of this section has the details.

### Basic use

1. Patch a mono sound source into `IN`.
2. Connect `L` to the left input of your mixer and `R` to the right input.
3. Turn `DELAY`. A good place to start is approximately 10 ms to 25 ms.

To make the sound seem to come from the right side, swap the two cables at the mixer.

### Display

The display shows the delay in use, in ms. This is the `DELAY` knob plus the CV (voice 1).

### Knobs

| Knob | Range | Function |
|---|---|---|
| `DELAY` | 0 ms to 50 ms | Delay of `R` after `L`. At 0 ms, `L` and `R` are the same. The usual Haas range is approximately 5 ms to 35 ms. Above approximately 35 ms, the delayed sound starts to become an echo. Default: 20 ms. |
| CV depth (small knob at the left of `CV`) | 0 % to 100 % | Sets how much the `CV` input changes the delay. At 100 %, 10 V adds 50 ms (1 V adds 5 ms), and a negative voltage makes the delay shorter. At 0 %, the CV has no effect. Default: 0 %, so turn it up after you connect a cable. |

### Inputs and outputs

| Jack | Function |
|---|---|
| `CV` | Delay CV. The voltage, multiplied by the CV depth, adds to `DELAY`. The total stays in the range 0 ms to 50 ms. With a polyphonic cable, each voice gets its own delay. While a cable is connected, marks around `DELAY` show the modulation (voice 1). |
| `IN` | Audio input. Each channel of a polyphonic cable is one voice (1 to 16). |
| `L` | The input with no delay. |
| `R` | The input after the delay. |

### Polyphony

What Haas does with polyphony depends on which cable is polyphonic. The third row is the one to try first.

| `IN` | `CV` | Voices at `L` and `R` |
|---|---|---|
| Mono | Mono or no cable | 1 |
| Mono | Polyphonic, N channels, CV depth at 0 % | 1. At 0 %, the CV has no effect. |
| Mono | Polyphonic, N channels, CV depth above 0 % | N copies of `IN`, each at 1/N of the level, with the delay of its CV channel. The copies spread across both sides: on channels 1, 3, 5, … `R` is delayed and `L` is dry; on channels 2, 4, 6, … `L` is delayed and `R` is dry. When a mixer adds the channels of `L` and of `R` together, you get a wide, chorus-like sound that stays in the center. |
| Polyphonic, N channels | Mono or no cable | N, all with the same delay. |
| Polyphonic, N channels | Polyphonic | N. Voice 1 uses CV channel 1, voice 2 uses CV channel 2, and so on. A voice with no CV channel uses only the `DELAY` knob. |

With a mono CV, or with a polyphonic `IN`, `L` is never delayed and the sound moves to the `L` side. That is the normal Haas effect.

The copies of a mono input need some help with level. Copies with different delays partly cancel when a mixer adds them, which would make the chorus quieter than the dry sound. So for each side, Haas compares the level of the sum of the copies with the level that the copies would have if they were in phase, over about 30 ms, and raises that side until the two are the same (at most √N, for example +9 dB for 8 copies). The two levels come from the same samples, so a new note does not cause a jump in level. This correction is right for a mixer that adds the channels together. If you use only some of the channels, they are louder than 1/N.

To hear all voices in stereo, use a mixer that adds the channels of a polyphonic cable together (for example VCV Mix). Connect `L` to its left input and `R` to its right input.

### Notes

- When the delay changes, it glides to the new value in approximately 10 ms, so a fast turn of the knob or a step in the CV makes no click. For that short time the pitch of `R` bends, as it does on a tape delay. You can use this: a slow LFO at `CV` gives a soft chorus movement on `R`.
- If you mix `L` and `R` to mono, some frequencies cancel (a comb filter). This is a property of the Haas effect itself. Use a shorter delay if the mono sound matters.
- When you bypass the module with the Rack menu, `IN` goes to `L` and to `R` with no delay.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| I hear an echo, not a wide sound. | The delay is too long. Turn `DELAY` below approximately 35 ms. |
| The sound is not wide. | The delay is 0 ms, or a negative CV pulls it down to 0 ms. Look at the display. |
| The sound is thin in mono. | See the note on the comb filter above. |
| The CV does nothing. | The CV depth knob is at 0 % (the default). Turn it up. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Squish

<p align="center"><img src="docs/screenshots/Squish.png" alt="Squish compressor with the Dark panel and Green display" height="420"></p>

<p align="center"><b>Compressor with sidechain, parallel mix and a detector for each channel</b><br><sub>8 HP · Up to 16 channels</sub></p>

Squish is a compressor (8 HP) that shows you what it is doing. A compressor makes the loud parts of a sound quieter: Squish measures the level of the signal and lowers the gain when the level is above `THRESH`. The ratio in the right-click menu sets how far the gain goes down, `MAKEUP` brings the level back up, and `MIX` blends the compressed sound with the clean sound. The display draws the curve, a dot for the level right now, and a gain-reduction bar for each channel.

It is also a polyphonic compressor. Send it up to 16 channels and each one gets its own detector and its own gain reduction. You decide which channels move together: a stereo pair, pairs all the way up, every channel as one, or none at all. The sidechain input is polyphonic in the same way.

Squish measures the level as an RMS value (a type of average level). The detector is "feed-forward": it looks at the input, not at the output. Squish has no look-ahead and no delay, so the clean signal and the compressed signal stay in time with each other, which is what makes the parallel mix work cleanly.

### Basic use

1. Patch a sound source into `IN` and send `OUT` to your mixer.
2. Turn `THRESH` down until the display shows gain reduction. The numbers under the bars on the right show how many dB Squish removes.
3. Turn `MAKEUP` up until the level is the same as it was before.
4. Click `ACTIVE` to select `BYPASS`. Listen. Click it again to go back.
5. Turn `MIX` down to blend some of the clean sound back in (parallel compression).

The signal runs through the module in this order: `IN` → gain reduction → `MAKEUP` → `MIX` → `OUT`.

### Display

The display has three parts.

**Transfer curve (left).** The curve shows how Squish changes the level. The input level runs from left (−42 dB) to right (0 dB), and the output level runs from bottom to top over the same range. The faint diagonal line is the curve with no compression. The bright curve leaves the diagonal at the threshold and goes flatter. A flatter curve means a higher ratio. The curve follows `THRESH`, **Ratio**, and **Knee**.

- The white dot sits at the threshold, on the curve.
- The small bright dot is the level that Squish measures right now. It moves along the curve and shows the loudest channel. It disappears when the level is below approximately −41.5 dB, when there is no cable at `IN`, or in bypass.
- The curve does not show `MAKEUP` or `MIX`.

**Gain-reduction meter (right).** Each channel at `IN` has one bar. The bars hang down from the top, and a longer bar means more gain reduction. The faint lines are at 0 dB, −6 dB, and −12 dB. The bottom of the meter is at −18 dB, and a bar stops there. With a mono signal, there is one wide bar. With a polyphonic signal, the bars get thinner as the channel count goes up. Under the bars, a number shows the largest gain reduction of all channels, for example `-7.2dB`. The number is dim when it is 0.0 dB. In bypass, `BYPASS` replaces the number, and the curve is dim.

**Status line (bottom).** The status line has three items:

| Item | Meaning |
|---|---|
| Left: `4CH`, `1CH`, and so on, or `--` | The number of channels at `IN`. `--` means that no cable is connected to `IN`. |
| Center: for example `4:1 SOFT` | The **Ratio** and the **Knee** in use. The ratio shows as `4:1`, `8:1`, `20:1`, or `LIM`. The knee shows as `SOFT` or `HARD`. |
| Right: for example `M100%` | The setting of `MIX`. |

The display uses the **Display color** that you select in the right-click menu. See [Common features](#common-features).

### Knobs

| Knob | Range | Function |
|---|---|---|
| `THRESH` | −40 dB to 0 dB | The level above which Squish lowers the gain. A lower value compresses more of the signal. 0 dB is 10 V, −6 dB is 5 V, −12 dB is approximately 2.5 V, −20 dB is 1 V, and −40 dB is 0.1 V. Default: −12 dB. |
| `MAKEUP` | 0 dB to 24 dB | Gain that Squish adds to the compressed signal, before `MIX`. Default: 0 dB. |
| `MIX` | 0 % to 100 % | Blend of the clean signal and the compressed signal (with `MAKEUP`). 0 % is the clean signal only. 100 % is the compressed signal only. Anything between them is parallel compression. Default: 100 %. |

Squish has no CV inputs. A change of `MAKEUP` or `MIX` takes approximately 5 ms, so the sound has no click.

### Switches

Two small displays sit below the knobs. Click one to change its setting.

| Switch | Settings | Function |
|---|---|---|
| `SC OFF` / `SC ON` | `SC OFF` (default), `SC ON` | `SC OFF`: the detector listens to `IN`. `SC ON`: the detector listens to `SC`. The audio that Squish changes is always `IN`. If you select `SC ON` and no cable is connected to `SC`, the detector listens to `IN` (internal detection), and the switch shows a dim `NO SC`. |
| `ACTIVE` / `BYPASS` | `ACTIVE` (default), `BYPASS` | `BYPASS`: `OUT` gives the clean signal. This removes the gain reduction, `MAKEUP`, and `MIX`. The change takes 10 ms, so the switch makes no click. The knobs keep their settings. |

### Inputs and outputs

| Jack | Function |
|---|---|
| `IN` | Audio input, mono or polyphonic. Each channel of a polyphonic cable is one channel in Squish (1 to 16). |
| `SC` | Sidechain input. This is the signal that the detector measures when the switch shows `SC ON`. Mono or polyphonic. See below. |
| `OUT` | Audio output, with the same number of channels as `IN`. With no cable at `IN`, `OUT` has 1 channel with 0 V. With **Output limit** → **Soft (±10 V)** (default), the voltage at `OUT` stays within ±10 V. |

### Right-click menu

| Item | Values | Function |
|---|---|---|
| **Ratio** | **4:1** (default), **8:1**, **20:1**, **Limiter (inf:1)** | How much the output level goes up when the input level goes up by more than the threshold. With 4:1, 4 dB more input gives 1 dB more output. With **Limiter (inf:1)**, the level does not go above the threshold (a steady signal). Squish has no look-ahead, so a fast peak can get through before the gain goes down. |
| **Knee** | **Soft (12 dB)** (default), **Hard (0 dB)** | Shape of the curve at the threshold. **Hard**: the compression starts at the threshold, with the full ratio. **Soft**: the compression comes in gradually. It starts 6 dB below the threshold and reaches the full ratio 6 dB above it. At the threshold, a soft knee with 4:1 already gives 1.1 dB of gain reduction. |
| **Attack** | **Quick (0.5 ms)** (default), **Slow (40 ms)** | How fast the gain goes down when the level goes up. With **Slow**, the start of a sound (for example the snap of a drum) gets through before the gain goes down. |
| **Release** | **Quick (15 ms)** (default), **Slow (300 ms)** | How fast the gain comes back when the level goes down. |
| **Polyphony link** | **Auto (link 2ch stereo)** (default), **Independent (per channel)**, **Stereo pairs (1-2, 3-4...)**, **All channels linked** | Which channels share the same gain reduction. See [Polyphony](#polyphony-and-sidechain). |
| **Sidechain HPF (80 Hz)** | On or off (default: off) | A high-pass filter at 80 Hz, only in the detector. The detector hears less of the low frequencies, so a bass note causes less gain reduction. The audio that you hear is not filtered. It works with `SC OFF` and with `SC ON`. |
| **Output limit** | **Soft (±10 V)** (default), **Off** | **Soft**: a soft limiter acts on the signal at `OUT`, after `MIX`. Up to ±8 V, the signal does not change. Above ±8 V, the signal bends smoothly and never goes above ±10 V. **Off**: Squish does not limit `OUT`, so a high `MAKEUP` can give more than ±10 V. The limiter does not act in bypass. |

The menu also has **Panel theme** and **Display color**. See [Common features](#common-features).

### Polyphony and sidechain

`IN` sets the number of channels (1 to 16), and `OUT` has the same number. Each channel has its own detector and its own gain reduction, and each channel has its own bar on the meter. So on a polyphonic synth, one loud note is turned down without pulling the quiet notes down with it. `THRESH`, `MAKEUP`, `MIX`, and the menu settings are the same for all channels.

Sometimes you want channels to move together, and stereo is the obvious case. The **Polyphony link** item sets which channels share the gain reduction. Squish averages the power of the linked channels before it measures the level. That way a wide stereo signal is not compressed more than a centered signal, and the stereo image does not move.

| Setting | Which channels are linked |
|---|---|
| **Auto (link 2ch stereo)** | With exactly 2 channels, channel 1 and channel 2 are linked. With 1 channel or 3 to 16 channels, no channels are linked. |
| **Independent (per channel)** | No channels are linked. |
| **Stereo pairs (1-2, 3-4...)** | Channels 1 and 2 are linked, channels 3 and 4 are linked, and so on. With an odd number of channels, the last channel is alone. |
| **All channels linked** | All channels share one gain reduction. |

With a mono signal, **Polyphony link** has no effect.

`SC` with `SC ON`:

| `SC` cable | Result |
|---|---|
| Mono | The same sidechain signal goes to the detector of every channel at `IN`. |
| Polyphonic | Channel 1 of `SC` goes to channel 1 of `IN`, channel 2 to channel 2, and so on. A channel of `IN` that has no matching channel of `SC` hears 0 V, so it is not compressed. |
| No cable | The detector listens to `IN`. |

The linking and the **Sidechain HPF (80 Hz)** setting also work on the sidechain signal.

### Example: a kick drum controls a pad

This is the classic ducking patch: the pad drops out of the way each time the kick hits.

1. Patch the pad into `IN` and send `OUT` to your mixer.
2. Connect the kick drum to `SC`.
3. Click `SC OFF` to select `SC ON`.
4. Turn `THRESH` down until the display shows gain reduction at each kick.
5. Select **Ratio** → **Limiter (inf:1)** for a deep duck, and **Release** → **Quick (15 ms)** or **Slow (300 ms)** for the speed of the return.
6. Turn on **Sidechain HPF (80 Hz)** if the low sound of the kick makes the pad pump too much.

The kick does not go to `OUT`. Only the pad goes to `OUT`. If you want the kick in the mix, connect it to your mixer as well.

### Notes

- 0 dB is 10 V. A steady voltage (DC) of 5 V gives a level of −6 dB. A sine wave with a 5 V peak gives a lower level (approximately −9 dB), because Squish measures an average level, not the peak.
- `MAKEUP` comes before `MIX`. At `MIX` 0 %, `OUT` is the same as the clean signal, even with `MAKEUP` at 24 dB. (With **Output limit** → **Soft (±10 V)**, a clean signal above 8 V also bends.)
- When you bypass the module with the Rack menu (not with the switch on the panel), `IN` goes directly to `OUT`. This change is immediate, so it can make a click.
- With `BYPASS` selected, the detector keeps running. The bars of the meter still move, but they are dim.
- With **Output limit** → **Soft (±10 V)** (default), `OUT` never goes above ±10 V. The limiter is linear up to ±8 V. With **Output limit** → **Off**, Squish does not limit `OUT`, and a high `MAKEUP` can give a voltage above ±10 V.

### What the patch saves

Rack saves `THRESH`, `MAKEUP`, `MIX`, `SC OFF` / `SC ON`, and `ACTIVE` / `BYPASS` with the patch. Rack also saves **Ratio**, **Knee**, **Attack**, **Release**, **Polyphony link**, **Sidechain HPF (80 Hz)**, **Output limit**, **Panel theme**, and **Display color**. Initialize sets these menu settings back to their defaults. A patch from an older version that does not have a setting uses the default for that setting.

Rack's Randomize changes `THRESH`, `MAKEUP`, and `MIX`. It does not change the two switches.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The sound does not change. | The switch shows `BYPASS`, or `THRESH` is above the level of the signal. Click the switch to select `ACTIVE`. Turn `THRESH` down until the display shows gain reduction. |
| The sound gets quieter. | This is normal for a compressor. Turn `MAKEUP` up. |
| `SC ON` does nothing. | No cable is connected to `SC`. The switch shows `NO SC`, and the detector listens to `IN`. Connect a cable. |
| Some channels are not compressed with `SC ON`. | `SC` is polyphonic and has fewer channels than `IN`. Use a mono `SC` signal, or send enough channels. |
| The level dot is not on the display. | The level is below approximately −41.5 dB, no cable is connected to `IN`, or the switch shows `BYPASS`. |
| The compression is too strong or the sound pumps. | Select **Ratio** → **4:1**, **Knee** → **Soft (12 dB)**, **Release** → **Slow (300 ms)**, or turn on **Sidechain HPF (80 Hz)**. Turn `MIX` down for a parallel mix. |
| The start of a drum sound is too soft. | Select **Attack** → **Slow (40 ms)**. |
| The stereo image moves when a loud sound is on one side only. | The two channels are not linked. Select **Polyphony link** → **Stereo pairs (1-2, 3-4...)** or **All channels linked**. |
| The output is too loud. | `MAKEUP` is too high, or the sound at `MIX` 100 % is louder than the clean sound. Turn `MAKEUP` down. With **Output limit** → **Soft (±10 V)**, `OUT` stays below ±10 V, but a loud signal can sound bent. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Nob

<p align="center"><img src="docs/screenshots/Nob.png" alt="Nob panel" height="420"></p>

<p align="center"><b>One large knob for a constant voltage</b><br><sub>6 HP · Mono or up to 16 channels</sub></p>

Sometimes a patch needs one voltage that you set by hand and can read at a glance. Nob is that: a big knob that puts a constant voltage on `OUT` (6 HP), with a display that shows exactly what is coming out. Turn the knob to set the voltage.

Nob can also send that one voltage on up to 16 channels, so a single knob can set the same value for every voice of a polyphonic module.

### Basic use

1. Click the `RANGE` switch until it shows the range you want.
2. Patch `OUT` into the input you want to control.
3. Turn the knob.

### Range

Click the `RANGE` switch to step to the next range. The marks below the text show which range is in use.

| Range | Knob fully left | Knob at the top | Knob fully right |
|---|---|---|---|
| `0-5V` (default) | 0 V | 2.5 V | 5 V |
| `0-10V` | 0 V | 5 V | 10 V |
| `±5V` | −5 V | 0 V | +5 V |
| `±10V` | −10 V | 0 V | +10 V |

The numbers around the knob show the two ends of the range in use. A range with negative voltages also shows 0 at the top.

### 0 V is always the default

Nob always comes back to 0 V, so a change of range never sends a surprise voltage into your patch.

- When the range changes, the knob returns to 0 V: fully left for `0-5V` and `0-10V`, at the top for `±5V` and `±10V`.
- Double-click the knob to set it to 0 V.
- Right-click the knob to type a value in volts. A value outside the range goes to the nearest end of the range.
- Initialize sets the range to `0-5V` and the knob to 0 V.
- Randomize changes the knob, but not the range.

A patch or a preset keeps both the range and the knob value.

### Right-click menu

| Item | Function |
|---|---|
| **Polyphony channels** | The number of channels at `OUT`: `Mono` (default) or 2 to 16. All channels carry the same voltage. Use it to send one voltage to each voice of a polyphonic module. The patch keeps this setting. Initialize sets it back to `Mono`. |

### Notes

- If you undo a range change, the old range comes back, but the knob stays at 0 V.
- The output changes immediately when you turn the knob. If you want a slow change, put a slew limiter after `OUT`.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The voltage went back to 0 V. | The range changed. This is how Nob works. Set the range first, then turn the knob. |
| I cannot get a negative voltage. | The range is `0-5V` or `0-10V`. Select `±5V` or `±10V`. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Loupe

<p align="center"><img src="docs/screenshots/Loupe.png" alt="Loupe panel" height="420"></p>

<p align="center"><b>Magnifying glass for modules</b><br><sub>3 HP · Utility</sub></p>

A big patch only fits on the screen when the rack is zoomed out, and then the labels and displays are too small to read. Loupe (3 HP) is a magnifying glass for that moment. While one Loupe is in the patch, you can look at any module at a larger size, and the zoom of the rack does not change. You keep the overview and still get a close look.

Loupe has no inputs and no outputs.

### Basic use

1. Put one Loupe in the patch.
2. Move the mouse pointer over a module. A small green circle with two dark triangles appears in the top right corner of that module.
3. Click the circle. Loupe shows the module at two times its size, on top of the rack.
4. To close the image, click with a mouse button, push Esc, or move the mouse pointer off the image.

<p align="center"><img src="docs/screenshots/LoupeZoom.png" alt="Impulse in the image of Loupe" height="500"></p>
<p align="center"><em>Impulse at two times its size, on top of the rack</em></p>

### The image

- The image is live. Lights, displays, and knobs show their state at each moment, so you can watch a module work while you look at it.
- The image is for your eyes only. You cannot turn a knob or connect a cable in the image.
- The size is in relation to the module on the screen. At a rack zoom of 50 %, a `2x` image shows the module at 100 %.
- If the image is too large for the Rack window, Loupe makes it smaller until the full module fits.
- While the image is open, the modules below it get no clicks and no key commands. That is why a click closes the image and changes nothing else.

### ICON switch

`ICON` turns the circle on the modules on (default) or off. While it is off, no module shows the circle and Loupe does nothing. The circle on the Loupe panel becomes faint to remind you. Click the switch to change it. Rack saves the setting with the patch.

### Zoom selector

`ZOOM` sets the size of the image: `1.5x`, `2x` (default), `3x`, or `4x`. Click a row of the selector to use that size.

### Right-click menu

**Open the image with** sets the mouse button that opens the image: **Left-click** (default) or **Right-click**. The panel shows the setting below the circle. Rack saves the setting with the patch.

Only the selected mouse button opens the image. A click on the circle with the other mouse button goes to the module, as usual.

### Notes

- The circle covers a small area of each module, and it takes the clicks of the selected mouse button there. If a knob, a button, or a jack sits below the circle, select **Right-click** in the menu. Then the only thing you cannot reach is the right-click menu of that control. To get that menu too, bypass Loupe for a moment (Cmd+E, or Ctrl+E on Windows and Linux).
- A bypassed Loupe also shows no circles, the same as `ICON` off.
- The circle does not show while you move a knob, a cable, or a module, so it stays out of your way while you patch.
- If the top right corner of a module is outside the Rack window, the circle moves to the nearest part of the module that is in the window.
- Use only one Loupe in a patch. A second Loupe adds nothing.
- To have Loupe in each new patch, add it to your template patch (`File` → `Save template`).
- Loupe uses no audio processing time. While the image is open, Rack draws that module two times in each frame.
- The image does not show the glow around lights.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| No circle shows on the modules. | There is no Loupe in the patch, or Loupe is bypassed. Add a Loupe, or switch its bypass off. |
| A click on the circle does not open the image. | The menu setting is for the other mouse button. Look at the text below the circle on the Loupe panel: `LEFT CLICK` or `RIGHT CLICK`. |
| You cannot use a control in the top right corner of a module. | The circle is on top of that control. Select **Open the image with → Right-click** in the menu of Loupe, or bypass Loupe. |
| The image is smaller than the `ZOOM` setting. | The full size does not fit in the Rack window. Make the window larger, or decrease the zoom of the rack. |
| A module looks incorrect in the image. | Some modules draw their displays in a special way that Loupe cannot copy. Use the zoom of the rack for these modules. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Spin

<p align="center"><img src="docs/screenshots/Spin.png" alt="Spin panel" height="420"></p>

<p align="center"><b>Knobs that you set up from the panel</b><br><sub>28 HP · Controller for the MIDI Fighter Twister · 16 CV outputs and 16 gate outputs</sub></p>

The DJ TechTools MIDI Fighter Twister has 16 push encoders with LED rings, and what each one does is usually decided once, in an editor, for every project. Spin (28 HP) moves that decision into the patch. Right-click a knob on the panel, change what it does, and the Twister changes at the same moment.

For each of the 16 knobs, you can set:

- The voltage range, unipolar or bipolar. A bipolar knob gets a center detent.
- The function of the push switch: gate, toggle, reset, or fine control.
- The ring style, the two colors, and a name.

And you don't have to do it one knob at a time. One menu command changes one knob, one row, one column, or all 16 knobs, so a new layout takes seconds. Make row 1 a set of levels, row 2 a set of bipolar offsets, and row 3 a set of on/off switches, and you have a control surface built for this patch.

No editor program is necessary, and Spin stores nothing in the Twister. The setup is part of the patch. Each patch can have its own layout, and the Twister shows that layout when you open the patch.

Each knob gives a voltage, and its push switch gives a gate. The 16 voltages and the 16 gates are also on two polyphonic cables. The panel and the Twister always agree:

- Turn a knob on the Twister: the knob on the panel moves, and its voltage changes.
- Move a knob on the panel, or load a patch: the ring on the Twister moves to the same position.
- Change a setting of a knob in Spin: the ring and the color on the Twister change too.

Without a Twister, Spin is still a panel with 16 knobs that give voltages, and all the settings work on the panel.

### What is necessary

- A MIDI Fighter Twister with recent firmware. Spin was tested with the firmware of 20 November 2026. Use the Midi Fighter Utility of DJ TechTools to update the firmware.
- No setup in the Midi Fighter Utility is necessary. Spin does not change the settings that are stored in the Twister.

Spin uses the "native mode" of the Twister firmware. While Spin uses the Twister, the Twister is in native mode, and other programs get different messages from it. When you remove the last Spin from the patch, or switch **Use the Twister** off in the menu, Spin puts the Twister back in its normal mode.

### Basic use

1. Connect the Twister to the computer.
2. Add Spin to the patch. Spin finds the Twister by itself. The dot in the `BANK` display turns green, and the Twister shows the rings and colors of the panel.
3. Patch a `CV` jack into an input of a different module.
4. Turn the knob on the Twister.
5. Now right-click that knob on the panel and pick a different **Range** or **Push action**. The ring and the color on the Twister show the change.

### Change the function of a knob

Right-click a knob on the panel. The menu has these settings for that knob, and each change takes effect immediately on the panel and on the Twister.

| Setting | Function |
|---|---|
| **Rename knob...** | Type up to 8 characters and press Enter. The name shows below the knob. To remove it, delete the text and press Enter. |
| **Colour** | The color of the bar below the knob. Click a color. The last row has white, off, and dim colors. |
| **Colour while pushed** | The color while you push the knob, or while a toggle is on. |
| **Ring style** | **Dot**: one LED. **Bar**: a row of LEDs from the start to the position. **Blended bar**: a bar where the last LED changes its brightness smoothly. **Spread bar**: opens from the top to the two sides. |
| **Range** | The voltage range: 0 V to 10 V (default), 0 V to 5 V, 0 V to 1 V, -5 V to +5 V, -10 V to +10 V, or -1 V to +1 V. |
| **Push action** | **Gate**: the gate is high while you push. **Toggle**: each push changes the gate between low and high. **Reset**: a push sets the knob to 0 V. **Fine**: while you push and turn, the steps are 8 times smaller. |
| **Copy the settings of this knob to** | Copies all settings but the name to the knobs of the same row, to the knobs of the same column, or to all knobs of the module. |

A range with a negative part (for example -5 V to +5 V) makes the knob bipolar. The ring then starts at the top, and the knob has a center detent: a blue LED at the top comes on at 0 V. The other ranges are unipolar, and the ring starts at the left.

A double-click on a panel knob sets it to 0 V.

### Change a group of knobs

This is where a layout comes together quickly. Set up one knob the way you like it, then hand its settings to the rest.

| To change | Do this |
|---|---|
| One row | Set up one knob of the row. Then right-click it and select **Copy the settings of this knob to** > **The knobs of this row**. |
| One column | Set up one knob of the column. Then right-click it and select **Copy the settings of this knob to** > **The knobs of this column**. |
| All 16 knobs, all settings | Set up one knob. Then right-click it and select **Copy the settings of this knob to** > **All knobs of this module**. |
| All 16 knobs, one setting | Right-click the module and select **All knobs**. Then select a ring style, a range, or a push action. The other settings of each knob stay as they are. |

A copy keeps the name and the position of each destination knob. If the range changes, the voltage at that position changes too.

### Layout ideas

| Use | Range | Push action | Ring style |
|---|---|---|---|
| Levels for a mixer or VCAs | 0 V to 10 V | **Reset** (push for silence) | **Bar** |
| Pan, detune, or modulation depth | -5 V to +5 V | **Reset** (push for center) | **Dot** or **Spread bar** |
| On/off switches (use the `GATE` jacks) | Any | **Toggle** | Any. Set **Colour while pushed** to show the on condition. |
| Precise values, for example pitch or filter frequency | A small range | **Fine** | **Blended bar** |

Give each row its own color and each knob a name. Then you can read the layout on the Twister and on the panel without thinking about it.

### The panel

- **Knobs:** the 16 knobs are in the same positions as on the Twister. The number of each knob is in the middle of the knob. If you gave a knob a name, the name is below the knob.
- **`CV` jacks:** the voltage of each knob. The 16 jacks are in the same positions as the knobs, so the top left jack is knob 1.
- All jacks of Spin are outputs, so each group of jacks is on a grey plate.
- **`GATE` jacks:** 10 V while you push the knob on the Twister. The push action of the knob can change this (see above).
- **`BANK` display:** the bank of this module. It is bright when the Twister controls this module. Click it to make the Twister control this module. If Spin does not find a Twister, the display shows `NO TWISTER`. If **Use the Twister** is off in the menu, it shows `TWISTER OFF`. In these two conditions, the bank of the module is in the right-click menu.
- **Dot in the `BANK` display:** the connection to the Twister. Green: connected. Orange: the firmware of the Twister is too old. Dark: no Twister.
- **`POLY CV` jack:** the 16 voltages in one polyphonic cable. Channel 1 is knob 1. Patch it into `BANDS` on [Onde Spectrale](#onde-spectrale) and the knobs become drawbars.
- **`POLY GT` jack:** the 16 gates in one polyphonic cable. Channel 1 is knob 1.

### Banks

One Spin is one bank of 16 knobs. Add a second Spin to get a second bank, up to a maximum of four. The Twister controls one bank at a time, and you switch banks from the hardware.

- Each Spin takes the first free bank. A new Spin gets the color of its bank: blue, green, orange, or magenta. That way the Twister itself shows which bank it controls.
- A copy of a Spin (Duplicate) is the same as a new Spin: it gets the next free bank, the color of that bank, and knobs with the default settings at the start position. It does not get the names, ring styles, ranges, or knob positions of the original. It keeps only the settings of the module menu (for example the face color and the knob resolution).
- The Twister controls one bank at a time. On the Twister, the middle side button on the right goes to the next bank, and the middle side button on the left goes to the previous bank. Banks with no module are skipped.
- The knobs of the other banks keep their positions and their voltages. Their rings are dim on the panel.
- You can also click the `BANK` display of a module to make the Twister control that module.

### Right-click menu of the module

| Item | Function |
|---|---|
| The first line | Shows if the Twister is connected, and its firmware date. |
| **Use the Twister** | Off: Spin puts the Twister in its normal mode, so you can use it with a different program. This setting is for all Spin modules. It is not saved in the patch. |
| **Send all settings to the Twister again** | Use this if the LEDs of the Twister do not agree with the panel. |
| **Bank** | Moves the module to a different bank. A bank that a different Spin uses is not available. |
| **Knob resolution** | The number of steps for the full travel of a knob: 127, 254 (default), 508, or 1016. More steps give finer control and need more turns. |
| **Fast turn gives larger steps** | On (default): a fast turn moves the value further than a slow turn of the same angle. |
| **Smoothing of the CV outputs** | Off, 5 ms (default), 20 ms, or 100 ms. Smoothing removes the small steps in the voltage. |
| **Knob numbers in the knobs** | On (default): the number of each knob is in the middle of the knob. Off: the number is below the knob, and a name replaces it there. |
| **Face colour** | The color of the plate behind the knobs: black (default) and ten other colors. **Image file...** shows a PNG or JPEG picture on the plate. A square picture fits best; the parts of a different shape that do not fit are cut off. **Image brightness** dims the picture, so the LEDs stay easy to read (default 50 %). This setting changes only the panel, not the Twister. |
| **All knobs** | Sets the ring style, the range, or the push action of all 16 knobs. |

### Notes

- If you push the two bottom side buttons of the Twister together, the Twister changes between native mode and normal mode. Spin sets native mode on again after approximately one second. To use the Twister with a different program, switch **Use the Twister** off.
- If Rack stops with an error, the Twister can stay in native mode. Push the two bottom side buttons together, or disconnect and connect the USB cable.
- The other four side buttons have no function in Spin.
- Spin uses the first Twister that it finds. A second Twister is not used.
- A fifth Spin in a patch has no bank. Its display shows `NO BANK`. Its knobs and outputs still work, but the Twister cannot control it.
- Rack saves the knob positions, the settings of each knob, the bank, and the face color with the patch.
- For an image on the face, the patch saves the location of the file, not the picture. If you move or delete the file, the face becomes black.

### Problems and solutions

| Problem | Cause and solution |
|---|---|
| The `BANK` display shows `NO TWISTER`. | Rack does not find a MIDI device with the name `Midi Fighter Twister`. Connect the Twister. |
| The `BANK` display shows `TWISTER OFF`. | **Use the Twister** is off in the right-click menu. Set it to on. |
| The dot in the `BANK` display is orange. | The firmware is too old. Update it with the Midi Fighter Utility. |
| The knobs of the Twister do nothing, and its LEDs show the factory colors. | The Twister is in its normal mode. Select **Send all settings to the Twister again**, or disconnect and connect the USB cable. |
| A knob on the Twister changes a different module than you think. | The Twister controls a different bank. Look at the `BANK` displays: the bright one is the bank in use. |
| A knob needs too many turns, or it is too sensitive. | Change **Knob resolution**. Try **Fast turn gives larger steps** on and off. |
| The Twister does not work in a different program while Rack is open. | Spin keeps the Twister in native mode. Switch **Use the Twister** off. |

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Build

You need the [VCV Rack 2 SDK](https://vcvrack.com/manual/Building#Building-Rack-plugins) and a C++ compiler (on a Mac: the Xcode command line tools). The Makefile looks for the Rack SDK at `~/VCV/Rack-SDK`. If your SDK is in a different folder, give its path: `make RACK_DIR=/path/to/Rack-SDK`.

| Command | Function |
|---|---|
| `make` | Builds the plugin. |
| `make install` | Builds the plugin and installs it into Rack. Restart Rack afterward. |
| `make dist` | Makes the `.vcvplugin` file in the folder `dist`. |
| `make test` | Runs the tests of the engines (no Rack code). |
| `make test-rack` | Runs the tests of the Rack modules. |
| `make test-menus` | Checks the RackMCP menu controls of every module. |
| `make score-tool` | Makes the command line tool for Songz score files (`build/score`). See the [Songz manual](docs/SONGZ.md#the-score-tool). |
| `tools/screenshots.sh` | Makes the pictures of this manual again, with each module at its default settings. It needs VCV Rack 2 and Python 3 with Pillow. It does not change your Rack folder. |

The panels are drawn in code. The SVG files in `res` are nothing more than grey rectangles. The shared panel parts (jacks, output plates, text switches, modulation marks, screws) are in `src/EpUi.hpp`.

Spool reads WAV files with [dr_wav](https://github.com/mackron/dr_libs) by David Reid (`vendor/dr_wav.h`, public domain or MIT-0).

<p align="right"><a href="#contents">↑ Contents</a></p>

---

## Versions

The first number of the plugin version is always 2, because Rack 2 loads only plugins with a version that starts with 2. The release number is in the last part: release 0.99 is plugin version 2.0.99.

### 0.99 (plugin version 2.0.99)

- **[SplineLab](#splinelab)** is a new oscillator. You draw one cycle of the waveform with 2 to 16 nodes, and four controls, each with a CV input, move the nodes. It has hard sync, FM, a VCA input, and up to 16 voices. See the [SplineLab guide](docs/SPLINELAB2.md).
- The first SplineLab now has the name **[SplineLab Legacy](#splinelab-legacy)**. Patches that use it load as before. It is hidden in the module browser.

### 0.98 (plugin version 2.0.98)

- **Spin:** the name of a knob is now in its own menu. Right-click a knob and select **Rename knob...**, type the name, and press Enter. Before, the name field in the knob menu lost the keyboard focus.
- **[Factory presets](#factory-presets):** Onde Spectrale has 7 new presets and Onde Formantique has 8. They replace the presets of release 0.97.

### 0.97 (plugin version 2.0.97)

- This is the first release in this repository. It has the 21 modules of the [module table](#the-modules).
- It comes with files for Macs with Apple Silicon, Macs with Intel, Windows, and Linux. See [Install](#install).
- **Patches from a test version before 0.97:** Rack can show Onde Spectrale, Onde Formantique, or Songz as missing, because these modules had different internal names then. Add the module again.

<p align="right"><a href="#contents">↑ Contents</a></p>
