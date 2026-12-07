# Bounce: how it works

Bounce is a VCV Rack module. It simulates a ball that bounces inside a bowl. The module sends the ball's left-to-right position out as a voltage.

## The ball

- The bowl is a half circle. The ball moves under gravity.
- There is no friction and no energy loss. The ball bounces forever.
- You choose where the ball starts (the **start X**). It begins at rest on the rim of the bowl, then falls.
- Start X is a number from 0 to 10000. 0 is the left rim. 10000 is the right rim. 5000 is the center.
- A ball that starts at 5000 falls straight down and straight up. It stays in the center. Any other start gives a more complex path.
- The path is fully set by the start X. The same start X always gives the same path.

## Controls

| Control | What it does |
|---|---|
| **SPEED** | How fast the ball moves. 0 pauses it. At 10, the simulation runs at half its natural speed. At 20, one simulated second takes one real second. At 100, the simulation runs five times as fast. The ball follows the same path at each speed. |
| **INITIAL** (input) | Sets the start X. 0 V = 0, 10 V = 10000. A new voltage drops the ball again from the new start. Voltages outside 0–10 V are clamped. |
| **S&H** (input) | Sample and hold. A rising edge (1 V or more) captures the current position. The output holds that value until the next trigger. The ball keeps moving. |
| **RESET** (input) | A rising edge (1 V or more) drops the ball again from its start X. The motion then repeats. |
| **X** (output) | The ball position as a voltage. Without a cable in S&H, the output follows the ball continuously. |

## Display

- **POLY**: the number of channels the module outputs now.
- **OUT**: the output voltage range.
- **INIT**: the start X of channel 1 (0–10000).

## Menu (right-click the module)

- **Output range**: 0–10 V, 0–5 V, 0–3 V, 0–2 V, 0–1 V, ±10 V, ±5 V, ±3 V, ±2 V or ±1 V.
- **Polyphony**: 1 to 16 channels. This applies only when INITIAL has no cable.

## Polyphony

- With a cable in INITIAL, the module has as many channels as the cable. Each channel is its own ball with its own start X.
- Without a cable in INITIAL, the menu sets the channel count. Each channel gets a random start X.
- Reset and S&H work per channel when you send them polyphonic signals. A mono signal controls all channels.

## Repeating a result you like

1. Look at **INIT** in the display.
2. Convert it to a voltage: divide by 1000. Example: INIT 4821 is 4.821 V.
3. Send that voltage to INITIAL. The ball follows the same path as before.

Random starts are rounded to whole numbers from 0 to 10000. This is why the number in INIT reproduces the path exactly.

To repeat the path every time, also send a pulse to RESET. A reset restarts the motion from the start X.

## Good to know

- Rack does not save the ball position. When you load a patch, the ball starts again. Random starts will be new numbers.
- The module saves the range and polyphony menu settings.
- Fast changes in INITIAL (audio rate) drop the ball again and again. The path will not develop.
- The simulation runs in small fixed steps (0.5 ms of simulated time). The path does not depend on the audio sample rate.

## Bounce View (expander module)

Place Bounce View directly to the right of Bounce. It needs Bounce next to it. Without Bounce, it shows nothing and its outputs are 0 V.

- It draws the bowl with the ball and a trail. The picture is turned 90°, so the ball falls to the left. This is only for the picture; the real motion is the same.
- The trail fades over the last 4 bounces. Older parts disappear.
- **CH** knob: which channel you see. Bounce can have up to 16 balls. The view shows one at a time.
- **Y** output: how high the ball is. Same voltage range as X. Rim = top of the range, bottom of the bowl = bottom of the range. It carries all channels.
- **HIT** output: a short 10 V pulse at every bounce. It carries all channels.
- **Color:** right-click the module and choose "Animation color". The choice is saved with the patch.
- Tiny hops near the wall do not count as bounces. A bounce must hit the wall at a speed of 0.1 or more. Without this rule, a ball that starts at the very edge would fire thousands of pulses a second.
