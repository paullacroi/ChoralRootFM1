# ChoralRoot FM-1 — the step sequencer (design 2026-12-14, built in 0.46-seq.1)

This is the design of the step sequencer that replaces the looper on the FM-1. It is built: the 0.46-seq builds of the
fork (branch `feature/seq`). The player's description is the manual's section 10 (docs/MANUAL.md "The sequencer");
where the build differs from this design, ["As built"](#as-built-046-seq1) says how.
- **What it replaces:** the looper's record modes, the PLAY menu, step entry, the loop editor and the ten loop slots
  (docs/LOOPER.md, docs/LOOPER-MODES.md).
- **Where:** FM-1 builds only, under `CR_SEQ`. The SMK-37 builds keep the looper unchanged, byte for byte.
- **Mock-ups:** `design/choralroot-fm1-seq-screens.png`, drawn by `design/make_seq_mockups.py`.

## Why

The owner (2026-12-14): the sequencer "est très dure à prendre en main"; he asked for something closer to MONO2K,
SLOOP or Melodee while keeping every engine and ChoralRoot's harmony.

The evaluation of the three, recorded in HISTORY.md:
- None can be taken as it is. Each is a whole firmware, and its sequencer is welded to its own tracks, voices and
  store.
- None keeps a chord as a chord.
- MONO2K's model is the easiest to pick up:
  - the white keys are the steps;
  - tap a step to place it;
  - hold a step and turn a knob to set it.
- MONO2K's core is the most portable: about 7 KB, with three calls into its voices.

So this sequencer follows MONO2K's model, written for ChoralRoot. It takes from MONO2K (InigoHernandez/mono2k,
GPL-3.0-only, credited in LICENSING.md):
- the per-track length and speed (polymeter);
- the pattern queued for the end of the bar.

