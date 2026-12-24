# Control Entangled Particles menus with RackMCP

The custom menus of all modules have Rack parameters. They do not change the panel layout, the other parameter IDs or the patch data keys. Rack's own context menu and the menus of other plugins are outside this feature.

## Example for Hosking

To set **D Dorian** and give **track 3 four voices**, use one transaction with three `set_parameter` operations.

| Parameter | ID | Raw value |
|---|---:|---:|
| `Menu: Root note` | 44 | 2 |
| `Menu: Scale` | 45 | 1 |
| `Menu: Track 3 poly channels` | 48 | 4 |

Select **One track for each jack** to hear track polyphony. With **All tracks on V1 and G1**, each track uses one channel. Hosking remembers the individual counts. A playing Hosking Snap slot can override the root and scale.

## How to make an edit

1. Use `inspect_module` on the intended module. Match the parameter name and check its range. Use the ID reported by that instance.
2. For a setting, write the integer value to the parameter with the `Menu: ` prefix. For a switch, 0 means off and 1 means on. For a list, the first item is 0 unless stated otherwise.
3. For a command, use the `Action: ` prefix. **Make a checkpoint before a destructive edit.** Send one nonzero value without smoothing. Never automate a command with a ramp or a continuous stream. Each write can execute it again.
4. Keep the Rack window active. Allow one window update before reading the result. Commands return to 0 (Idle). Check the actual result with `inspect_module` and `includeOpaqueState` if necessary. The saved values are under `module.opaqueState.data` in RackMCP 2.0.0.
5. If RackMCP reports a patch conflict during playback, pause the clock and inspect the module again. The installed Bridge limits parameter writes to 30 per second.

RackMCP Undo works for ordinary settings when the patch has not changed since the edit. Commands run after the transaction. RackMCP may refuse Undo because the patch changed. Use Rack's Edit menu to undo an editor action such as clearing a slot, or restore the checkpoint. An oscillator phase restart and MIDI messages already sent cannot be undone.

The new controls are excluded from Rack Randomize. Patch loading cannot fire a command. Commands that require a host, a slot with data, a node, or a free bank still require it.

## Settings by module

All modules have **Panel theme** (Light, Dark). All except Hosking and its expanders have **Display color** (Green, Amber, Cyan, Magenta, White, Red).

| Module | Additional controls and values |
|---|---|
| Hosking | Root note 0–11 from C. Scale in order is Major, Dorian, Phrygian, Lydian, Mixolydian, Minor, Locrian, Major pentatonic, Minor pentatonic, Phrygian dominant, Chromatic. Track 1–4 poly channels use actual counts 1–8. Outputs selects separate or merged jacks. Selected track uses 1–4. Knobs change all tracks is a switch. |
| Hosking CV | Panel theme, and **Polyphonic cables**: 0 for Channel 1 only (track of the knob), 1 for Channel N to track N. The existing Track switch selects 1–4. |
| Hosking MIDI | View selects Steps or Time. |
| Hosking Snap | Slot change selects next clock or immediate. Three switches control key recall, continuing from a slot on LIVE and skipping empty slots. |
| Songz (model `Songz`) | Start bar takes 1–9999. Loop the section that plays takes 0 or 1. Solo output and Mute output take 0 (none) or the number of an output of the lane, 1–48. Play (own clock) takes 0 or 1 and has a function only with no cable in CLK. These five are for listening and are not saved. Theme seed shift and Chord seed shift take 0–99. Lane view takes 0 or 1. Score file number takes 1–8. The arrangement is in a text file next to the patch, not in parameters: see the [Songz manual](SONGZ.md). |
| Placard | Width takes 6–200 HP. Font is Mono, Sans, Condensed, Clear, Serif, Display. Auto-fit is Off, each slide by itself, one size for all slides. Also text size, alignment, transition, the pinned caption, File number 1–8, and Slide 1–100 with no cable at SLIDE. The text is in a file next to the patch, not in parameters: see the [Placard manual](PLACARD.md). |
| SplineLab (`SplineLab`) | LFO range and Level compensation are switches. |
| Impulse | Loop, Monophonic, Sum OUT to mono. ENV range selects 2.5, 5 or 10 V. |
| Bounce | Range selects positive 10, 5, 3, 2, 1 V, then bipolar ranges in the same order. Polyphony is 1–16 when Initial is unpatched. |
| Bounce View | Channel shown uses 1–16. |
| Quantizz and Quantizz Convert | Use the existing Root and Scale parameters or Target root and Target scale. The two scales must have the same number of notes for conversion. |
| Onde Spectrale | FUND selects sine or square. Show spectrum is a switch. |
| Haas | Panel theme and display color. |
| Onde Formantique | Show spectrum is a switch. |
| Growl | Use the existing Shaper parameter to select the curve. |
| Squish | Ratio selects 4, 8, 20 or limiter. Knee selects soft or hard. Attack and Release select quick or slow. Polyphony link selects auto, independent, stereo pairs or all. Sidechain HPF is a switch. |
| Nob | Polyphony channels uses 1–16. |
| Loupe | Open the image with selects left-click or right-click. |
| Label | Highlight track number is a switch. Reading direction uses 0 for bottom to top and 1 for top to bottom. The full text is stored in `data.lastPath`, the same field as cf LABEL. |

