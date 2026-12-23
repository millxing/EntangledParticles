# Placard

<p align="center"><img src="screenshots/Placard.png" alt="Placard panel" height="420"></p>

**Words for your patch.** Placard is a big, quiet display that shows text beautifully: headings, bold, italics, bullets, color and six typefaces. Pull its corner to make it as wide as you like, or pin the text to the screen and it floats over the patch as a caption, the same size at any zoom.

It was made for video. Write the whole narration ahead of time as **slides**, connect one cable from [Songz](SONGZ.md), and the words follow the song every time you press Play. Or let an agent narrate while it patches: it writes a small text file, and the display follows a moment later.

- [On the panel](#on-the-panel)
- [Fonts](#fonts)
- [Writing](#writing)
- [Slides that follow the song](#slides-that-follow-the-song)
- [Transitions](#transitions)
- [Pin to screen](#pin-to-screen)
- [The text file](#the-text-file)
- [For an agent with RackMCP](#for-an-agent-with-rackmcp)

## On the panel

- **Drag the bottom right corner** to change the width, from 6 to 200 HP. The lines re-wrap as you go. A module next to it stops the drag.
- **Double-click** to write. Press **Esc** or click somewhere else to finish. Undo works.
- **Right-click** for everything else: font, text size, alignment, transitions, the pinned caption, **Panel theme** and **Display color**.

Headings, bullets and numbers have the display color. The text itself is a lighter tint of it, which stays easy to read after a video service has compressed the picture.

**Auto-fit** makes the text as large as the display allows, up to 64 px, and it breaks no words.

| Auto-fit | What it does |
| --- | --- |
| **One size for all slides** (default) | The slide with the most text sets the size, so the letters do not jump from slide to slide |
| **Each slide by itself** | Each slide is as large as possible |
| **Off** | The exact **Text size** from the menu. Three marks at the bottom tell you that some text does not fit |

## Fonts

| Font | Typeface | Good for |
| --- | --- | --- |
| **Mono** (default) | Share Tech Mono | The lettering of the Entangled Particles panels. Numbers, settings and short lines |
| **Sans** | Share | The family that Share Tech Mono comes from, with natural letter widths and a true bold and italic. Longer sentences that must still look like the panel |
| **Condensed** | Barlow Condensed | Much text on a narrow panel |
| **Clear** | Atkinson Hyperlegible | Made by the Braille Institute so that no two letters look alike. Small captions and small screens |
| **Serif** | IBM Plex Serif | A story, a quotation, a calmer voice |
| **Display** | Chakra Petch | Square and technical. Titles |

The fonts are matched by eye: the small letters of all six have the same height. So you can change the font without changing the apparent size, and mix two in one line. Two is plenty for one slide.

The fonts other than Share Tech Mono, which is part of Rack, come with the plugin under the SIL Open Font License. The license files are in `res/fonts`.

## Writing

| You write | You get |
| --- | --- |
| `# Title`, `## Smaller`, `### Smallest` | headings |
| `**bold**`, `*italic*`, `***both***`, `<u>underline</u>` | styles |
| `- item`, with two spaces before it for each level | bullets |
| `1. item` | numbered steps |
| `> ` before any line, as in `> - Open the filter` | the highlight: "we are here" |
| `---` | a line across the display |
| `===` | the next [slide](#slides-that-follow-the-song) |
| Enter or `<br>` | a new line |
| `{color=#ff8800}`, `{color=red}` | color. Green, amber, cyan, magenta, white and red are the six display colors of the plugin. Also: yellow, orange, blue, purple, pink, gray and black |
| `{size=36}`, `{size=150%}` | text size. Auto-fit scales all sizes together |
| `{font=serif}` | mono, sans, condensed, clear, serif or display |
| `{align=center}` | left, center or right |
| `{background=#102030}` | the color of the display. The letters turn light or dark to suit it |
| `{/}` | back to normal |
| `\*`, `\{`, `\#` | the character itself |

A tag inside a line works up to the end of that line. A tag **on a line of its own** works for all the lines after it, until `{/}` on its own line. One tag can hold several settings: `{font=condensed size=40 color=yellow}`. A tag with a mistake in it stays visible, so you can see what to fix.

## Slides that follow the song

One Placard can hold up to 100 slides. Start each one with a line of `===`. Anything after it on that line is a note for you, and does not show:

```
{font=sans}
=== 1 intro
# One bass note
That is all we start with.
=== 2 verse
The **drums** enter
=== 3 verse bar 9
The **drums** enter
- Listen for the *filter*
=== 4 chorus
Everything {color=amber}together{/}
```

If only `{...}` tags come before the first `===`, they set the look of all the slides.

As soon as there are two slides, a jack appears at the bottom left, and a small display at the right shows the number of the slide. This is the **SLIDE** input: **0.1 V for each slide**. 0.1 V is slide 1, 0.2 V is slide 2, and 10 V is slide 100. At 0 V the page is empty and the pinned caption hides.

In Songz, a cv lane does the job, and a percentage is the number of the slide:

```
cv slide out 12

slide intro = set 1%
slide verse = set 2%
slide verse bar 9 = set 3%
slide chorus = set 4%
```

Connect Songz output 12 to SLIDE. Replay the song, and the narration replays. Jump to the chorus, and you get the slide of the chorus. Change the tempo, and each slide stays on its bar. After the song, the last slide stays; for an empty page near the end, add a line such as `slide outro bar -1 = set 0%`.

- `verse` means every verse of the song. For one of them, write `verse#2`.
- A slide that repeats the lines of the slide before it and adds one more looks like a list that grows: only the new line moves.
- With no cable, choose the slide in the menu. Double-click edits all the slides together.

**Check the timing before you play it.** Build the tool once with `make placard-tool`, and then:

```
build/placard check SONG.score SONG.placard
```

This lists the time and place of each slide, how long it stays, and how long people need to read it. It points out slides that go by too fast, never appear, or do not exist. If the lane has another name, add `lane=NAME`.

## Transitions

- **Instant**, **Fade** or **Typewriter** (5 to 200 characters per second).
- Only new lines move. Add a line to a list, and the lines above it stay still. Move the `> ` highlight to the next step, and nothing else changes.

## Pin to screen

The caption floats over the patch and under the menus. Its size is a percentage of the window, so it does not change when you zoom or scroll. Choose one of seven places in the menu, or drag it where you want it. Right-click it for the same menu as the panel. An empty text hides the caption.

## The text file

- A saved patch: `<patch name>.placard`, in the same folder as the patch.
- A patch with no name yet: `Placard/untitled.placard` in the Rack user folder. A file left over from an earlier session is ignored.
- More than one Placard in a patch: give each its own **File number**. Number 2 reads `<patch name>.2.placard`, and so on up to 8.

Placard looks at the file ten times per second. The patch also keeps a copy of the text, so it opens correctly without the file. If both exist, the file wins. When you edit on the panel and there is a file, the file gets your changes. The limit is 64 KB.

Save the file as UTF-8, as nearly every editor does today. Placard also reads a file from an older Windows editor: the accents stay accents, and a character that it cannot read shows as `?`.

## For an agent with RackMCP

### Narration for a song

1. Write all the slides to `<patch>.placard`, next to the patch and its `.score`. Use one `===` line for each slide, with its number and place as a label.
2. Add the `cv slide` lane to the score, on a free output, with one `set N%` line for each place.
3. Run the timing check above and fix what it reports.
4. Connect that Songz output to Placard input 0. Set the look with the parameters below.
5. Read `slides` in the saved data: it must be the number of slides that you wrote. The data does not show the slide of the cable, so that the slides do not disturb RackMCP edits while the song plays.
6. Save the patch. It keeps a copy of the slides. Keep the `.placard` file with the patch and the score.

### Narration while you patch

1. Add `EntangledParticles` / `Placard`. Read `file` in `inspect_module` with `includeOpaqueState: true` (`opaqueState.data.file`): that is the path to write. `~` is the home folder. Read it again after the patch is saved under a new name.
2. Set the look once with `set_parameter`. Every parameter change is an Undo step; a change of the file is not.
3. Narrate by writing the **whole text** to the file each time. Write the text **before** you start the RackMCP edit that it describes. Do not write it between a preview and its commit: the text is part of the patch data, so the commit can fail with `PATCH_CONFLICT`.
4. Give people time to read: about 3 words per second, plus one second. With the typewriter, add the number of new characters divided by its speed.
5. For a video, one or two short sentences or a list of up to five steps reads best. Pin the caption when the view zooms or scrolls.

| Parameter | Name | Values |
| --- | --- | --- |
| 0 | Width (HP) | 6 to 200. Stops at the next module |
| 1 | Font | 0 Mono, 1 Sans, 2 Condensed, 3 Clear, 4 Serif, 5 Display |
| 2 | Auto-fit | 0 off, 1 each slide by itself, 2 one size for all slides |
| 3 | Text size (px) | 8 to 120, with Auto-fit off |
| 4 | Align | 0 left, 1 center, 2 right |
| 5 | Vertical position | 0 top, 1 middle |
| 6 | Transition | 0 Instant, 1 Fade, 2 Typewriter |
| 7 | Typewriter speed | 5 to 200 characters per second |
| 8 | Pin to screen | 0, 1 |
| 9 | Pinned: place | 0 bottom, 1 top, 2 middle, 3 bottom left, 4 bottom right, 5 top left, 6 top right, 7 where it was dragged |
| 10 | Pinned: width | 15 to 100 % of the window |
| 11 | Pinned: text size | 1 to 15 % of the window height |
| 12 | File number | 1 to 8 |
| 13 | Slide (with no cable at SLIDE) | 1 to 100 |
| 14 | Panel theme | 0 Light, 1 Dark |
| 15 | Display color | 0 Green, 1 Amber, 2 Cyan, 3 Magenta, 4 White, 5 Red |

The only port is input 0, `SLIDE`.
