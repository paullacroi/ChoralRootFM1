# ChoralRoot: the looper

This is the looper of the SMK-37 builds, and of the FM-1 up to 0.46. From the 0.46-seq builds the FM-1 has a step
sequencer in its place: [the manual's section 10](MANUAL.md#10-the-sequencer) and [SEQUENCER.md](SEQUENCER.md).
The text below is section 10 of the manual as it was for 0.46; the rest of [the manual](MANUAL.md) applies to the
SMK-37 as it says.

## The looper

The looper records **what you play on the root keys, as chords**: which root, which chord, when and for how long. It
does not record audio. When the loop plays, the chords go through the instrument again, so the loop follows the sound
you choose now, the voicing on KNOB 1, the performance mode and the bass. The tempo changes its speed, never its
pitch.

**Bass notes played by hand.** With Single = `Split Bass` the keys below the split play the bass part, and the looper
records them as bass notes: the loop plays them back with the bass sound, and on the bass channel of MIDI out. Which
side a note is on is decided when you record it and kept with the loop: you can set Single back to Full, move the
split point or change the keyboard layout while the loop plays, and its bass line stays on the bass and its other
notes stay on the chord sound. That holds in every record mode, for steps entered in Step mode, after an undo, in a
saved slot and in a backup. The bass register (KNOB 2 on the view) still moves a looped bass line by octaves, as it
moves the bass keys; the chord voicing does not touch it. You can play bass by hand over a looped bass line: the
bass part is one voice, so the note played last is the one you hear. If you turn Split Bass off and switch the bass
on while such a loop plays, the bass follows the loop's chords and the recorded bass notes play as well, on the
same single voice. Loops recorded before 0.18 are unchanged: bass-side notes in them were stored as ordinary notes
and keep the chord sound.

### Recording and playing

| Button | What it does |
| --- | --- |
| **REC** tap | record, in the way the record mode says (below). While recording: ends the take. While armed or counting in: cancels |
| **LOOP** (PLAY) tap | play / stop. While recording: ends the take |
| **REC** held | undo the last layer (the screen shows how many layers are left); the first layer stays: `nothing to undo` |
| **GLO** held + **REC** | the next record mode (`Rec: Overdub`); it records nothing |
| **LOOP** held | the PLAY menu |

With the settings a new FM-1 has (length Free, mode Overwrite):

1. Tap REC. REC lights, the top line reads `Rec · Overwrite`, the message says `rec: play to start`.
2. Play. The first chord starts the take; REC blinks and the top line counts bars and beats (`Rec 2.3`).
3. Tap REC or LOOP. `loop recorded`: the loop plays at once, at the length you played.
4. LOOP stops and starts it. The loop is in memory now; **hold SAVE** to keep it over a power-off
   ([Slots and saving](#slots-and-saving)).

Tapping REC again starts over: the loop stops and REC is armed, and the old loop is replaced only when you play the
first chord. Tap REC once more before that and it is `cancelled`, the old loop intact.

The lights and the top line tell you where you are: REC lit is armed, REC blinking is recording, LOOP lit means the
slot holds a loop, its green light means it plays. The small dial at the right of the top line fills once per loop;
it carries a red dot while REC is armed (steady) or recording (blinking).

### The PLAY menu

Hold LOOP. The menu stays open like any layer (OCT-, OCT+, HOME or holding LOOP again closes it), and you can keep
playing and recording with it open.

<img src="manual/play-menu.png" width="240" alt="The PLAY menu: Loop 1, empty; ten slot boxes; the record mode Overwrite; the length Free; cells Length, Rate, Quantize, Count-in; the bottom line 1/2, keys: play, GLO: loops">

| Control | In the PLAY menu | Default |
| --- | --- | --- |
| PRESETS | the **slot**, 1 to 10 (the strip at the top: a filled box holds a loop; a small square in its corner: changes not saved yet) | 1 |
| ALGORITHM | the **record mode**: Overwrite, Advance, Overdub, Replace, Step | Overwrite |
| SELECT | the **page**: 1 or 2 (the bottom line shows `1/2` or `2/2`) | 1 |
| page 1, KNOB 1 | **Length** of the next take: Free, 1, 2, 4, 8 or 16 bars (also shown big in the middle) | Free |
| page 1, KNOB 2 | **Rate**: x1/16, x1/12, x1/8, x1/6, x1/4, x1/2, x3/4, x1, x1.5, x2, x4 | x1 |
| page 1, KNOB 3 | **Quantize**: none, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 | none |
| page 1, KNOB 4 | **Count-in**: On or Off | On |
| page 2, KNOB 1 | **Level**: how loud the loop plays, 0 to 100 (0 mutes it) | 100 |
| page 2, KNOB 2 | **Beat**: On or Off, the metronome or the drums, as the SEQ menu's preset says ([Tempo and metronome](MANUAL.md#9-tempo-and-metronome)). Called Metronome until 0.39. KNOB 3 and 4 do nothing on this page | Off |
| OPT (GLO) tap | **what the keys do** in the menu: play, or the loop shortcuts (below). The bottom line says which. The Options do not open from here | play |
| EDIT | the **loop editor** ([below](#the-loop-editor)) | |
| SEQ | leaves the PLAY menu, back to the main screen (its light is lit while the menu is open) | |

While a loop records or plays, the middle of the menu is a timeline: the bars, a line of marks for each layer, the
playhead. These settings are kept by a global save (SAVE held), like the rest of how the FM-1 is set up to play.
(Until 0.17 SELECT set the length, Level was on KNOB 3 and the keys' job was also a cell on KNOB 4.)

- **Length.** Free: REC arms, the first chord starts the take, and it is as long as you play. With a number of bars,
  REC starts a one-bar count-in (the screen counts the beats down inside a red ring, with a click), then records
  exactly that many bars and plays by itself. Ending such a take early rounds it up to whole bars.
- **Rate** makes the loop run faster or slower against the tempo: x2 plays it twice in the time it took to record, x1/2
  takes twice as long. The loop stays locked to the clock: it does not drift, and a loop that is a whole number of
  bars long starts on a beat again at every rate but two (at x3/4 and x1.5 its start falls between the beats for some
  of its rounds, as three against four does). The slow end, x1/6, x1/8, x1/12 and x1/16, is for long loops: at x1/16
  the loop takes sixteen times as long, so a one-bar loop lasts sixteen bars. The pitch never changes; the sound, the bass, the performance mode and
  the effects are the ones of now. **Changing it while the loop plays takes effect when the loop next starts**, so
  nothing jumps or cuts off in the middle; stopped, it applies at once. The metronome, the count-in and MIDI clock out
  stay the tempo's. The dial in the top line and the timeline follow the loop's own time. If you record while the
  rate is not x1, the take is stored so that it plays back, at that rate, exactly as you played it; Length then counts
  the loop's own bars (at x2, a 4-bar take lasts 2 bars of the metronome).
- **Count-in** Off skips the count: with a number of bars the take then starts the moment you tap REC.
- **Quantize** moves the starts of the chords to the nearest grid point when a take you played ends. It has no part in
  Step entry or the loop editor, whose steps are always sixteenths: while the record mode is Step the cell reads
  `1/16`, greyed, and KNOB 3 answers `Step: always 1/16` (your Quantize setting is kept for the other modes).
- **The keys.** `keys: play` (the default): the keys play as usual with the menu open. Tap OPT for `keys: loops`
  (OPT lit): the white keys D4 to F5 pick slots 1 to 10, D#4 held for a second clears the loop (`hold to clear`,
  then `loop cleared`), F#4 is undo. Tap OPT again to play.

### Record modes

The record mode decides what a REC tap does when nothing is being recorded. You set it with ALGORITHM in the PLAY
menu, or from anywhere but the sound editor with a shortcut: **hold GLO and tap REC**. Each tap goes to the next
mode, Overwrite, Advance, Overdub, Replace, Step and round to Overwrite again, and a message names it
(`Rec: Overdub`). The shortcut never starts, arms or stops a recording, and in the loop editor it does not clear the
step (REC alone does that there). If you change the mode while you are recording, overdubbing or entering steps,
with the shortcut or with the knob, what you are doing goes on and ends as it began; the new mode counts from the
next REC.

| Mode | REC on an empty slot | REC when the slot holds a loop |
| --- | --- | --- |
| **Overwrite** | a new take | a new take that replaces the loop (it is replaced when the take starts) |
| **Advance** | a new take | moves to the next slot (after 10 comes 1), saves the loop it leaves, and records a new take there |
| **Overdub** | a new take | arms an overdub (it starts the loop if it was stopped): the next chord opens a new layer on top. REC ends the layer; LOOP ends it and stops |
| **Replace** | a new take | as Overdub, but while you hold a chord the older chords under it are taken out. Undo brings them back |
| **Step** | step entry | step entry (the loop there is replaced when you finish) |

While an overdub is armed or running the top line reads `Dub 3.2` (`Rep 3.2` for Replace).

**Step entry** writes chords one step at a time, with no clock running, the way a step sequencer does. **A step is a
sixteenth note: 16 steps are a bar** of 4/4 (12 in 3/4 and 6/8), and a pattern has up to **64 steps** (four bars). The
PLAY menu shows the pattern as rows of 16 steps, the filled ones red, the cursor outlined, and the cursor's step
number.

- Play a chord and let go: it is written on the cursor's step, one step long, and the cursor moves on. You hear the
  chord as you enter it.
- **Each new root is a new step.** You can keep the chord key (MAJ, MIN, ..) held down and tap one root after another,
  or latch the chord with LOCK and tap roots: every root you press after letting the last one go takes the next step.
- Keys held **together** go on one step: a second root pressed while the first is still down, or a bass note under a
  chord with Split Bass.
- OCT+ is a rest (the cursor moves on). OCT- goes back one step; nothing is erased.
- REC finishes and leaves the loop stopped (`steps recorded`); LOOP finishes and plays it.
- With Length = **Free** the loop is exactly the steps you entered: three chords make a loop three steps long, up to
  64. After the 64th the pattern is full: another chord is refused (`64 steps: full`).
- With a Length in bars the pattern has that many bars (1 bar = 16 steps, 2 = 32, 4 = 64) and the cursor wraps at its
  end. A pattern cannot be longer than 64 steps: with Length 8 or 16 bars, step entry uses 4 bars and says so (`Step:
  4 bars (64 steps)`). Takes you play by hand keep the full 8 or 16 bars.
- **Rate** scales the pattern like any loop: at x1 a step is a sixteenth, at x2 a thirty-second, at x1/2 an eighth.
  At the slow end a step is long: a dotted quarter at x1/6, a half note at x1/8, three quarters at x1/12, and **a whole
  bar at x1/16**, so 64 steps are 64 bars. A step's ratchet, its 1/4, 1/2 and 3/4 lengths and its condition stretch
  with it (at x1/16 a ratchet x4 plays four quarter notes in the bar).
- Quantize does nothing here (see above).

### The loop editor

On the main screen, tap **SEQ**. The loop in memory is shown as a pattern of steps, and you can
change it one step at a time. **SEQ goes round three places**: the main screen, the loop editor, the PLAY menu, and
the main screen again. So from the editor one tap of SEQ is the PLAY menu (the slots, the record mode, Length, Rate,
the metronome) and one more is back where you started. In the PLAY menu **EDIT** opens the same editor. (Outside the
PLAY menu EDIT is the sound editor, as ever.) SEQ does not open the editor from another layer, the Options or the
sound editor, and not while a take is being recorded (`end the take first`). **Hold SEQ** in the editor for the
beat's menu (the metronome or the drums; new in 0.40): the editor closes under it.

<img src="manual/loop-editor.png" width="240" alt="The loop editor, page Step: a row of sixteen steps, three red, the second outlined, a white bar along its foot and the next three; Am, step 2/16; cells Note len 4, Steps 16, Chance 100%, Velocity 100">
<img src="manual/loop-editor-trig.png" width="240" alt="The loop editor, page Trig: the same row, the second step with two ticks at its top and a blue strip at its right; Am +2 under the grid; cells Ratchet x2, Condition 1:2, Voicing +2, Transpose A4">

The grid is the same as in Step entry: **sixteenth-note steps, 16 to a row, four rows: all 64 steps of a pattern on one
screen.** A red step has a chord or a note starting in it. A dark red step has nothing starting in it, but a longer
note from an earlier step is still sounding there. Grey steps are empty. The outlined step is the selected one (the
outline pulses, bright and dim); its chord is named under the grid, and if the step has a Voicing of its own, that
follows the name in blue: `Am +2`. **That name is always the selected step's**, whether the loop plays or not; only
while you hold keys down does it show the chord you are playing instead. While the loop plays, the step being played
lights up white, and **the chord or note the loop is playing is named in blue at the left of the page's name**
(`Step` or `Trig`, which stays where it is). It stays there until the next step that sounds, and goes when the loop
stops.

What a step shows:

- **The white bar is the selected step's length.** It starts on the selected step and runs along the foot of every
  step its notes sound in: one step, one cell; four steps, four cells, on into the next row and round the loop's end
  if the note is that long. A Note len of `1/4`, `1/2` or `3/4` is a bar a quarter, half or three quarters of the cell
  wide. Only the selected step has a bar. An empty step has none.
- **The colour is the velocity.** Red is the usual 100. Softer steps go darker and cooler, down to plum; louder ones
  go lighter, up to peach.
- **A strip down the right side is the Chance.** Yellow, and dimmer the less likely the step is: bright at 90 %,
  nearly black at 10 %. At 100 % there is no strip. **If the step has a Condition the strip is blue** (and dimmer with
  the Chance in the same way).
- **Small ticks along the top are the Ratchet**: two, three or four of them.

| Control | In the loop editor |
| --- | --- |
| PRESETS | the **step**: the cursor, a step a click, round and round. The screen shows `step 2/16` and the chord in it. **While the loop is stopped, the step you land on plays**, as the loop would play it (its length, its voicing, its ratchet), so you can hear your way along the pattern; an empty step is silence, and the next click ends what is sounding. While the loop plays you hear the loop, not the step. Nothing is recorded by this. **GLO held + PRESETS** jumps 8 steps a click. (PRESETS never changes the sound or the slot while the editor is open) |
| SELECT | the **page**: `Step` and `Trig`. The page's name is at the top, the bottom line begins `1/2` or `2/2` |
| ALGORITHM | the selected step's **Voicing**, on either page. **GLO held + ALGORITHM** jumps between `Follow` and `0`: from either one a click gives the other; from any other value a click clockwise gives `0`, the other way `Follow`. (On the main screen GLO + ALGORITHM is the bass sound's engine; in the editor it is this) |
| the keys | play a chord or a note: it **replaces** what is in the selected step, and you hear it. Keys pressed together all go into the step. **Only what you play goes in**, also while the loop plays: never the loop's own notes. The step has the chord as soon as you let the keys go, with LATCH on too. The cursor stays on the step; turn PRESETS to move on |
| OCT-, OCT+ | the **octave**, as on the main screen: what you play into a step next is entered there |
| REC tap | **clears** the selected step, its notes and its settings (REC does not record here) |
| **Page 1, Step** | |
| KNOB 1 | **Note len**: how long the selected step's notes sound: `1/4`, `1/2` or `3/4` of a step, then 1 to 64 steps. **Nothing else moves**: the other steps stay where they are and the loop keeps its length. The white bar along the foot of the selected step and the steps after it shows how far the note reaches |
| KNOB 2 | **Steps**: the loop's length, 1 to 64 steps, a step a click. Shorter hides the last step, longer brings it back; past what there was, longer adds an empty step. **GLO held + KNOB 2** goes straight to the next of 8, 16, 32, 48 and 64 steps (in 3/4 and 6/8: 12, 24, 36, 48) |
| KNOB 3 | **Chance**: how often the step plays, 100 % down to 10 % |
| KNOB 4 | the step's **Velocity** |
| **Page 2, Trig** | |
| KNOB 1 | **Ratchet**: Off, x2, x3, x4: the step's notes are struck two, three or four times within the one step |
| KNOB 2 | **Condition**: on which passes of the loop the step plays: Always, `1:2` `2:2`, `1:3` `2:3` `3:3`, `1:4` .. `4:4`, `1st`, `not 1st` |
| KNOB 3 | **Voicing**: Follow, or a voicing of its own, -12 to +12 (the same as ALGORITHM; with GLO held: `Follow` / `0`) |
| KNOB 4 | **Transpose**: moves the selected step's notes up or down, a semitone a click. A C major chord one click up is C# major. The cell shows the step's root note (`C#4`), and while you turn, how far you have moved it (`+1`) |
| LOOP tap | play / stop, as ever, so you hear the edits in place. The cursor does not follow the playback; the white step does |
| REC held | the looper's undo (see below) |
| SEQ, EDIT (tap or hold), LOOP held | close the editor, back to the PLAY menu. Nothing to confirm: an edit is done when you make it. The bottom line says `SEQ: back` |
| HOME | closes the editor and the PLAY menu: the main screen |

**Ratchet, Condition, Chance and Voicing belong to the step**: to everything that starts in it, the chord and, with
Split Bass, the bass note. The grid shows them: ticks for the ratchet, the strip for the chance and the condition, the blue
number after the chord for the voicing (above). An empty step has none of them (the cells show `-`); clearing a step clears them; playing new notes
into a step keeps them.

- **Ratchet.** x2, x3 or x4 strikes the step's notes that many times, evenly spaced inside the one step. Each strike
  is as long as its share of the step; with a Note len of `1/2` it is half of that, so the strikes are short with gaps
  between them. **With a Note len longer than one step, the last strike is held to the end of the note.** Ratchet x2
  with Note len 2: a note half a step long, then one a step and a half long. Ratchet x4 with Note len 4: three notes
  a quarter of a step long, then a fourth that lasts three and a quarter steps. The held note sounds over the steps
  after it, as any long note does.
- **Transpose.** It changes the notes stored in the step: every chord and note that starts in it, the bass note too,
  moves by the same number of semitones. Nothing else changes: the chord type, its length, its Ratchet, Condition,
  Chance and Voicing stay. It always moves by semitones, also with Key Mode on (Key Mode decides what the keys play,
  not what is already in a loop). No note can go below the lowest or above the highest MIDI note: a click that would
  take one there does nothing (`no higher`, `no lower`). There is no undo for it; turn it back.
- **Condition.** `1:2` plays on the first of every two passes of the loop, `2:2` on the second; `1:3`, `2:3`, `3:3`
  and `1:4` .. `4:4` the same over three and four passes. `1st` plays only the first time round, `not 1st` every time
  but the first. The passes are counted from the moment the loop starts playing: stop and start, and it is pass 1
  again.
- **Chance.** 100, 90, 75, 60, 50, 40, 25 or 10 %: each pass, the step plays or stays silent by that chance. The
  whole step decides together: its chord, its bass note and all the strikes of its ratchet. With a Condition as well,
  both have to say yes.
- **Voicing.** `Follow` is the voicing as it is set when the loop plays (KNOB 1 on the main screen), as every loop
  plays. A number gives that step's chords their own voicing, whatever the live one is. Single notes and bass notes
  have no voicing, so it does nothing to them.
- **These four are kept for the first 64 steps of a loop.** In a take longer than that, the steps on its later pages
  show `-` for them.

Things to know:

- **A long note sounds over the steps after it, and those steps still play.** A chord four steps long with another
  chord on the next step: both sound together for three steps, as if you had held one and played the other. (The loop
  plays up to eight chords at once; a ninth takes the place of the one that would end first.) A note longer than the
  rest of the loop sounds on across the loop's start.
- **A chord played on a step keeps that step's note length.** Set a step to 4 steps long, then try other chords on it:
  each is 4 long. On an empty step a chord is 1 step long.
- **A loop you played by hand** opens too, at any Quantize setting. Its chords are shown on the sixteenth grid: a chord
  belongs to the step it starts in. **Nothing is moved**: a chord you played a little early or late keeps its exact
  timing until you replace that step (the new chord starts on the step). Its Note len shows the steps it reaches into
  (a part of a step counts as one, unless it is exactly a quarter, a half or three quarters of a step); turning
  KNOB 1 to a whole number makes it end on the grid.
- **A loop longer than 64 steps** (a long take) is shown 64 steps at a time; the cursor walks through all of it and the
  screen follows (`step 70/128 · p2`). KNOB 2 can make such a loop shorter, not longer.
- **A step loop made with an earlier 0.18 test build**, whose steps were as long as the Quantize value, plays as it
  did. Here it shows on the sixteenth grid: quarter-note steps are a chord on every fourth step, 4 steps long.
- **An empty step**: its Note len, Chance and Velocity cells, and the four on the Trig page, show `-`.
- **An empty slot** opens as an empty pattern of the set Length (Free: one bar, 16 steps; 8 or 16 bars: 64 steps).
  Leave without entering anything and the slot is empty again.
- **Split Bass:** a note played on the bass side replaces the step's bass notes only, a chord on the other side only
  the chords, as when recording.
- **Steps hidden by KNOB 2** are kept only while the editor is open: when you close it they are gone. A save while it
  is open writes the loop as it sounds.
- **Undo.** There is no undo of a single edit. The first edit also folds the loop's layers into one (what a Replace
  layer had taken out is gone for good), so after an edit REC held says `nothing to undo`. The way back is the last
  save: **GLO + SAVE** brings the saved loop back. Opening the editor and closing it without an edit changes nothing.
- Edits are in memory, like everything you record: hold SAVE to keep them.

### Slots and saving

There are ten slots. One loop is loaded at a time, and it lives in memory: **recording, overdubbing, undoing, clearing
and editing change the loop in memory, not the slot.** The slot is written in two cases only:

- **SAVE held** (the global save, [What the FM-1 remembers](MANUAL.md#what-the-fm-1-remembers)): the loop goes to its slot
  with everything else. The PLAY menu shows a small square in the corner of a slot whose loop has changes not saved
  yet.
- **When you move to another slot** (PRESETS in the PLAY menu, a white key with the keys on loops, or REC in
  Advance mode): the loop you leave is saved to its slot first (`loop 2 · saved 1`), so a slot keeps what was
  recorded in it. At once when the loop is stopped; when it plays, the switch happens at the end of the cycle
  (`loop 2: next cycle`) and the loop left is written when the loop next stops.

So if you record over a loop you liked, it is not lost: **GLO + SAVE** held for a second brings back the loop as it
was last saved, and so does switching off and on. And nothing is written while you record or play, so the looper
never interrupts the sound by itself. (Until 0.17, and in the first 0.18 builds, a loop was saved every time it
stopped.)

- Clearing a loop and saving (or leaving the slot) empties the slot.
- SAVE held while a loop plays or a take is open waits: `saves at stop`, and it is written when the loop stops.
- The SAVE-held `Loops` screen of 0.17 (Save / Load / Delete on the white keys) is gone. To copy nothing is needed
  any more; to empty a slot, clear its loop and save.

Limits: 512 chords in a loop over at most 32 layers; reaching the limit ends the take (`loop full`).

Incoming start, continue and stop (USB, Bluetooth, and the FM-1's TRS jack) do what the LOOP (PLAY) button does,
with MIDI Clock set to Out (the default) or In; Off ignores them. Start also starts the Arp and Pattern again from
their first step. With MIDI Clock set to Out the FM-1 sends start and stop with the loop, except for a start or stop
that came in: it is not sent back. Set to In, the tempo follows the incoming clock too, and the loop keeps time with
the clock's pulses themselves: it stays with the master however long it plays, even at a tempo between two whole BPMs.
Every pulse counts, however unevenly a computer or a USB cable delivers them (new in 0.37; until 0.36 pulses that came bunched
together were dropped and the loop slid behind, GitHub issue 39), the pulse after a start is the loop's first beat,
and with the same clock on two inputs (USB and the TRS jack) the first one is followed. If the pulses pause the loop
waits for them; if the clock stops for more than a second without a stop, the loop plays on at the tempo.

More detail: [LOOPER.md](LOOPER.md), [LOOPER-MODES.md](LOOPER-MODES.md).