## Commands

| Module | Command values |
|---|---|
| Hosking | Poly channels for all tracks takes 1–8. Copy selected track to takes 1–4 for a single destination or 5 for all other tracks. |
| Hosking Snap | Copy slot to the Hosking knobs takes 1–8 and uses the enabled tracks. Clear slot takes 1–8 for one slot or **9 for all slots**. |
| Songz (model `Songz`) | Reload the score file takes 1. The module also reads a changed file with no command. |
| SplineLab (`SplineLab`) | Load waveform uses 1–6 for Bend, Pinch, Hollow, Teeth, Fold and Vowel. Clear assignments uses 1–5 for A, B, C, D and All. |
| Onde Spectrale | Restart phases and drift or Reset all band levels takes 1. |

## Spin

- **Use the Twister** affects all Spin modules. **Send all settings to the Twister again** takes 1. Bank accepts a free bank from 1–4. A reading of 0 means no bank.
- **Twister controls this bank** reads 1 on the Spin whose bank the Twister controls, and 0 on the others. Write 1 to select the bank of that Spin. A write of 0 does nothing: the value returns to 1 while the bank is in use. The `BANK` display on the panel is the control of this parameter, so MIDI mapping modules can learn it.
- **Highlight the active bank** affects all Spin modules: 1 dims every Spin except the one whose bank the Twister controls. Each Spin saves it in the patch.
- Resolution selects 127, 254, 508 or 1016 steps. Smoothing selects Off, 5, 20 or 100 ms. Fast turns and knob numbers each have a switch.
- Face colour selects Black, Graphite, Silver, White, Sand, Navy, Teal, Forest, Burgundy, Plum, Rust or the current image. Brightness selects 100%, 75%, 50% or 30%. **Open image file chooser** takes 1. A person must select the new image in the file dialog.
- Each of the 16 knobs has a ring style, range, push action and two colors. Style selects Dot, Bar, Blended bar or Spread bar. Range selects 0–10, 0–5, 0–1, ±5, ±10 or ±1 V. Push selects Gate, Toggle, Reset or Fine. Color numbers 1–36 follow the swatches from left to right, top to bottom. The four bank colors are 37–40. A reading of 0 means a custom color.
- The **All knobs** commands use the same lists starting at 1. **Copy knob settings to row**, **Copy knob settings to column** and **Copy knob settings to all** take the source knob number. They keep each destination name.
- To name a knob, set **Name character 1 (ASCII)** through **Name character 8 (ASCII)** to printable codes 32–126. Set **Rename knob** to 1–16 in the same transaction. Spin converts the name to uppercase, removes trailing spaces and clears the temporary characters. A blank name clears the label.
