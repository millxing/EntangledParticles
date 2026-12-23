# Songz

<p align="center"><img src="screenshots/Songz.png" alt="Songz panel" height="420"></p>

A modular patch is good at a loop and bad at a song. Songz is the part that knows the song. It plays the arrangement from a text file that sits next to your patch. The file says which sections the song has, which voices play in each section, and what changes at which bar: a drum fill, a filter ramp, a pad that stops two beats before the chorus, one bell note in bar 51.

The module is made for AI agents that write songs through RackMCP. RackMCP can add modules, connect cables and set parameters, but it cannot write an arrangement into a module. A text file gets around that: it can hold an arrangement, an agent can write it, and a person can read it. So you can open the file and see what the agent did, or write the song yourself.

Songz does not make sound. It tells the rest of the patch what to do and when: it plays drums with velocity, written notes, transitions, one-time events, and the end of the song.

Songz can also make the melodic parts of a song from one **theme**: the forms of the theme for each section (higher, mirrored, backwards, slower), the chords, a bass from the chords, and a counter-melody. Because every part grows from the same few notes, the parts belong together. See [Themes](#themes), [Chords](#chords) and [Counter-melodies](#counter-melodies).

Songz also works with Hosking. Songz tells each Hosking Snap which slot to play, so a section of the song can select a saved Hosking pattern. Use Hosking when a person plays the song with the knobs. Use themes when the song is in the file.

| Contents | |
|---|---|
| **Use** | [Quick start](#quick-start) · [The panel](#the-panel) · [How to connect it](#how-to-connect-it) · [The score file](#the-score-file) |
| **Language** | [Header](#header) · [Lanes](#lanes) · [Sections and form](#sections-and-form) · [Event lines](#event-lines) · [Places](#places) · [Patterns](#patterns) · [Drum, trigger and gate lanes](#drum-trigger-and-gate-lanes) · [Note lanes](#note-lanes) · [Themes](#themes) · [Chords](#chords) · [Counter-melodies](#counter-melodies) · [CV lanes](#cv-lanes) · [Which line wins](#which-line-wins) |
| **Check** | [The score tool](#the-score-tool) · [The picture](#the-picture) · [MIDI files](#midi-files) · [How to read the report](#how-to-read-the-report) · [Random themes](#random-themes) · [Hosking notes](#hosking-notes) |
| **Agents** | [Steps for an agent](#steps-for-an-agent) · [RackMCP numbers](#rackmcp-numbers) |
| **Help** | [Problems](#problems) |

## Quick start

Five steps take you from an empty patch to a song that starts, plays through and stops by itself.

1. Save the patch. For example: `MySong.vcv`.
2. Put a text file with the same name and the extension `.score` in the same folder: `MySong.score`. The part [Language](#language) starts with an example that you can copy.
3. Connect a clock that gives sixteenth notes to `CLK`, and the reset of the clock to `RST`.
4. Connect the numbered outputs. The label above each output shows the name of its lane, so you can see what goes where.
5. Start the clock. The song starts on the first clock pulse after a reset, and it stops at its end.

You don't need a clock module at all: leave `CLK` with no cable and click `PLAY` on the display. See [The own clock](#the-own-clock).

The module reads the file again each time the file changes. You do not have to click anything: save the text and listen. If the file has an error, the display shows the line number and the reason, and the last good score continues to play, so a typing mistake never stops the music.

## The panel

| Jack | Function |
|---|---|
| `CLK` input | A steady clock. The score says how many pulses there are for each beat (`clock 4` = sixteenth notes, the default). Do not use swing on this clock. With no cable here, the module makes the clock itself: see [The own clock](#the-own-clock). |
| `RST` input | Goes to the start of the song (or to the start bar of the menu). The song then waits for the next clock pulse. |
| `1` to `48` | The outputs of the lanes. A drum lane and a note lane each use two outputs side by side, with a line between them. |
| `SLOT` | The voltage for the `SLOT` input of each Hosking Snap. It changes at the start of each section that has `snap`. |
| `CLK` output | The clock from the `CLK` input (or the own clock), but only while the song plays. Use it for Hosking and for each sequencer, and they all stop at the end of the song. |
| `RST` output | A 10 V trigger lasting 1 ms when you click **RESET**, send a pulse to the `RST` input, jump to a section, change the start bar or press **PLAY** after the song ends. |
| `RUN` | 10 V while the song plays. 0 V before the start, after the end, and while the clock is stopped. |
| `END` | One trigger at the end of the song. Connect it to the run input of the clock module to stop the clock. |

The display tells you where you are in the song. It shows the title, the bar, the sections with a playhead, the section that plays, the number of bars to the next section, the time (`1:05 / 2:00` = the song is at 1 minute and 5 seconds, and its length is 2 minutes), one light for each output, and the file name. At the right, it shows the lanes, each with the boxes `M` and `S`. You can click the sections, the box `LOOP` and the boxes `M` and `S`: see [Listen to a part of the song](#listen-to-a-part-of-the-song). The box `NOTES` changes the right part to the notes of the lanes: see [The notes of the lanes](#the-notes-of-the-lanes).

While the song plays, the time comes from the clock, so it is correct even if the clock does not have the tempo of the `tempo` line. Before the start, the length comes from the `tempo` line. With the own clock, the times come from the `tempo` line and the tempos of the sections.

The song follows the clock, not the `tempo` line of the file. Between two clock pulses the module measures the clock, so events that fall between the pulses (triplets, a shift of 8 ms, a ramp) play at the correct time.

Voltages:

| Output of | Voltage |
|---|---|
| trigger | 10 V for 1 ms |
| gate | 10 V while the gate is high |
| drum level | velocity 127 = 10 V. The level changes together with the trigger and stays until the next hit. |
| note pitch | 1 V/octave, C4 = 0 V. Polyphonic for chords. |
| cv | −10 V to 10 V |
| `SLOT` | slot 1 = 0.625 V, slot 2 = 1.875 V, then +1.25 V for each slot (slot 8 = 9.375 V) |

Before the start and after the end, each gate and trigger is low, and each voltage keeps the value of that position. If the clock stops in the middle of the song, the gates go low and the song waits.

### Return to bar 1

Click **RESET** between **LOOP** and the playback state. The button flashes and sets the start bar to 1. If the song is paused, it stays stopped: click **PLAY** to start from bar 1. If the song is playing, it restarts immediately. With an external clock, Songz waits for the next pulse.

**RESET** keeps the loop, mute and solo settings. To return to a selected section instead, click that section or send a pulse to the **RST** input.

To reset Hosking with Songz, connect the **CLK** and **RST** outputs at the bottom right of Songz to the matching inputs on Hosking. A reset reaches Hosking even while paused. Hosking plays step 1 on the first clock pulse. Resuming from pause, crossing a section boundary and repeating a loop leave Hosking running through its own pattern.

### The own clock

With no cable in the `CLK` input, Songz makes the clock itself. You do not need a clock module, and the song can change tempo from section to section.

- The `tempo` line of the score gives the tempo.
- The state at the right of `RESET` becomes a box. Click `PLAY` to start the song. Click it again to pause. Click `PAUSED` to continue from that position. The menu item **Play (own clock)** does the same.
- At the end of the song, Play goes off. The next Play starts the song again.
- `RST`, a click on a section and `LOOP` work the same way as with a clock from a cable. If the song plays, it continues to play from the new position.
- The `CLK` output gives the own clock (`clock` pulses for each beat) while the song plays. Connect it to Hosking, to each sequencer, and to the sync input of a delay.
- Play is not saved. A patch that you load does not start by itself.
- A section can have its own tempo: `section outro 8 bars tempo 80 play pad`. The tempo changes at the first pulse of that section. Only the own clock uses these tempos. With a cable in `CLK`, that clock gives the tempo of the whole song.
- A cable in `CLK` has priority: Play then has no function and the display has no `PLAY` box. While that clock is stopped, the display shows `EXT CLOCK` in the place of the box. Start the clock module to start the song. While the song plays, the display shows `PLAY`.

### The notes of the lanes

To see the music and not only the list of lanes, click `NOTES` on the display (or the menu item **Show the notes of the lanes on the display**). The right part of the display then shows one row for each lane, in place of the list with `M` and `S`:

- a mark for each hit of a drum or trig lane,
- a line for each note of a note lane (a high note is high in the row, and a chord has one line for each of its notes),
- a bar while a gate lane is high.

<p align="center"><img src="screenshots/SongzNotes.png" alt="Songz with the notes of the lanes and the own clock" height="420"></p>

The view shows 4 bars with a playhead. When the song gets to the end of these bars, the view moves on to the next 4 bars. With more than 8 lanes, there are two columns, and each shows 2 bars. The name of a lane is bright while the lane plays. A lane that is silent because of a mute or a solo is faint. This setting is saved in the patch. Click `NOTES` again to get the list with `M` and `S` back. For the full song in one picture, use [The picture](#the-picture).

### Listen to a part of the song

When you work on a chorus, you don't want to sit through the intro each time. These controls let you jump to a section, repeat it, and pick out the lanes you want to hear. They are for listening only. They are not saved in the patch: a patch that you load always plays the full song from bar 1.

| To do this | Click this on the display | In the menu |
|---|---|---|
| Start the song at a section | The section | **Start at** |
| Repeat the section that plays | `LOOP` | **Loop the section that plays** |
| Make a lane silent | `M` before the name of the lane | **Mute** |
| Hear only one lane, or only some lanes | `S` before the name of each of these lanes | **Solo** |

- A click on a section also sets the start bar, so a reset goes to that section. To go back to the full song, click the first section.
- With `LOOP` on, the section that plays starts again at its end, and the song does not end. A frame shows the section that repeats. Click a different section to repeat that one.
- A muted lane gives no trigger and no gate. Its pitch and its level continue. `M` is stronger than `S`.
- Only a lane with events has the boxes: a drum, note, trig or gate lane. A cv lane is a control (for example a filter ramp), so it always continues. That way a lane that you solo sounds as it does in the song.
- A solo also makes each gate lane low. If a gate lane opens the voice that you want to hear, give that gate lane an `S` too.
- Songz can mute only its own lanes. A Hosking voice has no lane, but the gate lane that opens it does.
- The display has space for 20 lanes. If the score has more, the others are in the menu.
- A mute or a solo stays when you change the score file, if its output has the same lane as before.
- A loop does not reset the modules that get the clock of Songz. A Hosking continues its own loop, so its notes can be different each time the section repeats, unless the section has a multiple of the loop length.

### Menu

- **Read the score file again**, **Open the folder of the score file**.
- **Copy the report of the score**: the same text as `score check` gives.
- **Save a picture of the score and show it**: writes the picture of the song as a web page next to the score file (`MySong.score` gives `MySong.score.html`) and opens it in your web browser. See "The picture" below.
- **Save MIDI files of the score and show the folder**: writes the notes of the song as MIDI files in the folder `MySong midi`, next to the score file, and opens that folder. See [MIDI files](#midi-files).
- **Play (own clock)**: starts and stops the song when `CLK` has no cable. See [The own clock](#the-own-clock).
- **Loop the section that plays**, **Mute**, **Solo**, **All lanes on (no mute, no solo)**: see [Listen to a part of the song](#listen-to-a-part-of-the-song).
- **Show the notes of the lanes on the display**: see [The notes of the lanes](#the-notes-of-the-lanes).
- **Seeds of the themes and chords**: gives you other themes or other chords with no change of the file. See [Other seeds](#other-seeds).
- **Make a theme line from a MIDI file**: see [A theme from a MIDI file](#a-theme-from-a-midi-file).
- **Start at**: the bar that a reset goes to, with one item for each section. This is for listening to one part of the song. It is not saved: a loaded patch starts at bar 1. Hosking starts its loop at the reset, so its notes at that bar can be different from the full song, unless the bar is at a multiple of the loop length.
- **Score file number**: 1 uses `MySong.score`. 2 to 8 use `MySong.2.score` to `MySong.8.score`. Use this to compare versions of a song, or for two Songz modules in one patch.

## How to connect it

When Songz sets the tempo, leave its `CLK` input empty and use **PLAY**. If you use an external clock, connect its clock and reset to the two inputs at the bottom left of Songz.

| From | To | Why |
|---|---|---|
| Clock module, ×4 output (sixteenth notes) | Songz `CLK` | The time of the song. |
| Clock module, reset output | Songz `RST` input | The external clock can reset the song. |
| Songz `CLK` output | Hosking `CLK`, and the clock input of each sequencer | They stop at the end of the song. |
| Songz `RST` output | Hosking `RST`, and the reset input of each sequencer | The Songz **RESET** button and external resets reach the sequencers. |
| Songz `SLOT` | `SLOT` of each Hosking Snap | The section selects the slot. |
| Songz `END` | Run input of the clock module | The clock stops at the end. |
| A drum lane: trigger and level | A sampler: trigger input and level input | Drums with velocity. |
| A note lane: pitch and gate | An oscillator and an envelope | Written notes. |
| A gate lane | An envelope or a VCA that opens the level of one voice | The voice plays only in its sections. |
| A cv lane | A filter cutoff, a send level, a mixer level | Ramps and changes. |
| A trig lane | A sampler or an envelope | One-time events. |

For each Hosking Snap, four settings make the slot of the score and the slot of the Snap agree:

- Set `PLAY` on.
- Turn off the menu item **NEXT, RST, and SLOT use only slots with data**. Then slot 3 of the score is always slot 3 of the Snap.
- Keep **Slot change** at **At the next clock pulse of Hosking** (the default). Then Hosking plays the first step of a section with the slot of that section.
- Connect `SLOT` directly. Do not put a slew or a delay between Songz and the Snap.

RackMCP numbers of Hosking Snap: the slot buttons are parameters 0 to 7, `PLAY` is 12, `SAVE` is 13, and **NEXT, RST, and SLOT use only slots with data** is 17. To save a slot, stop the clock, keep `PLAY` off, press the slot button and then `SAVE` (a press is 1, then 0 in a later call). The value `selected` in the data of the Snap is the slot that `SAVE` writes to, not the slot that plays.

Do not connect Songz `CLK` to Hosking through a module that changes the tempo of the clock, unless the score has the Hosking notes for that tempo (see [Hosking notes](#hosking-notes)).

## The score file

The score is an ordinary text file, and Songz watches it for you. Edit it in any text editor while the song plays.

- The file is next to the patch file and has the same name: `MySong.vcv` → `MySong.score`. A patch that is not saved has no folder, so save the patch first.
- The module reads the file a few times each second and loads it when the text has changed.
- The text of the last good file is saved in the patch, so the patch plays without the file. The display then shows `(saved in the patch)`.
- A file with an error does not replace the score that plays.
- A new score does not move the position. If the song plays, it continues at the same bar with the new score.

## Language

The score language is small, and you can read most of it at first sight. One line is one statement. Capital and small letters mean the same thing, with one exception: note names need a capital letter (`C3`, `F#2`). A comment starts with `#`, at the start of a line or after a space.

Here is a short but complete song. You can copy it and change it:

```
title  Night Drive
tempo  96
meter  4/4
clock  4
key    D dorian

drum  kick    out 1
note  bass    out 3   octave 2
gate  pad     out 5
cv    filter  out 6   start 2
trig  crash   out 7

section intro   8 bars   snap 1  play pad
section verse   16 bars  snap 2  play kick bass pad
section chorus  16 bars  snap 3  play kick bass pad
form intro verse chorus verse chorus

kick = | X . . . . . o . . . X . . . . . |
bass = | . 1 . 1 . 5, . . . 3 . . . . 1' . |

kick   before chorus 2 beats = off
filter before chorus 4 bars = ramp 2 9 exp
filter chorus = set 6
crash  chorus bar 1
```

### Header

The header lines describe the song as a whole. Each one has a default, so you only write the lines you need.

| Line | Meaning | Default |
|---|---|---|
| `title My Song` | The name on the display. | none |
| `tempo 96` | The tempo of the song. With a cable in `CLK`, that clock sets the speed. This line is then used for the length in the report and for `shift` in ms, so give it the tempo of the Rack clock. With no cable in `CLK`, this line sets the speed (see [The own clock](#the-own-clock)). | 120 |
| `meter 4/4` | The length of a bar. A beat is the note of the second number (in 6/8, a beat is an eighth note). Put this line before the first section. | 4/4 |
| `clock 4` | The number of clock pulses at `CLK` for each beat, 1 to 96. | 4 |
| `key D dorian` | The key of the degrees in note lanes. The scales are the same as in Hosking: major, dorian, phrygian, lydian, mixolydian, minor, locrian, major pentatonic, minor pentatonic, phrygian dominant, chromatic. | C major |

### Lanes

A lane is one part of the arrangement: a kick, a bass line, a filter sweep. Each lane has a kind, a name, and an output number. The kind decides which outputs the lane uses and what you can write on it.

| Line | Outputs | Use |
|---|---|---|
| `drum kick out 1` | 1 = trigger, 2 = level | Drums with velocity. |
| `note bass out 3` | 3 = pitch, 4 = gate | Written notes and chords. |
| `gate pad out 5` | 5 = gate | Opens a voice in its sections. Also long on/off events. |
| `trig crash out 6` | 6 = trigger | Single events. |
| `cv filter out 7` | 7 = voltage | Ramps and values. |
| `ref pluck` | none | Notes for the report only (for example the notes of a Hosking track). |

You can put options after the output number:

| Option | For | Meaning |
|---|---|---|
| `shift 8` | all lanes with an output | Moves the lane later by 8 ms (`shift -5`: earlier). The range is −500 to 500. Use it to put a hat or a snare a little behind or ahead of the beat. The report shows the times as written. |
| `start 2` | cv | The voltage before the first event. |
| `invert` | gate | 0 V while the lane plays, 10 V while it is silent. |
| `octave 2` | note, ref | The octave of degree 1. The default is 3: degree 1 in C is C3. |
| `len 50%` | note, ref | The gate length of a note, as a part of its step. The default is 80 %. |

A name is made of letters, digits and `_`, and it starts with a letter. A lane and a section cannot have the same name.

### Sections and form

Sections are what turn a loop into a song. You name each one, say how long it is and which lanes play in it, and then put the sections in order with `form`.

```
section verse 16 bars snap 2 play kick bass pad
form intro verse chorus verse chorus outro
```

- The length is in bars, or in beats (`section pickup 2 beats`).
- `snap 2`: the `SLOT` output selects slot 2 of each Hosking Snap in this section. A section with no `snap` keeps the slot of the section before it.
- `tempo 80`: this section has its own tempo, 20 to 400. Put it before `play`. Only [the own clock](#the-own-clock) uses it. The report, the picture and the MIDI files use it for the times.
- `play ...`: the lanes that play in this section. A gate lane in the list is high for the section. A drum, note, trig or ref lane in the list plays its main pattern. A cv lane cannot be in the list.
- `form` gives the order. A section can be in the form more than one time. With no `form` line, each section plays one time, in the order of the file.

### Event lines

Every other line is an event line. It says which lane does what, and where:

```
<lane> <place> = <what>
```

- A line with no place gives the **main pattern** of the lane: `kick = | X . . . |`. It plays in each section that has the lane after `play`.
- A line with a place plays there, even when the lane is not in the `play` list of that section.
- A trig lane and a gate lane can have a line with no `=`: `crash chorus bar 1` is one trigger, and `pad chorus bar 1..4` is a gate that is high for four bars.

### Places

A place says where in the song a line applies. It can be as wide as the whole song or as narrow as half a beat, and it is how you write the small changes that make an arrangement sound alive.

| Place | Meaning |
|---|---|
| `verse` | All of the verse, each time that it plays. |
| `verse#2` | Only the second time that the verse plays. |
| `verse bar 3` | Bar 3 of the verse. |
| `verse bar 3..6` | Bars 3 to 6. |
| `verse bar -1` | The last bar. `-2` is the bar before it. |
| `verse bar 4 beat 3` | One moment: beat 3 of bar 4. Beat 1 is the start of the bar. `beat 3.5` is half a beat later. |
| `verse bar 4 beat 3..4` | Beats 3 and 4 of bar 4 (to the end of beat 4). |
| `verse bar 4 beat 3..3` | Beat 3 only: one beat. |
| `before chorus 2 bars` | The last two bars before each chorus. `before chorus#1 2 beats` also works. |
| `song` | All of the song. |
| `song bar 17` | Bar 17 of the song. |

A place with one beat number is a moment, with no length. Use it for one trigger or one hit. `off`, `on`, a pattern, `ramp` and `hold` need a place with a length: a section, a bar, or a range of beats.

### Patterns

A pattern is a row of steps, and it is how you write a rhythm or a line without placing each event by hand. Write a drum bar once and it repeats for as long as its place lasts. There are three ways to write a pattern, and they differ in how the steps find their time.

| Form | Meaning | Example |
|---|---|---|
| `\| ... \|` | Each `\| \|` group is one bar. The steps divide the bar in equal parts. More groups give more bars. The pattern repeats to the end of the place. | `\| X . . . X . . . \|` = 8 steps in a bar. 12 steps give triplets. |
| `/4 ...` | Four steps for each beat. The pattern repeats and can be longer or shorter than a bar. | `/4 1 . 3 5 . 4 .` = a loop of 7 sixteenth notes |
| `...` | The steps divide the place in equal parts. No repeat. | `snare before chorus 2 beats = x x x x x x` = six hits in two beats |

A group can have any number of steps: 16, 12, 8, 32, or 15. That freedom has a cost. The tool gives no warning for a step that is missing, so use `score bars` to see where each step plays.

`.` is a silent step. `-` continues the step before it. In drum, trig and gate lanes you can write the steps with no spaces: `|X...o...X...o.g.|`.

### Drum, trigger and gate lanes

These three kinds of lane share the same step letters. A drum lane also takes velocity, so a pattern can have loud hits, soft hits and ghost notes.

| Step | Drum | Trig | Gate |
|---|---|---|---|
| `X` or `x` | hit, velocity 100 | trigger | a new gate (it goes low for 1 ms first, if it was high) |
| `o` | hit, velocity 70 | not possible | not possible |
| `g` | ghost note, velocity 32 | not possible | not possible |
| `1` to `127` | hit with this velocity | not possible | not possible |
| `-` | no hit | no trigger | the gate stays high |
| `.` | no hit | no trigger | the gate is low |

Other values can follow the `=`:

- `off`: the lane is silent in this place. For example `kick before chorus 2 beats = off`.
- `on` (gate lanes only): the gate is high in this place. Use it for a voice that is not in the `play` list of the section: `pad verse bar 1 beat 1..2 = on` lets the pad continue for two beats into the verse.
- A pattern on a gate lane replaces the gate of the `play` list in its place: in `lead chorus = | X - - . |`, the lead is high for three steps of each bar of the chorus and low for the fourth.
- One velocity at one moment adds one hit and changes nothing else: `kick verse#2 bar -1 beat 4.5 = 90`.

### Note lanes

On a note lane you write pitches. The usual way is in degrees of the key, so the same line still fits when you change the `key` line. You can also write note names where you want an exact pitch.

| Step | Meaning |
|---|---|
| `1` `2` `3` ... | A degree of the key. `1` is the root note. Degree 8 in a scale of seven notes is the root one octave higher. |
| `3b` `4#` | A degree one semitone lower or higher. |
| `1'` `5,` | One octave higher (`'`) or lower (`,`). `1''` is two octaves higher. |
| `C3` `F#2` `Bb1` | A note name with its octave. C4 is 0 V. |
| `1+3+5` `C3+E3+G3` | A chord, up to 16 notes. The outputs are polyphonic. |
| `.` | A rest. |
| `-` | A tie: the note before it continues. |

The gate of a note is `len` of its step. With a tie, the note continues through the tied steps, and `len` applies to the last one. Two notes with no gap between them get a gap of 1 ms, so an envelope starts again.

### Themes

A song holds together when the listener keeps hearing the same idea in new forms. A theme gives you that. It is one short melody with a name. You write it one time, and then each section plays the theme or a form of it, so the song has one idea that the listener can recognise.

```
theme main = | 1 . 3 5 . 4 - 2 | 3 . 5 6 . 5 - - |

lead verse  = main
lead chorus = main up 2
lead bridge = main invert slow 2
lead outro  = main reverse end 1
```

A theme line has the word `theme`, a name, and the notes. There are four ways to give the notes: write them yourself in one of two forms, let Songz make them from a seed, or take them from a Hosking track.

| Line | Meaning |
|---|---|
| `theme main = \| 1 . 3 5 \| 4 - 2 . \|` | Written notes. Each `\| \|` group is one bar. |
| `theme main = /4 1 . 3 5 . 4 - 2` | Written notes, four steps for each beat. The theme has the length of its steps. |
| `theme main = gen seed 7 bars 2` | A theme that Songz makes from the seed. `bars` is 1, 2 or 4 (2 if you do not give it). The seed is 0 to 2000000000. |
| `theme main = hosking seed 5000 steps 16 dens 12 diff 8 ar 10 disp 6` | The notes that a Hosking track makes from these numbers. |

- The notes are degrees of the key, so the theme plays in the key of the score. A step cannot be a chord.
- A `gen` theme is the fastest start: change the seed to get a different theme. The same seed gives the same degrees in each key. The `THEME` block of the report shows its notes, its form and its ending. The rules of the generator are under [Random themes](#random-themes). It makes themes for a scale of seven notes and bars of 4 beats. With a different scale or meter the line gives a warning.
- The name is made of small letters, digits and `_`. It cannot be a word of the language, a note name, or the name of a lane or a section.
- A theme plays on a note lane or a ref lane. The `octave` of the lane gives the octave: degree 1 is the root note of the key in that octave.
- A theme that is shorter than its place plays again and again to the end of the place.
- The numbers of a Hosking theme are the Rack parameter values of a Hosking track in units of 0.05: `seed` 0 to 10000, `steps` 1 to 64, `dens` 0 to 20, `diff` −20 to 20, `ar` −18 to 18, `disp` 0 to 20, `transpose` −7 to 7, `shift` −8 to 8. `per 4` gives the steps for each beat (default 4). The same numbers give the same notes as the Hosking module with `VAR` at 0. The report prints the notes.

The words after the name of the theme change it, and this is where a theme earns its keep. The words apply from left to right. Each one is a relation that a listener can hear, so the changed theme still sounds like a relative of the original:

| Word | Meaning |
|---|---|
| `up 2` `down 3` | All notes go up or down by scale steps. The rhythm and the shape stay. |
| `octave 1` `octave -1` | One octave higher or lower. |
| `invert` | A mirror: each step up becomes a step down. The first note stays. |
| `reverse` | The theme plays from its end to its start. |
| `shift 2` | All notes start 2 steps later. The notes that go past the end come back at the start. `shift -1` is earlier. |
| `delay 2 beats` | The theme starts later in its place. Use it for an echo of the theme in a second lane (a canon). |
| `slow 2` `fast 2` | Twice as slow, or twice as fast. From 2 to 8. |
| `head 1 bar` | Only the first bar of the theme. |
| `tail 2 beats` | Only the last two beats. |
| `loop 2 bars` | The theme becomes this long: a longer theme is cut, a shorter theme gets silence at its end. |
| `thin 30` | Removes 30 % of the notes. The notes at weak places of the bar go first. The first note stays. |
| `end 1` | The last note moves to the nearest note with this degree. `end 1` makes an ending that is at rest. `end 5` makes an ending that stays open. |
| `vary 2 seed 5` | 2 notes move one scale step. The first note stays. A different seed moves different notes. |
| `follow` | The theme moves with the chords: on the chord of degree 4, all its notes are 3 scale steps higher. Chords above the middle of the scale move the theme down. |
| `fit` | A note on a beat, or a note of one beat or more, moves to the nearest note of the chord (2 scale steps at most). |
| `roots` | The rhythm of the theme on the root of each chord. It makes a bass that is related to the theme. |

A length is a number of beats (`2` or `2 beats`) or of bars (`1 bar`). `follow`, `fit` and `roots` need a `chords` line.

Lines with a theme obey the same rule as other lines: where two lines are in the same place, the line that is later in the file plays. So one line can give the plain theme to all of the song, and later lines can give a form to some sections: `lead = main` and then `lead chorus = main up 2`.

#### Other seeds

A `gen` theme is only as good as its seed, so you will want to audition a few. You can change the seed in the file. You can also leave the file alone and use the menu **Seeds of the themes and chords**:

- **Next themes** adds 1 to the *theme seed shift*. The module adds this shift to the seed of each `theme ... = gen` line. **Themes before** subtracts 1.
- **Next chords** and **Chords before** do the same for each `chords ... = gen` line, with the *chord seed shift*.
- The display shows the shifts: `SEED T+2 C+1`. Each shift is 0 to 99. The shifts are saved in the patch.
- The song continues to play while you change a shift. To try many seeds, hold Cmd (Ctrl on Windows and Linux) while you click: the menu stays open.
- **Write these seeds into the score file** puts the seeds that play into the file and sets the shifts to 0. The music stays the same. Do this when you like what you hear, so that the file and the report of `score check` show the song that plays.
- **The seeds of the file (no shift)** sets the two shifts to 0.

While a shift is not 0, the module plays other notes than `score check` reports for the file.

#### A theme from a MIDI file

If you would sooner play a melody than type it, play it on a keyboard and use it as the theme:

1. Record the melody in your DAW, in the tempo grid, and export the clip as a MIDI file. Start the clip on beat 1 of a bar.
2. In the menu of Songz, click **Make a theme line from a MIDI file** and select the file. Or use the tool: `score theme melody.mid MySong.score`.
3. The module puts the theme line on the clipboard and shows it. Paste the line into the score file.

```
theme melody = | 1 . 3 5 | 4 - - 2 | 5' . 7, 1 | 3 - 2 - |
```

- The notes become degrees of the `key` line of the score, so set the key first. A note that is not in the scale gets a `#`, and the result tells you how many there are. If there are many, the key line is probably not the key that you played in.
- The lane gives the octave, not the file: the importer selects the octave that needs the smallest number of `'` and `,` marks.
- A theme is one melody. Of notes that start together, the highest stays. A note stops when the next note starts.
- The importer finds the grid: 1, 2, 3 (triplets), 4, 6 or 8 steps for each beat, the smallest number that agrees with each note. A note can be a small time early or late. If no grid agrees, each note goes to the nearest sixteenth note, and the result tells you. Quantize the clip in the DAW for a better result.
- The meter of the score gives the length of a bar. The tempo of the MIDI file has no effect.
- The name of the theme comes from the name of the file. With the tool, `name=main` gives a different name.
- Notes on MIDI channel 10 (drums) are not used.

### Chords

Write the harmony of the song in one place and let several lanes use it. A `chords` line gives the chords of a place. It plays nothing by itself. Lanes play the chords with the words `chords` and `roots`, so a pad, a keys part and a bass can all follow the same progression, and one edit changes all three.

```
chords song   = | 1 | 6 | 3 | 7 |
chords bridge = gen seed 3 count 4

pad         = chords
keys chorus = chords | x . . x . . x - |
bass verse  = roots  | x . . x . . x . |
```

| Line | Meaning |
|---|---|
| `chords song = \| 1 \| 6 \| 3 \| 7 \|` | One number is the triad on that degree of the scale: the degree, and the notes two and four scale steps above it. This needs a scale of seven notes. The pattern repeats to the end of the place. |
| `chords verse = \| 1 . 4 . \|` | Two chords in one bar. `.` and `-` continue the chord. |
| `chords verse = \| 1+3+5+7 \| 4+6+1' \|` | Written chords, with any notes. |
| `chords chorus = gen seed 3 count 4` | Generated chords: 4 chords from seed 3, one bar each, again and again. `bars 2` gives each chord two bars. `start 4` gives the first chord (default 1). The same seed gives the same chords. |

- The place is a section, bars, or `song`. Where two `chords` lines are in the same place, the later line is the one that applies.
- Generated chords start on degree 1 (or on `start`), do not repeat a chord immediately, and do not end on their first chord. Roots that move by a fourth or a fifth are the most frequent. The chord on the diminished degree is rare.
- `pad = chords` plays each chord for all of its length. With a rhythm (`x` = start, `-` = hold, `.` = silence), the lane plays the chord of that moment at each `x`.
- A chord from one number, and a generated chord, plays with all its notes in the octave above the root note of the key (in the octave of the lane). This keeps the notes close together from one chord to the next. A written chord plays as written.
- `roots` plays only the root of each chord, near the root note of the key. `bass = roots` is a bass line of long notes. `bass = roots | x . . x . . x . |` gives it a rhythm.
- The report prints the name of each chord for each bar (`Am | D | G | C`), so check there what a seed gives.

### Counter-melodies

A counter-melody is a second melody that goes with a first one. It fills the gaps of the lead and makes two lines sound like a conversation. Writing a good one by hand takes care, so Songz can make it for you:

```
alto chorus = against lead
alto chorus = against lead seed 2 density 50 rules 1.5
```

`against lead` reads the notes of the lane `lead` in this place and makes a melody for them by the preferences of counterpoint:

- It moves when the other melody holds a note or is silent, and it holds when the other melody moves.
- It prefers thirds and sixths with the other melody, and it avoids seconds, sevenths and tritones.
- It prefers to move in the opposite direction, and it avoids parallel fifths and octaves.
- It moves by small steps. After a leap, it prefers a step back.
- It prefers notes of the chord on the beats, if the score has chords.
- It stays in the range of its lane (from 7 semitones below the root note of the key in the octave of the lane to 12 semitones above it), and it prefers not to cross the other melody.

These are preferences, not laws. The result can break one of them where a different one is more important.

| Option | Meaning | Default |
|---|---|---|
| `seed 2` | A different seed gives a different melody. The same seed gives the same melody. | 1 |
| `density 50` | The part of the steps that get a note, in percent, from 5 to 100. | 40 |
| `rules 1.5` | The strength of the preferences, from 0 to 3. At 0 the notes are random notes of the scale. | 1 |
| `per 2` | The steps for each beat, from 1 to 8. | 2 |

- The other lane can be a note lane or a ref lane. It can play a theme, written notes, or a counter-melody of a third lane. Two lanes cannot be the counter-melody of each other.
- If the other melody repeats each 1, 2, 4 or 8 bars, the counter-melody repeats with it.
- The report gets a `COUNTER` block for the two lanes, with no `counter` line needed. Read it: it shows the parallel fifths and the dissonant moments that stay.

### CV lanes

A cv lane writes the movement of the song: the filter that opens into the chorus, the level that fades at the end. It needs a place on each line (`filter song = set 5` for all of the song).

| What | Meaning |
|---|---|
| `set 5` | 5 V from the start of the place. The value stays after the place. |
| `ramp 2 9` | A ramp from 2 V to 9 V across the place. The value stays at 9 V. |
| `ramp 9` | A ramp from the value at that moment to 9 V. |
| `ramp 2 9 exp` | The curve: `lin` (default), `exp` (slow start, fast end: a build-up), `log` (fast start), `smooth`. |
| `hold 10` | 10 V only inside the place. After it, the value from before continues. For a short effect. |
| `\| 1 . 3 - \|` | A pattern of values. `.` and `-` keep the value. |

A value is in volts (−10 to 10), a percentage of 10 V (`50%`), or a slot voltage (`s3`).

### Which line wins

Two lines can cover the same place. These rules decide which one you hear, and they are what lets you write a pattern once and then write only the exceptions.

- **Drum, note, trig, gate and ref lanes:** where two lines are in the same place, the line that is later in the file plays. The main pattern is below all other lines. A line for one bar replaces the main pattern in that bar only. So you write the pattern one time and then write only the changes: a fill in the bar before the chorus, a silent bar, a variation in the second verse.
- **CV lanes:** at each moment, the event that started last is in use. A `hold` is in use only inside its place.

Two report lines can be in the file. They play nothing:

```
line    kick bass      # which notes of the bass start together with a kick
counter lead bass      # how two melodies move against each other
```

## The score tool

You don't have to open Rack to find out what a score does. The score tool reads a score file with the same code as the module, so its report shows exactly what the module plays.

```
make score-tool                    # builds build/score
build/score check MySong.score     # errors, warnings, and the facts about the arrangement
build/score bars MySong.score 25-32    # what each lane plays in bars 25 to 32
build/score view MySong.score      # writes the picture of the song: MySong.score.html
build/score midi MySong.score      # writes the MIDI files of the song in the folder "MySong midi"
build/score theme melody.mid MySong.score   # a theme line from a melody in a MIDI file
build/score themes key=A,dorian    # random themes, as data
build/score example                # prints an example score file
build/score hosking ...            # the notes of Hosking tracks
```

`check` gives exit code 0 if the module can load the file, and 1 if the file has an error. Each error gives you the line number, the reason, and the correct form. Fix the first error first and run the check again: one bad `section` line causes more messages on every line that uses that section.

A `WARN` line does not stop the module. `this line changes nothing` means that the lane plays the same with the line and without it. Examples are `lead verse = on` where the verse already has the lead in its `play` list, `kick before chorus 2 beats = off` where the kick does not play before the chorus, or a line that a later line replaces fully. Correct or remove a line like that. The report does not count it as an event.

### The picture

A long score is hard to hear in your head, so `view` draws it. It writes one web page that shows the song as an arrangement: time runs from left to right, and each lane has one row. The menu item **Save a picture of the score and show it** of the module writes the same file and opens it. To write the page to a different file, give its name: `build/score view MySong.score Picture.html`.

- The top band shows the sections with their names, slots and start times. A section that plays again has the same color.
- A drum hit is a vertical mark, and a higher mark is a higher velocity. A note is a horizontal mark: higher on the row is a higher pitch. A CV lane is a line.
- A box in a row is a one-time event, by the same rule as the `ONE-TIME EVENTS` block of the report. The row below the sections has one mark for each of them: a full mark is away from a section change, and an empty mark is near one.
- Move the pointer over the picture to read each lane at that step: the bar and beat, the section, the time, the velocity, the notes, and the voltage. With the keyboard, use the left and right arrow keys.
- One row of the picture holds 64 bars or less. A longer song continues in the next row, from the left. A section that runs across the end of a row has the word `continued` in the next row.
- `Zoom` changes the width of one bar.
- The text report is at the bottom of the page.

If the score has chords, a row below the lanes shows them, and the box at the pointer shows the name of the chord.

The picture shows only what Songz plays. It does not show the notes of a Hosking, because Hosking makes those itself. It does show the slot that each section selects. To see Hosking notes in the picture, write them in a `ref` lane (see "Hosking notes").

### MIDI files

The menu item **Save MIDI files of the score and show the folder** and the command `score midi` write the same files. Use them to play the song with other instruments, for example in a DAW.

```
build/score midi MySong.score
```

The files go in a folder next to the score file, with the name of the song and the word `midi`:

| File | Contents |
|---|---|
| `MySong.mid` | All lanes, one track for each lane. The track has the name of the lane. |
| `MySong - lead.mid` | One lane. There is one file for each lane. |
| `MySong - all drums.mid` | All drum lanes in one track, for one drum instrument. Only if the score has two drum lanes or more. |

What each kind of lane gives:

| Lane | In the MIDI file |
|---|---|
| note, ref | Its notes, with the `octave` and the `len` of the lane. A chord is one note for each of its notes. The velocity is 100. |
| drum | One note for each hit, with the velocity of the hit, one sixteenth note long. The note comes from the name of the lane: `kick` = 36, `rim` = 37, `snare` = 38, `clap` = 39, `hat` = 42, an open hat = 46, `tom` = 45, `crash` = 49, `ride` = 51. A lane with a different name gets a free note from 60 up. The command prints the note of each lane. |
| trig | One short note for each trigger. |
| gate | One note for each time that the gate is high, with the length of the gate. |
| cv | Not in the files: a cv lane has no notes. |

- Each file has the tempo and the meter of the score, and one marker for each section.
- The notes keep the `shift` of their lane, so a hat that is 7 ms late in the song is 7 ms late in the file.
- The files show what Songz plays. A Hosking is not in them, unless its notes are in a `ref` lane.
- A new save replaces the files of the save before it.

### How to read the report

The report is where an arrangement gets better. Each block tells you one thing about the song, and the last column says what to listen for in it.

| Block | What it shows | What to look for |
|---|---|---|
| `OUTPUTS` | The lane and the signal of each output. | Use it as the list of cables to connect. |
| `FORM` | Each section with its bars, slot and voices. A voice is a gate lane that is high, or a drum or note lane that plays, for half of the section or more. The count has only lanes of the score: a Hosking voice is not in it, unless a gate lane opens that voice. | The number of voices must change through the song. The section with the most voices must have clearly more voices than the section before it. |
| `BOUNDARIES` | For each section change: what changes early, on the line, and late. | `hard cut` means that everything changes on the bar line. Some hard cuts are good. A song with only hard cuts sounds like blocks. Stop a voice before the line, start a voice after it, or start a ramp early. |
| `ONE-TIME EVENTS` | The lines that play at one place only, for 2 bars or less. `near` = one bar or less from a section change, or from the start or the end of the song. `away` = all others. | A song with none has no surprises. Events away from a section change are the most valuable. |
| `LONGEST STRETCH WITH NO CHANGE` | The longest part where the score changes nothing. | 16 bars or more with no change is long, unless Hosking changes there. |
| `LANES` | The number of hits or notes, the range of velocity or pitch. | A drum lane with one velocity level sounds like a machine. |
| `LINE a + b` | The starts of `b` at the same moment as a start of `a`, for each section. A section that plays again is in the list only if its numbers are different. | Kick and bass that always start together make mud in the low end. |
| `COUNTER a + b` | Contrary, oblique, similar and parallel motion; parallel fifths and octaves; consonant and dissonant moments; shared rhythm. | Two melodies that move in parallel all the time are one melody. Aim for contrary and oblique motion, and for different rhythms. |

| `THEME name` | The notes of the theme, its range, its largest move, its first and last note, and each place where a form of it plays. `start` = the part of the notes that start at the same moment as a note of the plain theme. `same` = the part that also have the same pitch. | A form with `start 100%` has the rhythm of the theme, so a listener recognises it. A form with a low `start` and a low `same` is far from the theme: use it for one section, not for all of them. |
| `THEME IN THE SONG` | The sections with no form of a theme, and the notes of each lane that are not a form of a theme. | A song with one theme has a form of it in most sections. |
| `CHORDS` | The chord names for each bar of each section, and for each lane the part of its notes on a beat that are notes of the chord. | A melody with a low part can sound as if it is in a different song. `fit` moves its strong notes to the chords. A bass must be near 100 %. |

The report gives facts. It does not judge the song. That part is yours.

### Random themes

`themes` prints random themes as JSON data. It is made for a program that plays the themes, so that a person can listen and keep the good ones.

```
build/score themes key=A,dorian count=8 bars=2 seed=1
```

Each theme comes with the line for a score file (`line`), the numbers that made it, and its notes with their times in beats and their MIDI numbers for a lane with octave 3. The same `seed` gives the same themes. Each theme also has its own `seed`: `theme main = gen seed <that seed> bars <bars>` in a score file gives the same theme.

The themes come from the same generator as a `gen` theme line. It builds a theme the way a short tune is built:

- The theme starts on beat 1, on a note of the root chord.
- The notes have different lengths (sixteenth notes to half notes), and the last note is one beat or longer.
- The theme has one short idea. In a theme of 2 or 4 bars, the idea is one bar, and the next bar has the same rhythm: with the same notes and a new ending (`repeat`), with the same shape higher or lower (`sequence`), with the mirror of the notes (`mirror`), or with new notes (`answer`). A theme of 1 bar is one phrase (`free`), or half a bar and its rhythm again (`half`).
- The melody moves by scale steps most of the time. After a leap it steps back. Notes on the beats are notes of the root chord more often than other notes.
- The ending is `closed` (the last note is degree 1) or `open` (degree 5 or 2). A theme of 4 bars is open after bar 2 and closed after bar 4.

`kind=hosking` gives themes from the Hosking engine instead: all notes are sixteenth notes.

### Hosking notes

Hosking makes its notes from its settings, and the same settings always give the same notes. That means the tool can print them ahead of time, so you can write a counter-melody or a bass against a melody that Hosking has not played yet:

```
build/score hosking key=D,dorian t1=5000,16,12,8,10,6,2,0,0,0
```

The ten values of a track are the Rack parameter values of Hosking, in the order of its knobs: seed, steps, density, difference, AR, dispersion, tempo, transpose, shift, variation. (Tempo: 0 = x1/4, 1 = x1/2, 2 = x1, 3 = x2, 4 = x4.) Give `t2=`, `t3=` and `t4=` for the other tracks. The tool prints the note names and two lines for the score file:

```
track 1: seed 5000, 16 steps, tempo x1, 10 notes, C3 to A3
  notes    D3 . C3 . D3 . G3 G3 A3 A3 . . A3 A3 . G3
  score    ref hosking1 octave 3
           hosking1 song = /4 1 . 7, . 1 . 4 4 5 5 . . 5 5 . 4
```

Then `counter lead hosking1` in the score gives you the facts about your melody against the Hosking melody.

- Hosking does not start its loop again at a section change. It counts from its reset. So `song` is the correct place for a track that keeps its settings for the whole song.
- If a Hosking Snap changes the track in a section, run the command with the values of that slot, and write one line for that section (`hosking1 chorus = ...`). A line like that starts the loop at the start of the section. It agrees with Hosking only if the section starts on a multiple of the loop length.
- The lines are correct only if Hosking gets the `CLK` output of Songz, and a reset only at the start of the song.

## Steps for an agent

1. Add the module: plugin `EntangledParticles`, model `Songz`.
2. Save the patch with `save_patch`, so that the patch has a folder and a name. RackMCP can limit the folders that it saves to. The score file must be in the folder of the patch that is open in Rack. If you copy the patch to a different folder later, copy the score file with it.
3. Write the score file next to the patch file, with the same name and the extension `.score`.
4. Run `score check` on the file. Correct each error. Read the report and improve the arrangement. Repeat this until the report shows the song that you want.
5. Wait one second. Then read the module with `inspect_module` and `includeOpaqueState`. The saved values are under `module.opaqueState.data`:

   | Key | Value |
   |---|---|
   | `status` | `ok`, or `error`, or `error in the file, the last good score plays`, or `no score` |
   | `message` | The first error of the file, with its line number. Empty if the file is good. |
   | `file` | The file name that the module looks for. |
   | `bars`, `seconds` | The length of the song that plays. |
   | `text` | The text of the score file that plays. |
   | `themeSeedShift`, `chordSeedShift` | The seed shifts, 0 to 99. If one is not 0, the module plays other `gen` themes or chords than the file gives: see [Other seeds](#other-seeds). |
   | `laneView` | `true` if the display shows the notes of the lanes. |

6. Connect the cables. The `OUTPUTS` block of the report gives the output of each lane.
7. To listen to one part, set `Menu: Start bar`, then send a reset and start the clock. Set it back to 1 when you are done.
8. If the patch has no clock module, leave `CLK` with no cable and set `Menu: Play (own clock)` to 1 to start the song. Connect the `CLK` output of Songz to each module that needs the clock.

Facts that matter for RackMCP:

- The patch data of Songz changes only when the score changes. The module does not save its position, so the running song does not cause `PATCH_CONFLICT`. Hosking and Hosking Snap do not save their position either.
- When the score file changes, the patch data changes one time. Read the patch again before the next edit.
- A change of the score needs no RackMCP call at all: write the file, and the module loads it.
- To change the arrangement, change the file. Do not add sequencers, switches and counters for things that one line of the score can do.

## RackMCP numbers

| Parameter | ID | Values |
|---|---:|---|
| `Menu: Start bar` | 0 | 1 to 9999. Not saved. |
| `Menu: Score file number` | 1 | 1 to 8 |
| `Action: Reload the score file` | 2 | 1 = read the file again |
| `Menu: Loop the section that plays` | 3 | 0 = Off, 1 = On. Not saved. |
| `Menu: Solo output` | 4 | 0 = no solo. 1 to 48 = only the lane of this output plays. Not saved. |
| `Menu: Mute output` | 5 | 0 = no mute. 1 to 48 = the lane of this output is silent. Not saved. |
| `Menu: Play (own clock)` | 6 | 0 = stop, 1 = play. Only with no cable in `CLK`: with a cable, it goes back to 0. It goes to 0 at the end of the song. Not saved. |
| `Menu: Theme seed shift` | 7 | 0 to 99. Added to the seed of each `theme ... = gen` line. Saved. |
| `Menu: Chord seed shift` | 8 | 0 to 99. Added to the seed of each `chords ... = gen` line. Saved. |
| `Menu: Lane view` | 9 | 0 = the list of the lanes with `M` and `S`, 1 = the notes of the lanes. Saved. |
| `Menu: Panel theme` | 10 | 0 = Light, 1 = Dark |
| `Menu: Display color` | 11 | 0 to 5 |

`Panel theme` and `Display color` had the IDs 6 and 7 before the own clock was added. Find a parameter by its name, not only by its ID.

An agent that writes the score file does not need the seed shifts. Change the seed in the file instead, so that the file, the report and the module agree. Keep the two shifts at 0. They are for a person who listens and tries seeds.

`Solo output` and `Mute output` take the number of one of the outputs of a lane, as in the `out` word of the score. Each sets one lane, and removes the other solos (or mutes). A number with no drum, note, trig or gate lane changes nothing, and the parameter goes back. To hear one section again and again: set `Start bar` to the first bar of the section, and set `Loop the section that plays` to 1. Set these three parameters back to 0, and `Start bar` to 1, before you save the patch or measure the full song.

| Port | ID |
|---|---:|
| Input `CLK` | 0 |
| Input `RST` | 1 |
| Outputs `1` to `24` | 0 to 23 (output number − 1) |
| Outputs `25` to `48` | 28 to 51 (output number + 3) |
| Output `SLOT` | 24 |
| Output `CLK` | 25 |
| Output `RUN` | 26 |
| Output `END` | 27 |
| Output `RST` | 52 |

Outputs 25 to 48 were added in a later version. Their ports come after `END`, so that the ports of outputs 1 to 24 and of `SLOT`, `CLK`, `RUN` and `END` did not change. The `RST` output is newer still, so it has the last port, 52, although it sits between `CLK` and `RUN` on the panel. The report of `score check` gives this rule when a score uses an output above 24.

If `inspect_module` reports different IDs, use the IDs that it reports.

## Problems

| Problem | Cause and solution |
|---|---|
| The display shows `NO SCORE`. | The patch is not saved yet. Save it. |
| The display shows `NO SCORE FILE`. | The folder of the patch has no file with the name on the display. Write the file. The part "Language" starts with an example, and `score example` prints one. |
| After **Initialize**, the same song comes back. | That is correct. The song lives in the file, not in the module. Initialize sets the start bar and the file number back to 1 and reads the file again. To remove the song, remove the file and then initialize the module. |
| The display shows `FILE ERROR` and a line number. | The file has an error. The last good score keeps playing. Run `score check` for the full list. |
| Nothing plays. The display shows `EXT CLOCK` and no `PLAY` box. | `CLK` has a cable and that clock is stopped. Start the clock module (for example, `RUN` on Clocked). The song continues with the next pulse. To use the `PLAY` box, remove the cable from `CLK`. |
| Nothing plays. The display shows a box with `PLAY`. | `CLK` has no cable, so the module uses its own clock. Click `PLAY`, or connect a clock to `CLK`. |
| The song has the wrong tempo, and the `tempo` line has no effect. | `CLK` has a cable, and that clock sets the tempo. Change the tempo of the clock module, or remove the cable and use the own clock. |
| The module plays other notes than the report of `score check` shows. | A seed shift is not 0 (the display shows `SEED T+… C+…`). Use **Seeds of the themes and chords** in the menu: write the seeds into the file, or set the shifts to 0. |
| Nothing plays after the song ended. | The song stays at its end. Send a reset, then start the clock. |
| The display shows `PAUSED`. | You are using the own clock and you clicked the `PLAY` box while the song played. Click the box again to continue. |
| The time on the display does not agree with the `tempo` line. | While the song plays, the time comes from the Rack clock. Set the clock to the tempo of the score, or change the `tempo` line. |
| The song is too fast or too slow by a fixed factor. | The `clock` line does not agree with the clock. `clock 4` needs sixteenth notes: a clock module output at ×4. |
| The Snap plays the wrong slot. | Turn off **NEXT, RST, and SLOT use only slots with data** on the Snap, and set `PLAY` on. |
| A lane in the `play` list is silent. | A drum, note or trig lane needs a main pattern (a line with no place). |
| A main pattern never plays. | No section has the lane after `play`. `score check` gives a warning. |
| Hosking and the score are not together after a stop. | Connect Songz `CLK` and `RST` outputs directly to Hosking, then click **RESET** on Songz. If paused, click **PLAY**. |
| The song does not start at bar 1. | The menu item **Start at** is not at the start of the song. Click the first section on the display. |
| The song does not end. One section repeats. | `LOOP` is on. Click `LOOP` on the display. |
| A lane is silent, and its label above the output is faint. | The lane has a mute, or a different lane has a solo. Use the menu item **All lanes on (no mute, no solo)**. |
| In an old patch, Songz and the modules at its left moved to the left. | That is correct. The first version of Songz had 20 HP and 24 outputs. This version has 40 HP. When Rack opens such a patch, it moves modules in the row so that no module covers a different one. The cables stay. Save the patch. |
| An output has a number as its label. | No lane of the score uses this output. |
