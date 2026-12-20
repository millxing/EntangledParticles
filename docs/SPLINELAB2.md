# SplineLab

SplineLab is a 16 HP oscillator that you draw. Sketch one cycle of a wave, tell each node where it should travel, and then move the wave with four knobs or four CVs. It runs continuously. Rack loads earlier SplineLab 2 patches with this oscillator. The original curve instrument loads as SplineLab Legacy in older patches.

![SplineLab panel](screenshots/SplineLab2.png)

## First sound

You can hear what SplineLab does in a minute. Connect OUT to a mixer, and start with the mixer level low. Turn MOD A clockwise from 0% to 100% and listen to the wave change. Select A in the display to see the paths of the two peaks. Now let a CV do the turning: connect a slow 0 to 10 V LFO to the CV input below MOD A, and turn MOD A clockwise to set the depth.

For more starting points, right-click the panel and select **Load waveform** to try Bend, Pinch, Hollow, Teeth, Fold or Vowel. These choices replace the drawing and its four assignments. Your knob settings stay the same.

## Edit the wave

There are two things to draw: the wave itself, and where each node goes when you modulate it.

- Select **DRAW** to shape the wave. Drag nodes to move them. Double-click an empty space to add a node or a node to delete it. The range is 2 to 16 nodes. The + button inserts a node in the widest gap. The − button removes the last node.
- Select **A**, **B**, **C** or **D** to set destinations. Drag from an original node to the position you want at 100% modulation. Drag an arrow to adjust it. Double-click the arrow or its node to clear that assignment.
- Each knob controls all its paths, so one knob can move several nodes at once. Without a cable, the knob sets the position. With a cable, it sets the maximum depth. Turn the knob fully counterclockwise to stop movement.
- Horizontal travel uses up to 90% of the original gap in the direction of movement. The two ends of the graph join. Nodes share the gap when they move toward one another. Vertical travel is in volts, limited to ±5 V at each node.
- The gray trace shows the drawing. The bright trace shows voice 1 after node movement, before level and output filtering, so you can always compare what you drew with what is playing.

## Modulation inputs

A–D use 0 to 10 V. With the knob fully clockwise, 0 V leaves the node at the start, 5 V moves it halfway and 10 V moves it to the end. Negative voltages act like 0 V, so to use the full cycle of a ±5 V LFO, add a 5 V offset before the input.

Spline tension is fixed at Medium. When you load older patches, check the sound if you used a different tension, bipolar modulation or a negative FM amount. Negative FM amounts load at zero.

## Hard sync

SYNC restarts the waveform when the signal rises to 1 V. It must fall to 0.1 V or less before the next reset. A lower sync pitch can change the sound, and that is where the classic sync tones come from. With SplineLab at 240 Hz, a 120 Hz sync pulse arrives after two complete cycles, so nothing is cut. A 160 Hz pulse interrupts the second cycle halfway through. For a sync sweep, hold the sync pitch steady and turn FREQ.

## Pitch and level

FREQ adjusts pitch by one octave each way. The default pitch is C4. OCTAVE selects −2, −1, 0, +1 or +2. Older patches with a wider shift load at the nearest limit.

SplineLab is polyphonic throughout: V/OCT, SYNC, FM, VCA and A–D accept up to 16 voices, so each voice of a chord can have its own pitch, its own sync, its own level and its own wave shape. A rising sync pulse restarts the cycle. FM is linear. FM AMT runs from 0 to 100% and starts at 0%. With FM AMT fully clockwise, −5 V stops phase advance and +5 V doubles the rate. The VCA input accepts 0 to 10 V.

Level compensation starts on. Saved patches keep their setting. The oscillator always uses 4× oversampling. The LFO range changes the base rate to 1 Hz and disables DC removal, compensation and oversampling.
