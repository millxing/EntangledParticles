# Feature ideas for Fourier and Ripple

Written 2026-12-08. No idea in this file is implemented.

**Purpose:** make the two modules more clearly their own designs, with features that change the type of sound and not only the number of controls.

**Caution:** I believe the hardware that inspired these modules has none of these features. I did not check each idea against the hardware manuals.

The names in this file are the panel names (for example `STRETCH`, `FORMANT A`), not the older names in the code.

---

## Fourier

| # | Idea | What you add | What it gives |
|---|---|---|---|
| F1 | **Partial decay** | A trigger input and a `DECAY` knob | High partials stop before low partials. You get bells, plucks, and struck metal with no VCA and no filter. |
| F2 | **16 band levels from a poly cable** | One polyphonic input | Each channel sets the level of one band of partials. With the `POLY CV` output of Spin, you get 16 drawbars on the Twister. |
| F3 | **Drawn spectrum** | An expander | You draw the level of the partials as a curve, as in SplineLab. The curve code is in the plugin already. |
| F4 | **Models of real objects** | A switch | The switch selects the partial spacing of a stiff string, a bar, or a drum skin. `STRETCH` gives only one law. |
| F5 | **Slow spectrum movement** | A knob or an expander | The Hosking process moves the partial levels slowly. It has a seed, so the movement is repeatable. |
| F6 | **True polyphony** | A menu item or a mode | 16 voices, with fewer partials for each voice. |

### Notes
- **F1** is the idea I recommend first. It changes Fourier from a drone oscillator into a full voice.
- **F2** needs the least panel space: one jack.
- **F3** and **F5** use code that the plugin has (SplineLab, Hosking). They make Fourier work together with your other modules, which no other additive oscillator can do.
- **F6** has a cost: the processor load goes up, or the number of partials goes down. Measure before you decide.

---

## Ripple

| # | Idea | What you add | What it gives |
|---|---|---|---|
| R1 | **Formants C and D** | An expander | Three or four formants. Two formants are too few for clear vowels. |
| R2 | **Vowel control** | A knob and a CV input | The control sets the formants to the values of A, E, I, O, U. The CV moves smoothly between vowels. Ripple becomes a voice synth. |
| R3 | **Burst masking** | A knob, or a pattern control | The module skips bursts by a pattern, or by a probability with a seed, or it plays one burst each 2 or 3 cycles. This is pulsar synthesis: sub-octaves and rhythmic tones. |
| R4 | **`RISE` control** | A knob for each formant | A soft start of each burst. This changes the width of the formant. |
| R5 | **External wave** | An audio input | The input signal replaces the sine or square inside the bursts. |

### Notes
- **R1 with R2** is the pair I recommend first. Together they change what the module is for.
- **R2** is much weaker with only two formants. Do R1 first, or at the same time.
- **R3** is small work and gives a sound that the module cannot make now.
- **R4** fits the panel only if a control is removed or an expander has it. The panel has no free space.

---

## For both modules

| # | Idea | What it gives |
|---|---|---|
| B1 | **Spectrum view expander** | A display of the output spectrum. It can work beside Fourier, Ripple, and Growl. |
| B2 | **Factory presets** | Some good start points for each module. (You said you will make these.) |

---

## Recommended order

1. **F1** Partial decay on Fourier.
2. **R1 + R2** Formants C and D with the vowel control on Ripple.
3. **R3** Burst masking on Ripple.
4. **F2** Band levels from a poly cable on Fourier.

I chose this order because items 1 and 2 change the type of sound. That is the best argument that the modules are your own designs.

## Rules to keep if you build these
- A new expander needs its own slug, and a slug is permanent after a VCV Library submission. Choose the names with care.
- A new knob with a CV input must show the modulation marks.
- New output jacks go on the dark plate. No input goes on it.
- Do not use a hardware product name as a slug, file name, or name in the code.