Its steps hold what a loop event held: a **chord** (root, type, extension mask, or a progression's reference). The
voicing, the bass behaviour, Options > 6th with 7th and the chord sound apply when the step plays.

## The tracks

Five tracks, on the two parts and the drums. A third sound part would cost an engine's CPU and pool, which the FM-1
does not have.

| track | name on screen | sound | a step holds |
| --- | --- | --- | --- |
| T1 | CHORD 1 | the chord part | a chord, a single note, or a progression's chord |
| T2 | CHORD 2 | the chord part | the same |
| T3 | CHORD 3 | the chord part | the same |
| T4 | BASS | the bass part | a note (it plays as a bass-side note: `CR_GX_BASS`) |
| T5 | DRUMS | the drum synth (cr_drum.c) | any of five lanes: KICK, SNARE, CLAP, HAT (closed), OPEN (hat) |

- **Voices.** T1 to T4 share the eight loop voices (`CR_MAX_LOOPV`), as loops did. Each chord takes a voice. When all
  eight are busy, the voice that would end first is taken.
- **Drums.** T5's hits go to `crd_hit`, as the Grids beat's did.
- **Track count.** `SQ_TRACKS` is a constant: a sixth track is about 0.4 KB more RAM.

Every track has its own:
- **Length**, 1 to 64 steps (default 16).
- **Speed**, the step's length in tempo ticks (96 per quarter note):

  | speed | ×1 | ×2 | ×3 | ×4 | ×6 | ×8 | ×12 | ×16 | ×24 | ×32 |
  | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
  | a step is | 1/1 (a bar of 4/4) | 1/2 | 1/2T | 1/4 | 1/4T | 1/8 | 1/8T | 1/16 | 1/16T | 1/32 |
  | ticks | 384 | 192 | 128 | 96 | 64 | 48 | 32 | 24 | 16 | 12 |

  The number is the steps in a bar of 4/4; a new track is ×16. (0.46-seq.1 and .2 counted from the sixteenth: ×1/8 ..
  ×2, the 7 columns from 1/2 to 1/32. Changed after the owner's first test on the FM-1: "l'unité speed à 1 soit la
  mesure". Their records, version 1, load with the same ticks: `cr_seq_unpack`.)

- **Mute.**

Each track loops on its own length, so tracks of different lengths drift against each other (polymeter). They all
restart together when the pattern starts or changes.

Every step (any track) has:
- **Length**, in quarter steps: 1/4, 1/2, 3/4, then 1 to 63¾ steps. T5 ignores it: a drum is a hit.
- **Velocity**, 1 to 127. On T5, 100 or more is an accent: the drum's B setting, the hard hit.
- **Chance**: 100, 90, 75, 60, 50, 40, 25 or 10 %. One roll per step per pass of its track.
- **Condition**: Always, 1:2, 2:2, 1:3, 2:3, 3:3, 1:4, 2:4, 3:4, 4:4, 1st, not 1st. The A:B conditions count the
  passes of the step's own track.
- **Ratchet**: off, ×2, ×3 or ×4, the hits spread over the step.
- **Voicing**: Follow (the live voicing) or a fixed rotation from -12 to +12. Chord tracks only.

These are the loop editor's step properties, with the same values and encodings (cr_loop.h `CRL_C_*`,
`CRL_CHANCE_PCT`).

A pattern also has:
- **Swing**, 50 to 75 %: every second step of a ×16 track is late by up to half a step. A track of another speed of
  eighths or shorter (×8 and up) swings its own second steps by the same share; slower tracks are not swung (0.46-seq.3:
  a chord a bar swung would land a fifth of a bar late).
- **Transpose**, -12 to +12: it moves T1 to T4 when they play. Drums do not move. A progression's chord moves within
  -7 to +7, as in the loop editor.

## Patterns

- **16 patterns.** One is open: it is in RAM, and that is what plays and what you edit.
- **Choosing another one:**
  - stopped: it loads at once;
  - playing: it starts at the end of the bar (the queued pattern blinks);
  - the same key again before then: it starts now.
- **Saving.** Patterns are saved as loops were (docs/LOOPER.md "Slots and the record"):
  - by the global save (SAVE held);
  - and when you leave a pattern that has unsaved changes;
  - never while playing: a pattern left while playing is packed into a pending buffer and written at the next stop.
- **Revert.** GLO + SAVE brings the saved pattern back.
- **Size.** Even a pattern with every step of all five tracks set, each with its own chance, condition, ratchet or
  voicing, packs to 1,796 bytes, so two patterns always fit in one 4 KB flash copy. Nothing is ever refused for
  room (a loop's 513th event was: "loop full").

## Playing: KEYS and GRID

The **selected track** (T1 when the FM-1 starts) decides what the keys play:

| selected | the keys |
| --- | --- |
| T1, T2, T3 | play chords, exactly as ChoralRoot always did: the chord block, LOCK, LATCH, Key Mode, progressions |
| T4 | the keys play as ever; a step takes the root of what is played, and plays it on the bass part (a bass-side note, whatever Single says) |
| T5 | C4 D4 E4 F4 G4 play KICK SNARE CLAP HAT OPEN (and C5 D5 E5 F5 G5 the same); the other keys nothing |

The top line names the track whenever it is not T1, so you can always see why the keys play drums.

**SEQ tapped toggles the GRID.** SEQ's LED is lit while the GRID is open. The GRID is a mode of the keys, not a layer:
- the knobs keep their jobs;
- the view stays;
- HOME closes it, as everything.

In the GRID, the FM-1's keys are:

```
black     T1    T2    T3          T4    T5          P1    P2    P3          P4    MUTE        LANE
          F#3   G#3   A#3         C#4   D#4         F#4   G#4   A#4         C#5   D#5         F#5
white   1     2     3     4     5     6     7     8     9     10    11    12    13    14    15    16
        F3    G3    A3    B3    C4    D4    E4    F4    G4    A4    B4    C5    D5    E5    F5    G5
```

- **A white key is a step** of the page shown: steps 1-16 of page 1, 17-32 of page 2, and so on.
  - **Tap an empty step:** it takes the last thing played on the track, with its velocity: a chord on T1-T3, a note on
    T4, the last lane played on T5. Before anything was played: C major on T1-T3, C2 on T4, KICK on T5.
  - **Tap a step that holds something:** it empties.
  - On T5 a tap toggles the **lane shown** (F#5 below) in that step; the step's other lanes stay.
- **Hold a step, and the keyboard is a keyboard again.** One step at a time: while it is held, every other key plays
  as on the selected track (the white keys too), and what you play goes **into the held step**: a chord on T1-T3, its
  root on T4, lanes on T5 (each key toggles its lane). Letting the step go after playing into it is not a tap: the
  step keeps what went in. To put Dm7 on step 5: hold C4 (step 5), hold MIN and m7 on the chord block, press D (D4 or
  D5).
- **Hold a step and turn a knob:** it sets that step, and the screen shows the knob row:

  | | KNOB 1 (blue) | KNOB 2 (orange) | KNOB 3 (white) | KNOB 4 (green) |
  | --- | --- | --- | --- | --- |
  | page 1 | **Note**: the root ±1 semitone (T5: nothing) | **Length** | **Velocity** | **Chance** |
  | page 2 (SELECT) | **Ratchet** | **Condition** | **Voicing** (T1-T3) | — |

  ALGORITHM also sets the voicing, with GLO held snapping between Follow and 0, as in the loop editor.
- **The black keys, with no step held:**
  - T1-T5 pick the track;
  - P1-P4 show a page. Holding a page key for 0.5 s makes the track end with that page: 16, 32, 48 or 64 steps. The
    PATTERN menu sets any length;
  - MUTE mutes or unmutes the track at once;
  - LANE (T5 only) picks the lane a tap toggles: KICK → SNARE → CLAP → HAT → OPEN → KICK.
- **Clear a track:** GLO held + its track key. REC held undoes it.
- **OCT- / OCT+** keep their job (the octave of what the keys play). Both together are still PANIC.

The page follows the playhead while playing, unless a page key was tapped since PLAY. Tapping the page the playhead is
on follows it again.

## Transport and recording

| control | stopped | playing |
| --- | --- | --- |
| PLAY tap | play from step 1. If REC is armed: the count-in (if On), then play and record | stop. Recording ends |
| REC tap | arm **step entry** on the selected track (REC lit). Tapped again: disarm | **record live** on the selected track (REC blinks). Tapped again: stop recording, play on |
| REC held | undo the last recording, clear or step-entry run on that track (one level) | the same |
| PLAY held | the PATTERN menu | the same |

- **Step entry** (stopped, REC lit), as the looper's Step mode:
  - a cursor at step 1 of the page shown;
  - each chord (note, drum) played is written at the cursor, which then moves on;
  - OCT+ writes a rest, OCT- goes back a step;
  - the cursor wraps at the track's length.

  In the GRID, tapping a step moves the cursor there instead of toggling it.
- **Live recording** (playing, REC blinking): what you play is written on the selected track, at the **nearest step**.
  - Its length is rounded to quarter steps, its velocity kept.
  - It replaces what the step held: on T5 the lane is added to the step's.
  - A chord held over the end of the track's cycle is cut there.
  - Each pass adds to the track (overdub) until REC is tapped again. REC held then takes the whole run back.
- **Count-in:** one bar of clicks before a recording that starts from stopped (PATTERN menu, Metronome page, On by
  default).
- **Metronome:** GLO + SEQ toggles the beat, as before; the PATTERN menu's Metronome page too (Off, Click, Drums).
  The click and the drum machine run on the sequencer's grid.
- **MIDI Clock** In and Out work as they did for the loop:
  - Out: Start, Stop and 24 pulses a beat;
  - In: Start, Continue and Stop drive PLAY, and the pulses lock the tempo ticks.

## The PATTERN menu (PLAY held)

A layer like the others: hold to open, OCT-, HOME or PLAY held again to close.

- **The keys:**
  - the white keys pick the pattern (1-16, in the order of the GRID's steps);
  - the black keys pick the track (T1-T5), as in the GRID.
- **The middle:** the 16 patterns as a strip of cells.
  - Filled: it holds steps. Red: open. Blinking: queued. A small square: unsaved changes, as the loop slots had.
  - Below the strip: the five tracks as lanes of their steps, the selected one bright.
- **SELECT** turns the page:

  | | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
  | --- | --- | --- | --- | --- |
  | the track's (`T1 Chords` ..) | **Length** (1-64 steps) | **Speed** (×1 .. ×32) | (empty: kept for the track's sound, not built, ["As built"](#as-built-046-seq1)) | **Mute** |
  | Pattern | **Swing** | **Transpose** | **Level** (the sequencer's velocity, %) | — |
  | Metronome | **Beat**: Off, Click, Drums | **Count-in** (On / Off) | **Click** (its level) | **Meter** |

  (0.46-seq.1 and .2 had two pages, Track: Length, Speed, Swing, Transpose, and Transport: Metronome, Count-in,
  Level. The owner, after the first test on the FM-1: the difference between them was not clear.)

- **Copy:** GLO held + a white key copies the open pattern into that pattern. OCT+ confirms when that pattern holds
  steps. The copy is saved at once.
- **Clear:** GLO held + REC held 1 s clears the open pattern. REC held undoes it until the pattern is left.

## SEQ held: the drums

- **SEQ held opens the drums' layer.** It has the kit and the pages that the beat's hold menu had: Kit, Kick, Snare,
  Hats, Kick Mix, Snare Mix, Hats Mix (docs/MANUAL.md "The drums").
- **The Grids page.**
  - KNOB 1-3: Grids' map X, Y and Density.
  - OCT+: **fill T5**. T5's steps are replaced by Grids' 32 steps at those settings, KICK, SNARE/CLAP and HAT/OPEN as
    the beat played them, and T5's length becomes 32. REC held undoes it.
- **The drum machine stays** (changed in 0.46-seq.3; 0.46-seq.1 and .2 had no beat running by itself). ALGORITHM on
  the first page picks Metronome or Drums, as before the sequencer, and PRESETS (GLO + SEQ, the PATTERN menu's Beat)
  starts and stops the beat: with Drums the map's beat plays by itself beside T5, on the click's grid (the pattern's
  bar while it plays: `cr_seq.c` sq_tick1 sets `dstep`, `choralroot.c` mix_block plays it with `crd_beat_step`). The
  owner, after the first test on the FM-1: "je ne parviens pas à passer de métronome à drum". The drum pages are
  there whatever the preset: they are T5's sound too.

## The screens (design/choralroot-fm1-seq-screens.png)

**The top line**, on every view:
- the track when not T1 ("T5 DRUMS");
- at the right, the transport: "▶ 2.3" (bar.beat), "Rec 2.3", "Rec · Step", "next: P4";
- the loop's corner dial is kept as the sequencer's: the progress of the selected track's cycle.

**The GRID view**, under the top line:
- **The page:** 16 cells in a row, one per white key, in the knob colours.
  - A filled cell is lit; its height is the velocity.
  - A tick under a cell marks a chance, a condition or a ratchet.
  - The playhead is a red frame, and the held step a white frame.
- **The overview:** the four pages as four thin rows of 16 under it, as the loop's step grid was (`cr_draw.c
  cr_lm_steps`), with the page shown bright.
- **The name line:**
  - with a step held, its content in large type: "Dm7", "C2", "KICK HAT";
  - else the chord the track last played.
- **The bottom:**
  - with a step held, the knob row (Note, Length, Velocity, Chance, or page 2's);
  - else the five tracks as five lanes of dots: their steps, their playheads, a muted one dark.
- **T5** draws its page as five rows of 16, one per lane, the lane shown bright.

**The PATTERN menu:** the pattern strip, the five lanes and the knob row.

**Step entry:** the GRID view with the cursor blinking. The foot reads "OCT-: back · OCT+: rest · REC: done".

## Timing and the engine (cr_seq.c)

- **Ticks.** 96 per quarter note (`SQ_PPQN`, the loop's `CRL_PPQN`), from the ms clock at the engine's BPM, or locked
  to MIDI Clock In. The clock is the looper's (`cr_loop.c cr_loop_tick`, `cr_loop_ext_pulse`, `cr_loop_clock_pulse`,
  `cr_loop_clock_idle`), copied into cr_seq.c rather than moved, so the SMK's cr_loop.c stays untouched.
- **Where it runs.** `cr_seq_tick` runs in the audio ISR, after `cr_tick`, where `cr_loop_tick` ran. Per tick, for
  each unmuted track whose step boundary (with swing) falls on this tick, it evaluates the step:
  1. the condition, against the track's pass count;
  2. the chance roll (xorshift32, a new value each pass);
  3. if both pass, a hit:
     - T1-T4: `cr_loop_event_v(c, lv, root, q, ext, vel, 1, voic)` on a free loop voice, released after its length;
       a ratchet re-strikes the voice at even slices of the step;
     - T5: the step's lanes are ORed into `crs.dhit`, which `choralroot.c mix_block` hands to `crd_hit` as it did
       `crl.dstep`.
- **Patterns.** A queued pattern is taken at the first tick of the next bar (the bar of the time signature, Options >
  Time Signature, as the click's). All tracks restart there, at step 1, pass 0.
- **Progression references.** Packed into a step's root and type bytes exactly as a loop event's (`crl_ev_chord`,
  `CRL_Q_PROG0`), and looked up when played.
- **CPU.** At most five step evaluations per tick, plus the hits. The loop scanned up to 512 events. The sequencer
  costs less ISR time than the loop did, and `tests/target_budget.txt` checks it.

## Data

```c
typedef struct { uint8_t root, qx, vel, len, st0, st1; } sq_step_t;   /* 6 bytes; vel 0 = empty */
```

| field | T1-T3 | T4 | T5 |
| --- | --- | --- | --- |
| `root` | the chord's root (or a progression's key and transpose) | the note | the lanes: bit 0 KICK .. bit 4 OPEN |
| `qx` | quality << 4 \| extension mask | 0 | 0 |
| `vel` | 1-127, 0 = empty | 1-127 | 1-127 (100+: accent) |
| `len` | quarter steps, 1-255 | the same | unused |
| `st0` | ratchet \| condition << 2 (the loop editor's `st[0]`) | the same | the same |
| `st1` | voicing \| chance << 5 (the loop editor's `st[1]`) | chance << 5 | chance << 5 |

A track is its 64 steps plus `len` (1-64), `speed` (0-6) and `flags` (bit 0 mute). A pattern is its 5 tracks plus
`swing` and `transpose`.
- **RAM:** 1,944 bytes a pattern. RAM holds the open pattern and one track's undo copy (388 bytes); a queued pattern
  is read where it was loaded (the UI's buffer). In all about 2.9 KB with the voices and the clock, where the looper
  used 8 KB.
- **POOL:** the pending save while playing, as the looper had (3.6 KB).

**The record** (little-endian, `cr_seq_pack` / `cr_seq_unpack`):

```
0  "CRS1"   4 u8 version 2   5 u8 tracks (5)   6 u8 swing (50-75)   7 i8 transpose (-12..12)
8  per track: u8 len (1-64), u8 speed (0-9; version 1: 0-6, read as the same ticks), u8 flags, u8 0, u64 the steps used (bit k: step k), then each used step:
     u8 root, u8 qx (T1-T3 only), u8 vel | 0x80 when st0 st1 follow, u8 len (T1-T4 only), [u8 st0, u8 st1]
```

An empty pattern is 68 bytes, a full one 1,796 (`SQ_PACK_MAX`). Unpack checks every field (the magic, the version,
each length, speed, flag, velocity, root, condition and voicing) and refuses a bad record.

**Flash.**
- Eight objects, each two patterns (pattern 2k+1 and 2k+2), with storage.c's A/B copies and commit record (the loop
  slots' protocol, `cr_ui.c crl_fl_save`).
- Object k copy c sits at `0xC8000 + (2k + c) * 4 KiB`, so 0xC8000-0xD7FFF in all.
- **0xD8000-0xDBFFF (16 KB) is free**, kept for a fourth resource region should the app slot need room.
- **Old loops.** A loop slot's old record ("CRL1") reads as empty and is overwritten by the first pattern saved there.
  Nothing is erased at start-up, and the old loops are not converted (the owner's choice).

**Backups and clients.**
- The eight pattern objects are backup objects **64-71** (object k: patterns 2k+1 and 2k+2). They are not 40-47:
  a new id keeps a looper's archive and a sequencer's archive apart, so neither can write its record into the other's
  objects. This firmware does not list 40-49.
- An object is `la` u16, `lb` u16, then pattern 2k+1's record (`la` bytes, 0: never saved) and pattern 2k+2's (`lb`).
  `BACKUP_PUT` takes 0 bytes (both patterns gone) or 4 to 4 + 2 × 1,796 bytes; the commit checks that the lengths add
  up and that each record unpacks to its last byte, or answers rc 2 with nothing written. Busy (rc 3) while the
  sequencer plays or a pattern load is on its way.
- Restoring a looper's archive here: its loops (40-49) stay in the file and are reported "not used by this
  firmware"; the rest is restored. A sequencer's archive on a looper: the patterns stay in the file the same way.
- `web/fm1backup.js` (names, `patternHeader`, `patternRecord`), `web/fm1manager.js` (the PATTERNS tab: Keep, Place,
  Swap, Delete, the `choralroot-pattern` file; `?sim=seq`) and `tools/fm1_install.py` list the patterns. A loop file
  placed on the sequencer is refused: "A loop file: loops do not play on the step sequencer".

## What goes, what stays

**Goes (FM-1):**
- the five record modes, Free takes and layers;
- the PLAY menu and the loop editor;
- the Rate (the tracks' speeds replace it);
- the ten loop slots;
- the Grids beat running by itself (it becomes T5's fill);
- the PLAY menu's slot shortcuts.

**Stays:**
- every engine and sound, the chord block, LOCK, LATCH, Key Mode, progressions, perform modes and effects;
- the metronome, the count-in and MIDI Clock;
- the drum synth and its kits.

**The Ableton Move interface** (`cr_move.c`, host builds with tk1 only) drove the loop editor. Its steps are re-pointed
at the selected track of cr_seq: its model, a tap on an empty step to place the last chord, is this one.

## Code and size

- **New:**
  - `firmware/src/cr_seq.[ch]`: portable C99, integer only, no allocation, host tests in `tests/cr_seq_test.c`;
  - the GRID, the PATTERN menu and their screens in `cr_ui.c` and `cr_draw.c`, behind `CR_SEQ`.
- **Not in the FM-1 build:** `cr_loop.c` and the looper's UI.
- **Size.** The evaluation's estimate was about 30-40 KB of code freed and 20-27 KB added, so 8-15 KB of the app slot's
  margin back. Measured (Actions builds of 0.46-seq.0): XIP 566 636 of 573 440 B (6.8 KB free; 0.46-ju06.5 had 412 B),
  RAM 92 160 of 98 304 B, POOL 333 276 of 344 064 B, RAMTEXT 23 652 of 24 576 B; the resource regions unchanged.
- **Floor.** 2 KB of XIP left at the end of v1. Below that, the free 16 KB becomes a resource region.

## As built (0.46-seq.1)

What the build does differently from the design above, or does not do yet:
- **Copy and Clear** came in 0.46-seq.2. Copy is as designed; while playing, the copy waits for the stop to be
  written, as a pattern left does (`cu_sq_pend`). Clear works wherever GLO + REC was the looper's next record mode (all
  but the sound editor), not only in the PATTERN menu, and resets the pattern's settings too (lengths, speeds, mutes,
  swing, transpose). Its undo keeps the whole pattern in POOL (`cr_out.c csq_pundo`, 1,944 bytes; `cr_seq.c
  cr_seq_clear_all`, undo_t `SQ_UNDO_PAT`); REC held swaps the two, so held again it clears again. Both are refused
  while a pattern waits for the bar.
- Choosing the queued pattern again does not start it at once: a second choice while one waits is refused (`busy: one
  moment`).
- **Names on screen:** `T1 Chords`, `T2 Chords`, `T3 Chords`, `T4 Bass`, `T5 Drums`. The top line reads `P1 · T5` (the
  pattern, and the track when not T1) and, at the right, `Play 2.3`, `Rec 2.3`, `Rec · Step`, `Rec` (the count-in) or
  `next: P4`.
- **The GRID view:** the five tracks are the strip at the top (red: selected; grey: holds steps), then the track's name,
  then all its steps in rows of 16 (a bar over the page the keys show), drawn as the loop editor drew its steps
  (`cr_draw.c`'s step grid: the velocity as the colour, the chance strip, the condition, the ratchet ticks). T5 shows
  the lane LANE picked; steps with other lanes are dim. The knob row shows only while a step is held: no five-lane
  overview at the bottom.
- **Step entry** starts its cursor on step 1, not on the page shown.
- **SEQ held** keeps the beat's layer as it was: the preset page (Level, Meter, Kit, the click), **Beat** (Map X, Map
  Y, Density, Chaos), Kick, Snare, Hats and the three Mix pages. The fill is the Beat page's OCT+ (not a Grids page of
  its own); Chaos plays no part in it. 0.46-seq.1 and .2 fixed the preset on Drums and ran no beat by itself; since
  0.46-seq.3 ALGORITHM picks Metronome or Drums again and PRESETS, a tap of SEQ in the layer and GLO + SEQ start the
  click or the drum machine's beat, which plays the map beside T5 (`cr_seq.c sq_tick1`'s `dstep`, `choralroot.c
  mix_block`). The kit and the map stay loaded on the click too, for T5.
- **The PATTERN menu** also takes PRESETS (the pattern) and ALGORITHM (the track). Its pages are the track's
  (Length, Speed, Mute), Pattern (Swing, Transpose, Level) and Metronome (Beat, Count-in, Click, Meter) since
  0.46-seq.3; 0.46-seq.1 and .2 had Track (Length, Speed, Swing, Transpose) and Transport (the metronome, the count-in,
  the Level), the owner: "Je n'ai pas compris la diff entre track et transport".
- **A sound per track is not built.** T1 to T3 play the chord sound, T4 the bass, as in the design's table. The owner
  asked for one after 0.46-seq.2 ("je m'attends à pouvoir changer de son (moteur engine et preset) sur chaque
  track"); a third or fourth synth part does not fit yet: a part's engine state is 6.9 KB (`engines.c eng_state`, FM6's
  16 voices) plus the VA, QUAD and GRAIN pools sized for two parts, and 0.46-seq.2 left 652 B of POOL above
  `tools/build.py`'s 8 KB floor and 6.1 KB of RAM. The track's page keeps its KNOB 3 empty for it.
- **Fixed before 0.46-seq.1 was built** (found while writing the manual): at power-on the kit, the drums' knobs and
  Grids' map were not loaded (`cu_loop_conf` never called `cu_beat_post`), so T5 was silent and the fill empty until a
  beat setting was touched; GLO + SEQ said `drums on` for the click; ALGORITHM on the layer's first page could switch
  the preset to Metronome and hide the drum pages. `tools/emu/test_seq.sh` checks all three (the WAV of T5 played
  right after power-on, the fill, the trace).

## Later (not in v1)

- **p-locks.** Hold a step and turn a sound's parameter, an effect send or the voicing: that value holds for that step
  only. They are a list of (track, step, parameter, value) applied when the step plays and restored after, through the
  editor's setters. They take the room left in the pattern's half of the flash copy.
- **Song mode** (a chain of patterns).
- **Copying a track** into another pattern or track.
