# VA: the four-oscillator virtual analog (`firmware/src/eng_va.c`)

ChoralRoot's deep-editing synth: engine 13 (`ENGINES[]`, `ENGI_VA = 13 + FELUCCA_SLICE`; built with `FELUCCA_VA`,
1 in `choralroot.c`, the emulator (`tools/emu/emu_firmware.h`) and `tests/regress.c`, 0 for Felucca). It is fixed-point
code written for this project on `dsp.c`'s primitives (the polyBLEP oscillators and the trapezoidal SVF), with no code
taken from other synths.

## The voice

| block | what |
| --- | --- |
| 4 oscillators | MODE `BASIC MORPH NOISE` (below). BASIC: WAVE `SAW SQR TRI SIN PWM NOIS`, LEVEL 0..127 (square law), COARSE -24..24 st, FINE -64..63 ct, SHAPE 0..127, KTRK on/off (off: fixed at C4 + COARSE/FINE). SHAPE: SAW blends saw -> triangle; SQR sets the pulse width 50 % -> ~5 %; PWM sweeps the width around 50 % by SHAPE with its own ~0.8 Hz triangle (each voice in its own phase); SIN folds (up to 4x, a triangle fold); TRI and NOIS ignore it. OSC 2 SYNC: a hard sync to OSC 1 (OSC 2 restarts at OSC 1's wrap, scaled to its own phase; a ~27 Hz DC blocker runs on the mix while SYNC is on). OSC 4 RING: OSC 4 x OSC 3 (OSC 3 still plays at its own level). An oscillator at level 0 (and not a sync / ring source) costs nothing; its phase still runs. |
| MORPH | MODE MORPH: SHAPE is one continuous position, sine (0) -> triangle (24) -> saw (48) -> ramp (72, the saw reversed) -> square (96) -> a pulse narrowing to ~5 % (127, BASIC SQR's width at SHAPE 127). Between two shapes a linear crossfade of the band-limited waves (polyBLEP saw, ramp, square). The waves are aligned on the saw's fundamental (SAW and SQR are BASIC's own, bit for bit; the sine is BASIC SIN half a cycle on, the triangle BASIC TRI three quarters on), so no crossfade cancels the fundamental. The matrix's SHPn, the part's ENV / LFO -> SHP move the position: an LFO on SHP1 sweeps the wave. The stored WAVE does nothing in MORPH: OSC n's WAVE column is then the morph position itself (an alias of SHAPE, see "The WAVE column"), so KNOB 1 on the OSC stack morphs the wave. A fresh voice starts at its position (BASIC ramps SHAPE from 0 over the first tick, as before). |
| NOISE | MODE NOISE: WAVE is the noise type (`desc`: column `NOISE`; `set` clamps it to 0..2, a stored value above 2 plays WHITE and `get` shows it as WHITE). WHITE: as BASIC NOIS. BROWN: white through a leaky integrator (a one-pole low-pass, SHAPE "COLOR" = its corner 30 Hz..3 kHz; KTRK on moves it with the key), made up to about half the white's RMS. VINYL: sparse crackle (clicks of random size and sign, gone in ~0.2 ms; SHAPE "DENS" = their density, ~1..200 a second per voice) over a low hiss (white low-passed at ~2.5 kHz, about -30 dB), and while a VINYL oscillator sounds (LEVEL > 0) the voice's pitch wows +-6 ct (a slow random walk per part, a new target every 0.3..0.75 s). Switching an oscillator to NOISE sets its KTRK off (key tracking only matters to BROWN). |
| mixer | MIX (macro, 0..127): 64 = both pairs at their levels, below fades OSC 3+4 out, above fades OSC 1+2 out. DTN (macro, 0..127): spreads the fine tunings -3, +3, -1, +1 thirds of up to 25 ct. |
| filter | the SVF: FTYPE 0..127, one value for the type and the morph between types: 0 = LP, 32 = BP, 64 = HP, 96 = NOTCH (BP normalized to unity at its peak; NOTCH = LP + HP), and 97..127 runs back toward LP: the cycle LP -> BP -> HP -> NOTCH -> LP, 32 steps a type, crossfading the SVF's outputs (as weights of the input, the band and the low-pass; at 0, 32, 64, 96 exactly the discrete type, bit for bit: the plain loop with the type's switch). The matrix's FTYPE adds (+-126 at a full source, at most one cycle either way) and wraps round the cycle. CUT 0..127 (30 Hz..16 kHz), RES 0..127, DRIVE 0..127 (a pre-filter tanh at 1x..4x), KTRK 0..127 (127 = 100 %, around C4), FENV -64.00..+63.99 from ENV 2, in hundredths (version 4, `F_FIX2`: 63 = +126 cutoff steps; 0.04 is 0.08 of a step at the envelope's top: patch value FENV holds the whole number, floored, `VA_FENVF` 0..99 the hundredths; the render adds ENV 2 x hundredths x 41 >> 18, two multiplies a voice a control tick, only when the hundredths are not 0, so a whole FENV renders bit for bit as before; the matrix's FENV moves the whole number). The part's ENV / LFO -> FLT and the platform matrix's CUT still add. SPREAD 0..127 (FILTER+): a second SVF per voice; the left one's cutoff goes down, the right one's up, +-1 octave at 127; the voice renders mid (L + R) / 2 and side (R - L) / 2 (see "Stereo"). |
| VOICE | USPREAD 0..127: with P_VOICE UNISON, voice i of the 8 is panned to (2i - 7) / 7 x USPREAD / 127 (its side = its mid x that): the unison fans out left / right in the order of its detune. Nothing in POLY / MONO / LEGATO. |
| envelopes | 4 AHDSR at control rate (every 32 samples), ATK HOLD DEC SUS REL 0..127 on Felucca's tables (`ENV_LIN` / `ENV_EXP`: 1 ms..10 s, the same feel as the ADSR). ENV 1 is the amplitude (`engine_t.ownenv` / `done`, as FM6): the voice ends when ENV 1's release is done. VEL 0..127 (ENV 1+): velocity -> ENV 1's level, 0 = none. ENV 2 drives FENV. ENV 3 and 4 are free for the matrix. A retrigger restarts every envelope's attack from its current level. |
| LFOs | 4 per part at control rate: RATE 0..127 (0.05..40 Hz, Felucca's table) or, with SYNC, an item of the sync list (version 4; `song.g[G_BPM]`; RATE is the index 0..41, slowest first so that turning up is faster, as the free rate): `8BARD 8BAR 8BART 4BARD 4BAR 4BART 3BARD 3BAR 3BART 2BARD 2BAR 2BART 1BARD 1BAR 1BART 1/2D 1/2 1/2T 1/4D 1/4 1/4T 1/8D 1/8 1/8T 1/16D 1/16 1/16T 1/32D 1/32 1/32T 1/64D 1/64 1/64T 128D 1/128 128T 256D 1/256 256T 4ms 3ms 2ms` (D dotted = 3/2, T triplet = 2/3; the order within a length is the owner's, so 3BARD (4.5 bars) sits above 4BAR and 1/128T is shorter than 256D: the list is by length, then D / straight / T); past 256T free periods of 4, 3, 2 ms (tempo-free; 2 ms = 500 Hz is the fastest under the control rate's half, 689 Hz; at 120 BPM 256T is 5.2 ms, so the list keeps going faster up to about 156 BPM, where 256T is 4 ms). The increment is per BPM in Q8 (`VA_SYNC_Q8`, x BPM in 64 bits), every item within 0.01 % of its length at 20..300 BPM; the slowest, 8BARD (12 bars), 277k a BPM. The matrix's RATEn moves along the list (+-127 = the whole list). Switching SYNC moves RATE to the same place in the other scale (on: x 42 / 128, off: x 128 / 42). The phase runs free as before (no bar reset): locked to the tempo by its increment), WAVE `SIN TRI SAW SQR S&H`, DEPTH 0..127, FADE 0..127 (per voice, from its note-on). A fresh phrase (no key held on the part) restarts them. The matrix sets their destinations. |
| matrix | 8 slots SRC -> DST by AMT -64..63, evaluated once per control tick per voice. AMT steps in tenths below 6 (version 5, 2026-10-15, GitHub issue 13: "the effect of 1 % is too powerful"): -5.9 .. +5.9 by 0.1, then whole numbers -64 .. -6 and 6 .. 63 as before; a slot in tenths renders a tenth of its stored number (`VA_AMX`: x 205 / 2048), a whole one as before, bit for bit. One step on PITCH at a full source is 18.75 ct (a full LFO, DEPTH 127: +-18.75 ct), a tenth 1.9 ct, 6 112.5 ct, 63 1181 ct. SRC: `OFF ENV1..ENV4 LFO1..LFO4 VEL KEY RAND MODW` (KEY: +-64 st around C4 = +-1; RAND: per note; MODW: CC1). DST: `OFF PITCH PIT1..PIT4 LVL1..LVL4 SHP1..SHP4 CUT RES AMP PAN RATE1..RATE4 FTYPE DRIVE SPRD FENV DEP1..DEP4`. At a full source and AMT 63: PITCH / PITn +-12 st, LVLn / SHPn / RES +-126, CUT +-63 steps, AMP as mod.c's (AMT > 0 the source opens it, < 0 closes it), PAN +-63 (the part's pan: `fx.c mix_part`), RATEn +-126, DRIVE / SPRD (SPREAD) +-126, FENV +-63, DEPn (LFO n's DEPTH) +-126: the voice scales LFO n by its own depth before the matrix uses it as a source (a part whose matrix has a DEPn slot only: `va_lfo.depmod`, set once a block). Every sum is clamped to its range. PAN and RATE are per part: they take the latest note's voice. Pitch, level and shape move per sample as linear ramps over the tick; the filter's coefficients and the rest are set once per tick. |

`poly` is 8 (the 6-note chord + bass budget holds: see CPU). UNISON plays its voices at 2/5 each (as FM6).

### Stereo (`engine_t.render2`)

The VA is the platform's one engine with a stereo voice: `engine_t.render2(t, v, out, side, n, m)` renders the mid
into `out` as `render` would and the side into `side`, returning 1 if it added to it. `voice.c track_render` calls it
instead of `render` (clearing `part_side`; `part_side_on` = a voice added to it), `fx.c mix_part` then plays the part
as L = mid - side, R = mid + side, after LEVEL and with the pan law (and the matrix's PAN) on top. DIST works on the
mid; the SLICER (P_SLCR on, or a repeat ringing) plays the part mono; the FX layer's mute fades both; the sends (mono
buses) take the mid. With SPREAD 0 and no USPREAD nothing reaches `side` and the part is mono bit for bit as before:
the golden renders of the 20 version-1 presets did not change. The decision: the full stereo path (two SVFs per
voice), not the cheap alternate-voice variant: the worst VA case on the emulator, a 6-note chord of MORPH PAD (two
MORPH oscillators, SPREAD 40) + PUNCH BASS, is 38 % average / 54 % worst block of the device's half (WIDE STRINGS,
four saws + SPREAD 110: 36 % / 52 %; perf (f), ENSEMBLE STR: 31 % / 43-45 %), under the 60 % limit.

## Pages (`eng_deep_t`, the UI contract)

32 pages; `section[] = {0, 8, 10, 18, 24, 0xFF}` (OSC, FILTER, ENV, LFO, MOD). Blank columns have `label == 0`.
`eng_deep_t.desc(t, page, col)` (optional, 0 = the table's column) gives a mode-dependent descriptor; VA returns a
complete one (label, format, range, names) for OSC n's WAVE column (col 0 of pages 0 2 4 6) and OSC n+'s SHAPE column
(col 1 of pages 1 3 5 7) in every mode, 0 elsewhere.

### The WAVE column (follows MODE; the editor keys on the label)

| MODE | label | descriptor | `get` / `set` |
| --- | --- | --- | --- |
| BASIC | `WAVE` | `F_ENUM` 0..5 `SAW SQR TRI SIN PWM NOIS` | the stored wave |
| MORPH | `MORPH` | `F_INT` 0..127, def 0; `names` a 0-terminated list of 128 names, one a value (`params.c` names value v `names[v]`): `SIN` 0..3, `SIN>TRI` 4..20, `TRI` 21..27, `TRI>SAW` 28..44, `SAW` 45..51, `SAW>RMP` 52..68, `RAMP` 69..75, `RMP>SQR` 76..92, `SQR` 93..99, `SQR>PLS` 100..123, `PULSE` 124..127 | the morph position: SHAPE itself (the same value as OSC n+'s SHAPE column); the stored wave is kept for BASIC |
| NOISE | `NOISE` | `F_ENUM` 0..2 `WHITE BROWN VINYL` | the stored wave as the noise type (`set` clamps to 0..2; a stored value above 2 reads WHITE) |

OSC n+'s SHAPE column: `SHAPE` (BASIC: the pulse width / blend; NOISE WHITE), `MORPH` (MORPH: the same value as the
WAVE column), `COLOR` (NOISE BROWN), `DENS` (NOISE VINYL); all `F_PCT` 0..127.
ENV uses 8 pages (each envelope's HOLD on its `+` page; VEL on `ENV 1+`). The `LFO SYNC` page is titled `LFO SYN`
(7 characters). SRC and DST include `OFF` at value 0.

| # | title | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- | --- |
| 0 | `OSC 1` | WAVE | LEVEL | COARSE | FINE |
| 1 | `OSC 1+` | MODE | SHAPE | KTRK | - |
| 2 | `OSC 2` | WAVE | LEVEL | COARSE | FINE |
| 3 | `OSC 2+` | MODE | SHAPE | KTRK | SYNC |
| 4 | `OSC 3` | WAVE | LEVEL | COARSE | FINE |
| 5 | `OSC 3+` | MODE | SHAPE | KTRK | - |
| 6 | `OSC 4` | WAVE | LEVEL | COARSE | FINE |
| 7 | `OSC 4+` | MODE | SHAPE | KTRK | RING |
| 8 | `FILTER` | CUT | RES | FTYPE | FENV |
| 9 | `FILTER+` | KTRK | - (FM-1: HPF) | SPREAD | DRIVE |
| 10 | `ENV 1` | ATK | DEC | SUS | REL |
| 11 | `ENV 1+` | HOLD | VEL | - | - |
| 12 | `ENV 2` | ATK | DEC | SUS | REL |
| 13 | `ENV 2+` | HOLD | - | - | - |
| 14 | `ENV 3` | ATK | DEC | SUS | REL |
| 15 | `ENV 3+` | HOLD | - | - | - |
| 16 | `ENV 4` | ATK | DEC | SUS | REL |
| 17 | `ENV 4+` | HOLD | - | - | - |
| 18 | `LFO 1` | RATE | WAVE | DEPTH | FADE |
| 19 | `LFO 2` | RATE | WAVE | DEPTH | FADE |
| 20 | `LFO 3` | RATE | WAVE | DEPTH | FADE |
| 21 | `LFO 4` | RATE | WAVE | DEPTH | FADE |
| 22 | `LFO SYN` | SYNC1 | SYNC2 | SYNC3 | SYNC4 |
| 23 | `VOICE` | USPREAD | - (FM-1: CHORUS) | - (FM-1: JUNO) | - |
| 24..31 | `MOD 1`..`MOD 8` | SRC | DST | AMT | - |

On the FM-1 (`FELUCCA_JU06`, 0.46-ju06.5) three columns hold the Juno settings of the patch's version 6 ("JU-06",
"Closer to the Juno-106" below): FILTER+ HPF (`F_ENUM` 0..3 `BOOST FLAT 236HZ 754HZ`, def FLAT: the Juno's four
positions in its order), VOICE CHORUS (`F_ENUM` 0..3 `OFF I II I+II`) and JUNO (`F_ONOFF`). The VA has them as JU-06
does (the pages are shared); off, the sound is the VA's as before. With JUNO on, `desc` gives ENV n's DEC and REL the
glide's format (`F_GLIDE`, 3 ms .. 30 s), so the screen and the editor show the times they play. The SMK-37 has
none of it.

DST gained `FTYPE` at its end (value 22; version 2 named it `FMORPH`), then (2026-10-06, the editor's quick mapping)
`DRIVE` 23, `SPRD` 24, `FENV` 25, `DEP1`..`DEP4` 26..29: appended, so stored patches keep their meaning and the blob
is unchanged (a DST is stored as its value minus 0; 30 destinations fit the 7 bits); no version bump.
`eng_deep_t.mod_dst(t, page, col)` (`va_mod_dst`) gives the DST value of a page's column, -1 for none: OSC n LEVEL ->
LVLn, COARSE / FINE -> PITn, OSC n+ SHAPE (and the WAVE column in MORPH mode, the position) -> SHPn, FILTER CUT RES
FTYPE FENV, FILTER+ SPREAD DRIVE, LFO n RATE -> RATEn and DEPTH -> DEPn; page `ENG_MOD_TRK` (a track parameter):
P_LEVEL -> AMP, P_PAN -> PAN, P_TRANS / P_DETUNE -> PITCH. The editor maps with it (docs/EDITOR.md). Formats: WAVE / MODE / SRC / DST `F_ENUM` (MODE
`BASIC MORPH NOISE`); FTYPE `F_INT` 0..127 with a 0-terminated list of 128 names: `LP` 0, `LP>BP` 1..31, `BP` 32,
`BP>HP` 33..63, `HP` 64, `HP>NT` 65..95, `NOTCH` 96, `NT>LP` 97..127 (an editor drawing the curve: type `(v >> 5) & 3`,
crossfaded by `(v & 31) / 32` toward the next one round the cycle);
LEVEL SHAPE RES DRIVE KTRK(filter) SUS VEL DEPTH SPREAD USPREAD `F_PCT`; COARSE `F_SEMI`;
FINE `F_INT` "ct"; KTRK(osc) SYNC RING SYNCn `F_ONOFF`; CUT `F_CUTOFF`; FENV `F_FIX2` -6400..6399 (hundredths:
`get` = FENV x 100 + `VA_FENVF`, `set` splits it; the EDIT macro P_E2 is the whole number, and a macro move sets the
hundredths to 0); AMT `F_FIX2` -6400..6300 (version 5: hundredths, `get` = AMT x 10 for a slot in tenths, x 100
for a whole one; `set` takes the value it lands on: tenths between -6 and 6, whole numbers outside, and a value
between two moves on from the old one to the next its way, so a slow detent (0.01) is a tenth below 6 and a whole
above, and a quick one (the range / 20, 6.35) stops at the last value it passed: 6, as before; OPT snaps whole
numbers; it reads `+0.30`, `+12.00`; the quick mapping's hot cell and trace drop the zeros, `LFO1 +0.3`); ATK HOLD DEC REL FADE `F_TIME`; RATE `F_LFOHZ`, and with its LFO's SYNC on `desc`
gives `RATE` `F_ENUM` 0..41 named by `N_VA_SYNC` (the sync list above): one item a detent at any speed (cr_pages.c
`kn_list`), OPT held steps the straight ones and the ms (`kn_divs`: an F_ENUM `RATE` whose names hold `1/4T`; a name
ending in T or D is skipped).

`get` / `set` run in the main loop and `set` clamps. EDIT 1 / EDIT 2 (P_E0..P_E7) are macros that write into the patch:
`CUT RES FENV DRIVE | MIX DTN ATK REL` (ATK and REL are ENV 1's). A deep `set` of a macro's value also writes the
macro back to P_E. A knob, the editor, motion or the platform matrix moving a P_E reaches the patch at the next audio
block (`va_block`, `va_mlast`). HOME's knobs (`knob[]`): CUT RES ATK REL. The part's ENV page (P_ATK..P_REL) does
nothing for VA, as for FM6.

## The patch and the blob

The patch has 108 signed values per part (`va_patch[2][108]`, in the pool): version 1's 99 in their places
(OSC 1..4 x {WAVE LEVEL COARSE FINE SHAPE KTRK} 0..23, SYNC2 24, RING4 25, FTYPE CUT RES DRIVE KTRK FENV 26..31,
ENV 1..4 x {ATK HOLD DEC SUS REL} 32..51, VEL 52, LFO 1..4 x {RATE WAVE DEPTH FADE SYNC} 53..72, MOD 1..8 x {SRC DST
AMT} 73..96, MIX 97, DTN 98), then version 2's: MODE of OSC 1..4 99..102, `VA_FENVF` 103 (version 4: FENV's
hundredths 0..99; version 3 kept it 0, version 2's FILTER MORPH), SPREAD 104, USPREAD 105, then version 5's fine
flags: `VA_MFINE0` 106 (bit k: slot k + 1's AMT in tenths, slots 1..7) and `VA_MFINE1` 107 (bit 0: slot 8).

**Version 5** (2026-10-15, the matrix's fine amounts, GitHub issue 13): the same 110 bytes; the fine flags are bytes 108
and 109, version 4's padding. `va_pack` writes version 5 only when a slot is in tenths, else version 4 byte for byte
(those two bytes 0), so a sound without a fine amount is the bytes it was and still loads on 0.22-beta4 and earlier
pool firmwares. A version-5 blob there is refused (their `va_blob_ok` takes 1..4: the slot plays INIT with its
record's macros), as a version 4 is on 0.21. The device manager and the CLI take version 5 (`fm1sounds.js`,
`fm1_install.py`: versions 1..5); placed on 0.21 (`vaToV3`) a fine AMT becomes its nearest whole number, with a note
("MOD 2 AMT +0.3: ChoralRoot 0.21 has whole amounts, 0 instead"). Every sound before version 5 has every slot whole
and sounds as it did, bit for bit (`cr_va_test t_coarse_golden`).

**Version 6** (2026-12-11, 0.46-ju06.5, the FM-1 only: `VA_JN`): the same 110 bytes; `VA_MFINE1` (value 107, byte
109) keeps slot 8's fine flag in bit 0 and holds the Juno settings in bits 1..5: bits 1-2 the HPF (0 FLAT, 1 236 Hz,
2 754 Hz, 3 the bass boost: the Juno's position + 3 & 3, so 0 is no filter), bits 3-4 the part's chorus (0 off, 1 I,
2 II, 3 I+II), bit 5 JUNO (the Juno's ranges). `va_pack` writes version 6 only when one of them is set, else version
5 or 4 as before, so every sound without them is the bytes it was. A firmware before 0.46-ju06.5 refuses a version 6
(its `va_blob_ok` takes 1..5). The device manager and the CLI take it and write a version 5 for such a firmware
(`fm1sounds.js vaV6Of` / `vaToV5`, `fm1_install.py va_v6_of` / `va_to_v5`; `vaToV3` goes through it): the bits
dropped with a note each, the chorus as the part's CHORUS send (I 50, II 80, I+II 110, as before 0.46-ju06.5),
JUNO's decays and releases moved up 15 steps (x 3 on the VA's scale, 10 s at most: the note counts those cut), ENV 1
left when it is the VCA's gate, a RES above 96 the VA's RES of the same damping (127 at most).

The blob (version 4, 2026-10-14; version 5 above) is 110 bytes: `'V'`, 4, then each value minus its minimum (all 7-bit; FTYPE 0..127 at
byte 28, FENV's hundredths 0..99 at byte 105; a synced LFO's RATE is its index in the sync list), then 2 zero bytes.
The size did not change: the pool, the sessions, the backups, `web/fm1sounds.js` and `tools/fm1_install.py` carry
the bytes as before (the two only widened their sound-file check to versions 1..4). Older blobs are still taken
(`va_blob_ok` checks each version's ranges) and converted on load (`va_unpack`; the next save writes version 4):

- version 3 (`'V'`, 3): FENV x 100 (the hundredths 0); a synced LFO's RATE (RATE x 14 / 128 picked one of 14
  divisions `8BAR 4BAR 2BAR 1BAR 1/2 1/4. 1/4 1/4T 1/8. 1/8 1/8T 1/16 16T 1/32`) becomes that division's index in
  the new list (`VA_DIV3_TO_SYNC`: every one is in it, the same length exactly). No factory preset has a synced LFO
  or a fine FENV, so every preset is the same patch in both versions and the goldens did not change.
- An older firmware meeting a version-4 blob refuses it (its `va_blob_ok` takes versions 1..3) and loads the init
  patch with the record's macros (`va_track_loaded`: a user slot whose patch is "missing"); a sound file of version 4
  is refused by an older page / installer ("not a VA patch (magic or version)"). Today's device manager and installer
  page convert a version 4 down to version 3 when they place it on such a firmware (`fm1sounds.js vaToV3`: FENV
  rounded, a synced RATE the nearest of the 14 divisions; docs/SOUNDS.md "A sound placed on a firmware before the
  pool"), and say what changed.

- version 2 (`'V'`, 2, the same 110 bytes; TYPE 0..3 at value 26, MORPH 0..127 at 103): FTYPE = (TYPE x 32 + MORPH)
  & 127, value 103 = 0. The render's position is TYPE x 32 + MORPH round the cycle in both versions, so the sound is
  the same bit for bit (checked against the version-2 engine on 600 random patches, MORPH, SPREAD and UNISON included).
  One exception: version 2 clamped TYPE's MORPH plus the matrix's FMORPH to 0..127 from TYPE; version 3 wraps the
  matrix's FTYPE round the cycle, so a version-2 patch whose FMORPH modulation hit that clamp moves on past it now. No
  preset uses FMORPH.
- version 1 (`'V'`, 1, 99 values, zero padding to 104 bytes): its values keep their places, FTYPE = TYPE x 32, the
  new ones take their init values (MODE BASIC, SPREAD / USPREAD 0: the sound as it was).

`va_pack` writes version 4, or 5 with a fine amount, or 6 with a Juno setting (the FM-1). `blob_set(0)` or a bad blob (magic, version, a value out of
range, padding not 0, an erased 0xFF record) loads the init patch: OSC 1 SAW at 100, the others silent, LP 100,
ENV 1 0/0/64/127/40, VEL 64, LFOs 70 Hz-index SIN at full depth, the matrix off, MIX 64. `blob_preset(k)` loads the
init patch with preset k's edits (`VA_PRESET_EDITS`, (index, value) pairs; their `FLT(type, ..)` writes FTYPE = type x 32).

**Sound loads.** Every load path calls `eng_fm6.c fm6_track_loaded`, which calls `va_track_loaded` (one guarded line):
a cr_ui.c preset load, `cu_load_user` / `up_load`, INIT, and an engine switch. A user slot of VA, marked by
`upreset.c up_values` (`va_user_pending`), loads its stored patch. A track whose P_E equal preset `t->preset`'s macros
loads that preset's patch. Anything else (INIT, a slot with no stored patch) loads the init patch with the track's
macros on it.

**The store** (`firmware/src/va_store.c`, ChoralRoot only). It holds 32 patches, slot k <-> patch k, in one storage.c
object (`OBJ_VASTORE = OBJ_PROJECT0`: A/B at 0x97000 / 0x98000, sectors ChoralRoot's projects never use). Its header
is 16 bytes plus 32 x 110 = 3536 bytes (store version 3, version-3 blobs), so the payload ends 3792 bytes into its
sector and the tail stays erased. It is mirrored in the pool and uses storage.c's commit protocol unchanged. Older
stores are converted in the mirror at boot and written as version 3 by the next save: a version-2 store (the same
size, version-2 blobs) by `va_store_v2` (each patch in place through `va_unpack` / `va_pack`: FTYPE as above; trace
`va: store version 2 imported (N patches)`), a version-1 store (104-byte blobs, 3344 bytes) by `va_store_v1` (in
place, the last slot first; trace `va: store version 1 imported (N patches)`). A bad patch is dropped. Hooks in `upreset.c`:

- `up_put` after a successful store: for a VA record, the patch of the part it was saved from goes to patch k. The part
  is a VA part whose parameters equal the record's (P_VOICE aside), the selected part first. For another engine's
  record, patch k is cleared.
- `up_put(k, 0)` (delete) clears patch k.
- `up_rename` keeps the stored patch.
- `up_boot` reads the store.

Saving writes the user bank, then the store (two flash erases, explicit saves only). With `CR_TRACE` (the emulator)
it prints `va: save slot N part P patch crc XXXX` and `va: load slot N patch crc XXXX` (CRC-32 of the blob, low
16 bits).

## Presets

19 chord sounds (bank rows `PRESETS` 25..43, after the 24 existing ones), 2 in the first 24 rows (CLOUD PAD and SHIMMER,
`PRESETS` 15 and 16, since GRAIN was dropped) and 4 basses (`ALGORITHM` 9..12; `mono`).
The bank trim column is 0 for all of them: the levels are set in the presets.

LUSH PAD, WARM PAD, GLASS PAD, SLOW STRINGS, ENSEMBLE STR, SYNTH BRASS (bank name "VA BRASS": ANALOG's BRASS is
"SYNTH BRASS" in the bank), SOFT BRASS, POLY KEYS, PWM KEYS, CLAV, SOFT LEAD, HOLLOW (sync), BELLS (ring), SWEEP PAD
(ENV 2 + LFO -> CUT), SOFT AAH (the "choir-ish": two detuned saws + an octave triangle through a resonant BP with a
slow LFO on the cutoff), ORGANISH (a sine stack 1, 2, 3, 4 x), DEEP SUB, PUNCH BASS, RUBBER BASS, SYNC BASS; then
version 2's (preset indices 20..22, bank rows 41..43): MORPH PAD (two MORPH oscillators at SHAPE 44 / 56 swept by two
slow LFOs on SHP1 / SHP2 in opposite directions, a sine an octave down, SPREAD 40), VINYL KEYS (a triangle + a sine an
octave up, keys-like, with OSC 4 NOISE VINYL at LEVEL 50, DENS 40: the crackle and the wow under it), WIDE STRINGS
(ENSEMBLE STR's four saws with SPREAD 110). VINYL KEYS' crackle is clicks by design: `wavclicks.py` counts them.
Then the all-synth bank's two (2026-10-07, preset indices 23, 24), which replace GRAIN's sounds in their bank rows
(`PRESETS` 15, 16; `cr_bank.c`): CLOUD PAD (two MORPH oscillators at SHAPE 40 / 72, their shapes moved apart by two slow
LFOs, 0.1-0.2 Hz, out of step, a third on the filter's SPREAD (base 60), LFO 1 a little on the cutoff, a sine an
octave up; ATK 96, REL 104) and SHIMMER (two saws an octave up at FINE -9 / +9, a saw a twelfth up, a triangle two
octaves up, DETUNE 40 and two LFOs on OSC 3 / 4's pitch, CUT 100, SPREAD 90; ATK 70, REL 112: its tail with the
reverb lasts about 12 s). Bank row 3, PIANO (was SAMPLE's), is FM6's (`eng_fm6.c`).

### Levels (the limiter)

The method is docs/INTEGRATION.md Defaults: a 6-note chord held, both parts at LEVEL 92, MASTER at power-on, the
share of 0.3..5.9 s under the limiter's gain. Measured on the host with `tests/va_levels.c`, which uses ChoralRoot's
mix (`fx_smooth`, `voice_fade_steal`) and the chord D4 F#4 A4 B4 C#5 E5 + SUB BASS D2. This harness is stricter than
the emulator figures in INTEGRATION: its references read STRINGS 0.3 / 21.9 % against the doc's 1.6 / 13.3 %. Limited
share, chord alone / with SUB BASS:

| preset | limited | peak / RMS with the bass |
| --- | --- | --- |
| LUSH PAD | 0 / 3.9 % | -4.7 / -15.9 dBFS |
| WARM PAD | 0 / 0.3 % | -5.7 / -16.3 |
| GLASS PAD | 0 / 0 % | -7.2 / -17.3 |
| SLOW STRINGS | 0 / 6.6 % | -4.7 / -15.6 |
| ENSEMBLE STR | 0 / 0.8 % | -5.7 / -16.1 |
| SYNTH BRASS | 0 / 0 % | -6.7 / -17.0 |
| SOFT BRASS | 0 / 0 % | -7.6 / -17.5 |
| POLY KEYS | 0 / 0 % | -8.5 / -18.4 |
| PWM KEYS | 0 / 0 % | -8.1 / -17.8 |
| CLAV | 0 / 0 % | -17.4 / -20.8 (decays) |
| SOFT LEAD | 0 / 0 % | -7.0 / -17.6 |
| HOLLOW | 0 / 0 % | -7.8 / -17.6 |
| BELLS | 0 / 0 % | -10.0 / -19.6 (decays) |
| SWEEP PAD | 0 / 3.9 % | -4.9 / -15.7 |
| SOFT AAH | 0 / 0 % | -7.0 / -17.4 |
| ORGANISH | 0 / 0.4 % | -5.6 / -16.5 |
| MORPH PAD | 0 / 1.5 % | -5.4 / -16.0 |
| VINYL KEYS | 0 / 0 % | -7.8 / -17.5 |
| WIDE STRINGS | 0 / 0.6 % | -5.7 / -16.7 |
| CLOUD PAD | 0 / 1.4 % | -5.6 / -16.1 |
| SHIMMER | 0 / 0 % | -6.1 / -16.4 |
| (ref) FM6 PIANO | 0 / 0 % | -8.9 / -19.3 |
| basses, with TINE EP's chord: DEEP SUB / PUNCH / RUBBER / SYNC | 0 % | -7.9 / -6.4 / -6.4 / -8.1 dBFS peak |

## CPU

Device estimate = host instructions / 100 x 1.7 % of the 2.9 ms half (docs/INTEGRATION.md Performance).

- A 6-note chord + SUB BASS, per preset (`tests/va_levels.c`, host instructions a sample -> device estimate):

| preset | instr | device | preset | instr | device |
| --- | --- | --- | --- | --- | --- |
| LUSH PAD | 1680 | 28.6 % | BELLS | 1715 | 29.1 % |
| WARM PAD | 1461 | 24.8 % | SWEEP PAD | 1714 | 29.1 % |
| GLASS PAD | 1574 | 26.8 % | SOFT AAH | 1608 | 27.3 % |
| SLOW STRINGS | 1703 | 29.0 % | ORGANISH | 1646 | 28.0 % |
| ENSEMBLE STR | 1850 | 31.4 % | MORPH PAD | 2269 | 38.6 % |
| SYNTH BRASS | 1500 | 25.5 % | VINYL KEYS | 1608 | 27.3 % |
| SOFT BRASS | 1539 | 26.2 % | WIDE STRINGS | 2191 | 37.3 % |
| POLY KEYS | 1543 | 26.2 % | basses (with TINE EP's chord) | 1440-1503 | 24.5-25.5 % |
| PWM KEYS | 1356 | 23.1 % | ref FM6 PAD | 1594 | 27.1 % |
| CLAV | 1537 | 26.1 % | ref ANALOG STRINGS | 1092 | 18.6 % |
| SOFT LEAD | 1538 | 26.2 % | CLOUD PAD | 2316 | 39.4 % |
| HOLLOW | 1822 | 31.0 % | SHIMMER | 2136 | 36.3 % |

  What the version-2 features cost (8 voices, `cr_va_test`-style driver, host instructions a sample): SPREAD (the second
  SVF, the side) about +440 (+55 a voice), a MORPH oscillator about +7 a voice over a BASIC saw; MORPH PAD 2278 (1847
  without its SPREAD, 1742 with BASIC oscillators), WIDE STRINGS 2151 (ENSEMBLE STR 1747). An FTYPE between the types
  (not 0 / 32 / 64 / 96) alone costs the general filter loop (weights instead of the type's switch), a few instructions a voice.
- Emulator `perf.sh (f)` (ENSEMBLE STR chord + PUNCH BASS, a chord change): average 31 %, worst block 43-45 %. The
  same script on MORPH PAD (PRESETS +40): 38 % / 54 %; on WIDE STRINGS (+42): 36 % / 52 %. The worst blocks fall at
  random times through the hold, the host's per-block noise also seen in scenarios (a)-(e). `poly` stays 8.
- `tests/regress.c` (8 notes, one part): `cpu/VA/*` in `tests/cpu_baseline.txt`.
- **On the unit the VA has no count to compare with** (docs/PROPHET.md "Counted"). Since 3y41 `CR_RAM_VA=1
  ./build.sh` links `va_render` (8406 B: the oscillators and the filter are inlined in it), `va_morph`,
  `va_render_mono` and `memset` at RAM instead of flash, the same instructions (docs/FX.md "Code in RAM", package
  F): what executing from the flash costs a VA chord is `pk_part0_us` on F against A. `SINE` and `TANH_Q15`, which it
  reads every sample, stay in flash. **On by default since 3y177** (measured: below, "Two cores"). Since GRAIN shares the filter's type weights (3y118) `va_fweights`
  is no longer inlined into `va_render`, and the switch failed to link ("relocation truncated to fit") until 3y177
  gave it a veneer (`cr_ram.c`): 5 functions, 9046 B, `ram_code.py cmp` 0 functions differ.
- `tests/target_budget.txt`: `va_render` (now the stereo body, `render2`; `va_render_mono` is `render`'s wrapper),
  `va_block`. The static cost grew with the new loops (MORPH, BROWN, VINYL, the general filter loop): 72014 against
  32669; they are alternatives, one voice runs one of each.

## Two cores (3y177)

With Dual Core On the chord part's VA voices are shared out between the cores, as P5's are since 3y46
(`engine_t.split` 28: a voice weighs 280 us, the unit's MORPH PAD; docs/DUALCORE.md "The VA's chord on both cores"):
core 0 prepares every voice (the envelope tick, the pitch, the matrix of `voice.c`), core 1 renders its share after
the bass part into `p5x_buf` and its stereo side into `p5x_side`, core 0 renders the rest into the part's buffers,
waits and adds both. Integer sums: the part is one core's render, bit for bit. A VA bass is core 1's as before.

**What a voice's render touches** (`eng_va.c va_render`, the audit; as docs/PROPHET.md "What a voice's render
touches" did for P5). Writes:

| what | whose | note |
| --- | --- | --- |
| `va_vs[part][voice]` | the voice's own | envelopes, HOLD, ramps' ends, `ph4`, SYNC's DC, NOISE's `nz` (BROWN's integrator, VINYL's crackle and hiss), SPREAD's right SVF, `ticks`, `stage`, `live` |
| `voice_t` `ph[0..2]`, `s[0..7]` | the voice's own | phases, the left SVF, the noise seed (`s[2]`: each voice its own xorshift, no shared generator), the increments, the last amplitude |
| `out`, `side` | the buffers it is given | core 1: `p5x_buf` / `p5x_side`; core 0: the part's |
| `va_pan_off[part]`, `va_rate_off[part][4]` | the latest note's voice alone (`v - t->v == t->m_vi`) | one writer whichever core renders it; read by `fx.c mix_part` (the pan) and the next block's `va_block` (the rates), both on core 0 after the join. Bytes beside the bass part's, which core 1 wrote while core 0 rendered the chord since 0.16: no word is both cores' |

Reads: the part's patch (`va_patch`, written by `va_block` and the main loop: the main loop does not run while the
audio ISR renders), the part's LFOs (`va_lfo[part]`: `va_block`'s, on core 0 before the hand-over), `t->p`, `t->mw`,
`t->m_vi`, the voice's note, velocities and RAND (the events' and the matrix's, before), `song.g[G_BPM]`, the
constant tables. Everything it calls is pure (the oscillators, `va_morph`, `va_brown`, `va_vinyl`, `tsvf_coef_k`,
`va_fweights`, `va_svf`, `softclip`, `soft_knee`). Its scratch (`acc`, `r3`, `sph`: 384 B) is on the stack: the
frame is 844 B, under core 1's 2816 B with `c1_part1_job`'s 68 (a VA bass went deeper already, through
`track_render_x`).

A voice given up for another note (stage 4) renders its fade as a whole voice and is shared out like the others; a
voice that ended (`va_done`) returns at once. The flash: `CR_RAM_VA` (on in a device build since 3y177) keeps both
cores' VA code off XIP (above).

**On the unit** (5BD75BE3, 2026-10-17, `perf_unit.py va fm6 --seconds 20`, 8 notes + bass, us of the 2902 us half;
shed: its rise in the run):

| va: MORPH PAD + PUNCH BASS | block | part0 | part1 | wait | c0busy | c1busy | late | shed |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| before (13b0adb), dry | 3263 | 2385 | 365 | 176 | 3319 | 706 | 32 | +30 |
| the split, VA from flash, dry | 2389 | 1498 | 1342 | 266 | 2339 | 1650 | 0 | 0 |
| the split, `CR_RAM_VA`, dry | **2103** | 1289 | 1159 | 229 | 2040 | 1454 | 0 | 0 |
| before, recording | 3384 | 2509 | 387 | 221 | 3527 | 717 | 51 | +50 |
| the split, VA from flash, recording | 2574 | 1593 | 1318 | 278 | 2633 | 1640 | 1 | +20 |
| the split, `CR_RAM_VA`, recording | **2287** | 1389 | 1159 | 243 | 2270 | 1449 | 0 | 0 |

The pad is 72 % of the half at its worst (was 112 %): no late half, no shed, dry or recording. A 6-note chord: 2098.

Proof: `tests/cr_c1_thread_test.c` (inline = thread = unsplit = every voice on core 1 = none, six VA-chord pairs, a
UNISON chord with USPREAD and MORPH PAD's SPREAD among them; ThreadSanitizer clean), test_cr.sh `cr_va_eight`.

## Memory

- RAM: about 240 bytes of .bss (`va_user_pending`, the store's read hook, the PAN offsets; `voice.c part_side`, 128
  bytes, the stereo side of the part being mixed; `cr_out.c`'s transposition per part, 8 bytes). The patches, the
  macros' last values, the LFOs and the per-voice state (2 x 8 x 112 bytes) are in the pool.
- POOL: about 6 KB (the store mirror is 3536 bytes, the voice state 1.8 KB). After version 2: RAM 92.3 %, POOL spare
  14420 bytes.
- Flash: the presets are (index, value) edit lists.

## JU-06 (engine 17; GitHub issue 81, 2026-12-01)

**JU-06** is the VA's voice under its own name and pool, for the Juno-106 sounds the device manager converts
(`web/fm1juno.js`, docs/SOUNDS.md "Juno-106 .syx import"). It is the engine picker's last entry (after WHEEL and GRAIN:
the engines before it keep their places), engine 17 (`ENGI_JU06`, `FELUCCA_JU06`: 1 on the FM-1, 0 on the SMK-37,
whose flash has no room left; it needs P5's 16 before it).

- **The engine** (`eng_va.c ENG_JU06`): `VA_ENGINE_COMMON`, the VA's own (the voice, `render` / `render2`, `block`,
  `done`, `.split`, the deep pages `VA_DEEP` and the 110-byte patch), its name and its presets. A part on JU-06 is a VA
  part: `va_is(e)` (the VA or JU-06) where the VA tested its own number (`va_track_loaded`, `va_pan`); the per-part
  state (`va_patch[]` etc.) is the same, so no RAM.
- **Its presets: INIT JU-06 and the Juno-106's 117 factory sounds** (0.46-ju06.4, 2026-12-08: "JU-06's factory
  presets", below). INIT JU-06 is its pool's INIT (`cr_bank.c pool_f0` 1, as the CZ-1's INIT TONE and P5's INIT P5):
  a Juno-106's starting panel (`fm1juno.js JUNO_INIT`: the saw at 8', VCF FREQ 127, VCA 64, ENV 0 / 0 / 127 / 30, no
  modulation) as the converter makes it for the panel (`JUP_INIT`, 2026-12-02: the pulse, the sub and the noise on
  OSC 2 3 4 at LEVEL 0, LFO 1 the Juno's LFO, MOD 1 2 3 its routes at 0, MOD 4 5 the mod wheel's vibrato, so every
  slider of the panel works from INIT; `web/test_juno.mjs` compares `sound_templates --ju06-init` with the JS). JU-06's
  macros' defaults are that preset's (CUT 120, ATK 20, REL 73: 88 before 0.46-ju06.5, the VA's scale), so its INIT loads it (`va_track_loaded` takes a
  preset's patch when the macros are the preset's). The pool's 01 .. 117 are BRASS (A11) .. OWGAN (B88); OPT +
  PRESETS onto JU-06 lands on 01, as on every engine. Before 0.46-ju06.4 INIT JU-06 was its one preset (an engine with
  no preset is not in the picker, `cu_engine_melodic`) and the factory sounds were user sounds the installers placed.
- **Its records** are engine 17 with the VA's patch, and the slot's patch header names the VA (14: `upool.c
  up_patch_hdr`), so the VA's reader (`up_read_va`), `cr_backup.c crb_bank_ok` and the clients (a "va" patch, header
  14) take them unchanged; the record's engine says JU-06. A firmware without JU-06 (0.46 and older) reads a JU-06
  record as an empty slot (`up_valid`: engine < NENGINES) and refuses a bank holding one (rc 2): the clients ask the
  firmware first (SELECT engine 17 at a position no pool has: rc 2 there, rc 1 without it; `fm1sounds.js hasJu06`,
  `fm1_install.py has_ju06`) and write a JU-06 sound as a VA sound where it is missing. **Before going back to a
  firmware without JU-06, move the JU-06 sounds to the VA** (Keep them, delete them, then Place them again on that
  firmware: they go in as VA sounds), or they are lost to it.
- **Its editor is a Juno-106's panel** (2026-12-02; `design/layouts/designs/ju06-panel.json`, compiled by
  `tools/gen_layout.py` as P5's rows are: docs/LAYOUT-TOOL.md "Step 4"; `cr_pages.c cp_deep` serves it, every cell
  going through to its VA (page, col), so the patch, the blob, SysEx and the device manager see the VA's addresses).
  Five screens, a slider (`bar`) a Juno slider:

  | Group (button) | Screen | Lane 1 | Lane 2 |
  | --- | --- | --- | --- |
  | OSC (FX) | `DCO` | SAW PULSE SUB NOISE: OSC 1..4 LEVEL | LFO (MOD 1 AMT, LFO 1 to PITCH), PWM (OSC 2 SHAPE), PWM LFO (MOD 3 AMT, LFO 1 to SHP2), RANGE (OSC 1 COARSE) |
  | FILT (SEL) | `VCF`, the filter's curve | FREQ RES ENV KYBD: CUT RES FENV, FILTER+ KTRK | LFO (MOD 2 AMT, LFO 1 to CUT), DRIVE, HPF (FILTER+ HPF, 0.46-ju06.5) |
  | ENV (ENV) | `ENV`, the envelope | ATTACK DECAY SUSTAIN RELEASE: ENV 2 | VCA ATK .. VCA REL: ENV 1 |
  | LFO (LFO) | `LFO` | RATE, DELAY (LFO 1 FADE), CHORUS, JUNO (VOICE's, 0.46-ju06.5) | - |
  | MOD (SEQ) | `MOD`, then EXPR | MOD 4: SRC DST AMT (the mod wheel: MODW to DEP3) | MOD 5 (the mod wheel: LFO3 to PITCH) |

  FX and MIX are every engine's. The Juno's behaviour, in `eng_va.c va_ju06_with` (JU-06 only, on every write of the
  value: the editor, MIDI CC): **one envelope**, ENV 2's A D S R set ENV 1's too (and the macros ATK / REL), unless
  ENV 1 is the VCA's gate (ATK 6, DEC 0, SUS 127, REL 16, the converter's VCA GATE), the VCA row setting ENV 1 alone;
  **RANGE** (OSC 1's COARSE; OPT snaps octaves: 16' 8' 4') moves the other pitched oscillators as far (the pulse, the
  sub; not the noise; each clamped to +-24); **LFO 1's RATE and DELAY** (FADE) set LFO 3's, the mod wheel's vibrato
  (below). **The chorus**: a JU-06 sound carries its record's P_CHOR as the part's CHORUS send, set as it loads, its
  reverb and delay left (`cr_ui.c cu_sends_own`, as an FM TONE sound with SENDS carries its three); saved, the part's
  amount (FX off too). Until 0.46-ju06.5 the converter put the Juno's chorus (off, I, II, I+II) there, 0 / 50 / 80 /
  110; since, it is in the patch (VOICE CHORUS, "Closer to the Juno-106" below) and the send is 0. The panel
  binds fixed places, so the converter lays a JU-06 sound out for it (`web/fm1juno.js junoToVa` with `panel`: OSC 1 saw,
  2 pulse, 3 sub, 4 noise always, a level 0 when off; LFO 1 the Juno's LFO; MOD 1 / 2 / 3 its three LFO routes, there at
  0; MOD 4 / 5 the mod wheel; no chorus copy on an oscillator); a VA sound keeps the VA's layout (the copy). Not on the panel (the patch keeps
  them, the VA's pages do not show on JU-06): the waves and modes, ENV 3 / 4, LFO 2..4, MOD 6..8, the spread, HOLD,
  VEL. **Its tables live in the second resource region** with P5's rows (`cr_layout.h CR_LAYC_RES`, `.res2.lay`: the
  sources, the screens, the value names; the copied pages and the strings stay in the image): refused, no layout is
  served, P5 shows its own pages and JU-06 the VA's (`tests/cr_res2_test.c`).
- **The mod wheel** (2026-12-02; MIDI CC 1, the SMK-37's wheel too: the part's `t->mw`, the matrix's MODW): a Juno's
  lever brings more of the LFO onto the pitch, FM-106 takes CC 1 as its DCO LFO slider (`fm106.c CC_ENTRIES`). A
  Juno-106 patch holds neither (16 sliders and 2 switch bytes: the lever and the bender are the panel's), so the
  converter gives every sound the same vibrato on the wheel (`web/fm1juno.js` `wheel`): LFO 3 is the Juno's LFO again
  (its RATE and DELAY, a triangle) at DEPTH 0; **MOD 4: MODW -> DEP3 63** opens it with the wheel (DEPTH 0 .. 125) and
  **MOD 5: LFO3 -> PITCH 5.6** puts it on the pitch: +-103 ct with the wheel at its top (FM-106's DCO LFO at 127: +-104),
  on top of the patch's own DCO LFO (MOD 1), where FM-106's CC 1 replaces its slider. The wheel down, the sound is the
  patch's bit for bit (`tests/cr_va_test.c`). On JU-06 the panel's RATE and DELAY move LFO 3 with LFO 1
  (`va_ju06_with`); MOD 4 and MOD 5 are on the panel's MOD screen, to set the depth or to route something else; the
  three sounds of the bank whose filter sings alone have their pitch routes after them (MOD 6, 7: off the panel). A VA
  sound has the same two slots after its own (a note if none are left).
- **Cost** (the device build 0.46-ju06.1, 2026-12-01, GitHub Actions on the fork): XIP 572 892 B of 573 440 (+528 B
  over 0.46's 572 364: one `engine_t`, the name, the edit list, the few lines; 548 B left), RES2 14 160 B (+24: the
  preset entry), RAM and POOL unchanged by it (no state of its own), the boot stub the locked one. **With the panel**
  (the device build 0.46-ju06.2, 2026-12-02, GitHub Actions run 46851403075 on the fork): XIP 573 212 B of 573 440 (+320
  over 0.46-ju06.1: the panel's copied pages, `va_ju06_with`, `cu_sends_own`; 228 B left; one core 569 484), RES2
  15 992 B of 16 320 (+1 832: both layouts' sources, screens, texts and heads; 328 B left), RAM 95 360 B (+64: the
  served `eng_deep_t`). **With the mod wheel** (the device build 0.46-ju06.3, 2026-12-02, GitHub Actions run
  46931426890 on the fork): XIP 573 260 B (+48 over 0.46-ju06.2: LFO 3 in `va_ju06_with`, INIT JU-06's longer edit
  list; 180 B left; one core 569 516), RES2, RAM and POOL unchanged. The first build, with the sources and screens alone
  in the region, overflowed XIP by 60 B. **With the factory presets** (the device build 0.46-ju06.4, 2026-12-08,
  GitHub Actions run 48136560475 on the fork): XIP 573 276 B (+16 over 0.46-ju06.3: the decoder, the third region's
  check, the chorus on load, less `JUP_INIT`, now in the region; 164 B left, so FM TONE's, GRAIN's and WHEEL's lists
  stay in XIP; one core 569 180), RES 48 880 B unchanged, RES2 15 968 B (-24: INIT JU-06's entry, now in the third
  region), RES3 7 004 B of 8 128 (86.2 %), RAM 95 328 B, the update loader `ota.bin` 7 939 B (+232: the third
  region). **With the Juno settings** (the device build 0.46-ju06.5, 2026-12-11, GitHub Actions run 48793515761 on
  the fork; "Closer to the Juno-106" below): XIP 573 028 B (-248 under 0.46-ju06.4, 412 B left; one core 568 884),
  RAMTEXT 23 588 of 24 576 (`va_post` and the JUNO loop), RAM 96 352 B (+1 024: the chorus's lines), POOL 335 248 B
  (+80: their states; 8 816 B spare), RES2 16 024 B (+56: three panel cells, the HPF's and chorus's names), RES3
  7 996 B of 8 128 (+992: QUAD's, GRAIN's and WHEEL's lists in, JU-06's presets 763 B smaller). The
  64 sounds as factory presets would take about 4.5 KB (each about 17 values from the bank's common ones, its entry
  and name; measured: a build with them overflowed RES2 by 6 392 B): no region had it, so they stayed the pack's,
  until the third region ("JU-06's factory presets", below). **Until 0.46-ju06.4 the installers placed the factory
  sounds** (2026-12-08; until then the 64 Future Classic sounds; from 0.46-ju06.4 they remove the copies instead):
  "Then place the Juno-106's 128 factory sounds" (ticked; later "Then sort out the JU-06 sounds"; gone from the web
  installer since 2026-12-14, below) ran after an install (`web/index_pkg.html placeJu06` until then, `fm1sounds.js
  installPack`): on a ChoralRoot with JU-06 (hasJu06), the packs `packs/ju-06-install.json` names (factory bank A,
  then B). The slots they take: those of the JU-06 sounds of their names already there (installed again: nothing
  written; an older layout of the pack: updated), then the free ones; the 128 fill the whole pool, so when those run
  short, the slots of the Future Classic sounds the installer (or the manager's Place all) placed before and nobody
  touched since. The sounds go into those slots **in slot order**, A11 in the lowest, B88 in the highest, so JU-06
  lists them as FM-106 does (an engine's added sounds follow their slots: docs/PRESETS.md "A pool per engine"). Until
  2026-12-08 the free slots were filled first, so over the 64 Future Classic sounds bank A landed in U065..U128 and B
  in U001..U064, B listed first; the next install puts them back in order (128 updated). `ju-06-install.json`'s
  `replaces` holds the digests of the Future Classic sounds (`fm1sounds.js
  slotDigest`: FNV-1a 64 of the slot's 384 bytes; the three versions of the Future Classic pack, 0.46-ju06.1 .. .3,
  `tools/juno/make_ju06_install.mjs` from git), so a Future Classic sound edited, renamed or saved over has another
  digest and stays. What does not fit is left out and counted; the user's other sounds untouched (the backup taken
  first holds them all); without JU-06, nothing. Future Classic and Lixor stay the manager's packs.
  `tools/fm1_install.py` does the same after a ChoralRoot package (`run_ju06_pack`, `install_pack`, `slot_digest`;
  `--no-ju06-pack` skips it, `--ju06-pack FILE` places that pack instead; never fails the install: what goes wrong is
  printed), tested in `tests/install_test.py` (`ju06_pack`, its digests checked against the JS's).
- Tests of the panel: `tests/cr_ju06_test.c` (the served pages, copies of the VA's descriptors; the screens; every cell
  turned; one envelope and the gate; RANGE; INIT JU-06's wheel slots and LFO 3 following the panel's RATE and DELAY;
  the chorus carried, saved and loaded; none of it on the VA), `tests/cr_va_test.c` (MODW -> DEP3: the wheel down the
  sound unchanged bit for bit, up a vibrato),
  `tests/cr_layout_test.c` (the compiled tables), `tests/gen_layout_test.py`, `tests/cr_res2_test.c`,
  `tools/emu/scripts/ju06_panel.txt` (`test_cr.sh`: the screens, KNOB 1 on FREQ and ATTACK, a chord through the edit),
  `web/test_juno.mjs` (the converter's panel layout, the chorus send, the mod wheel's slots).
- Tests: `tests/cr_pool_test.c` (the picker, INIT JU-06, a sound saved on JU-06 back after a power cycle byte for byte,
  its header the VA's, in JU-06's pool and not the VA's, a switch from the VA), the engine counts of `cr_fm6_test`,
  `cr_prophet_test`, `cr_cz_test`, `tools/emu/scripts/ju06_chord.txt` (`test_cr.sh`: OPT + PRESETS -1 to JU-06, then
  PRESETS -1 to its INIT JU-06, a held chord and a chord change, silence after; clicks counted from after the chord's
  attack from silence, a Juno's ENV A 0).

### JU-06's factory presets (0.46-ju06.4, 2026-12-08)

JU-06 has the Juno-106's factory sounds as factory presets: INIT JU-06, then A11 .. B88 in FM-106's order but for the
11 drums, percussion and effects (A32 Steel Drums, A64 Snare Drum, A65 Tom Toms, A66 Timpani, A67 Shaker, A81 Gong,
A83 Drum Booms, A84 Dust Storm, A86 Hand Claps, B32 Helicopter, B63 Thunder): 118 presets, without the "A11" codes.

- **The names** are Roland's full ones (synthmania's "Juno-106 Factory Preset Group A / B" pages, kept with their
  source in `tools/juno/ju06_factory_names.json`), in capitals and shortened to 12 characters as PROPHET's are
  (`tools/gen_prophet_factory.py`): a hand-written `SHORT` for the 25 longer ones ("MOVING STRGS", "E. PIANO I",
  "AUTO REL SWP"), and `SHORT_AT` numbers Roland's 5 repeated names "2" (ORGAN I 2, BRASS 2, BRASS ENS 2, HIGH STRGS 2,
  ROCKET MEN 2). The generator refuses an empty name, one over 12 characters or with a character the screen lacks,
  two presets of one name and a `SHORT` entry nothing uses.
- **The sound** of each is the converter's (`web/fm1juno.js junoToVa(..., {panel: true})`, as in the factory A / B
  packs: the panel's layout, the mod wheel's vibrato), from FM-106's `FACTORY_PRESETS` as `tools/juno/make_juno_pack.mjs`.
- **The format** (`tools/juno/make_ju06_presets.mjs` writes `firmware/src/ju06_presets.h`, generated and committed):
  the 118 `preset_t` (as the VA's: `e[8]`, the macros, taken from the decoded patch so `va_track_loaded` reloads a
  preset; `env[]` ENV 1; `fx = {0, send + 1, 0, 0}`: the CHORUS send, 0 for all since 0.46-ju06.5), their names,
  INIT JU-06's edit list (`JUP_INIT`), then `JU06_COLS` (the 32 patch values some preset sets, value 107 the Juno
  settings among them) and per preset a 4-byte mask and the values of its set columns, on INIT JU-06's patch
  (`eng_va.c ju06_preset_patch`); the macros' and ENV 1's values are not columns: the decoder writes them from the
  preset's `e[]` and `env[]`, which are its patch's (since 0.46-ju06.5: 9 columns and a mask byte fewer, -763 B, for
  QUAD's lists in the region). 6 339 B (7 000 in 0.46-ju06.4), in the third resource region with QUAD's, GRAIN's and
  WHEEL's lists (`RES3_JU06`, `RES_PRESET_SMK`: docs/BOOT-SAFETY.md "The third resource region"; 0.46-ju06.3 left
  180 B of app slot and 328 B of RES2): only the decoder is in XIP. As the VA's edit lists they would take about
  9 500 B, as one stream 8 600; LZ4 (CZ-1's `cz_lz4_block`) gives back under 100 B of them.
- **The chorus**: the preset's `fx[1] - 1` is the part's CHORUS send its load sets, as a JU-06 user sound's
  (`cr_ui.c cu_load`); INIT JU-06's `fx` is 0 and leaves the send as it is. In 0.46-ju06.4 it was the Juno's chorus
  (off, I, II, I+II: 0, 50, 80, 110); since 0.46-ju06.5 the chorus is in the preset's patch (VOICE CHORUS) and the
  send is 0.
- **When the region is missing** (an install cut short and not resumed, M-Flasher, the Transporter: docs/BOOT-SAFETY.md)
  the splash says PRESETS MISSING; JU-06 keeps its 118 places, each named NO PRESET, and plays the init patch
  (`va_track_loaded`: `CR_REGION_GONE`, as the VA's); the user sounds are untouched. The next install of ChoralRoot writes the region.
- **The web installer leaves the JU-06 sounds alone** since 2026-12-14: no "Then sort out the JU-06 sounds" checkbox,
  nothing read, placed or removed after an install (`web/test_installer.mjs`). The JU-06 builds it offers have the
  factory presets, so there is nothing to place; an FM-1 updated from 0.46-ju06.3 or earlier keeps the copies an
  earlier install put in its user slots until they are deleted in the device manager or by `tools/fm1_install.py`.
- **`tools/fm1_install.py`** still does it after a ChoralRoot package (`run_ju06_pack`; `--no-ju06-pack` skips it;
  what the web installer did until 2026-12-14): on 0.46-ju06.4 and later (`fm1sounds.js ju06PresetsOf`, `fm1_install.py ju06_presets_of`: a
  "0.46-ju06.N" version with N below 4 is one without) they place nothing and remove the untouched copies of the 117
  an earlier install placed in the user slots (`ju-06-install.json`'s `remove`: their slot digests, as `replaces`;
  `removeUntouched` / `remove_untouched`), freeing their slots; a copy edited, renamed or saved over stays, and so do
  the 11 sounds the firmware leaves out. The status says how many went and how many slots are free.
  `--ju06-pack FILE` still places that pack. On an earlier firmware they place banks A and B as before.
- **The clients** know the count by the firmware's version (`fm1sounds.js factoryOf(engine, version)`: INIT JU-06
  alone before 0.46-ju06.4, the 118 from it), since a user sound's pool position follows the factory presets
  (`1 + presets + rank`): the device manager's rows, SELECT, its simulator. The device manager has a JU-06 factory
  pack (`web/packs/factory-ju-06.json`, `tools/make_packs.py`: Keep / Restore as for the other engines); the factory
  A / B packs stay for the firmwares before.
- **Limits**: a MIDI program change reaches pool positions 0 .. 127, so JU-06's user sounds after the 10th
  (position 128 on) are reached on the unit and from the manager, not by a program change. The power-on sound is kept
  as engine and position (`cr_settings.c crs_sound`): a JU-06 user sound chosen before the update names a factory
  preset there now; choose it again (sessions reload by slot, unaffected). JU-06's factory presets cannot be marked as
  favourites (the favourites' object has no room for a section of 118: `cr_favs.c CRF_PACK_MAX`); a mark on a user
  slot the installer freed stays with its slot, as for a replaced factory preset.
- **Tests**: `web/test_juno.mjs` (every preset's blob, name, macros and chorus against `junoToVa`, through
  `sound_templates --ju06-presets`), `tests/cr_ju06_test.c` (the presets' macros and ranges, `va_track_loaded`, the
  chorus loaded, INIT's none), `tests/cr_pool_test.c` (01 BRASS with chorus I, FLUTES chorus off, the first user sound at 118), `tests/cr_res2_test.c` (the
  region refused: NO PRESET and the init patch, then back; BRASS's chorus I in its patch), `tests/ldr_test.c` (the
  loader's cuts with three regions),
  `tests/regress.c` (five goldens: INIT, STRINGS, SYNTH BASS I, PLUCK BELL, and since 0.46-ju06.5 CLOCK CHIMES, whose
  filter sings; a Juno's release reaches 30 s, and its effect sounds ring past the suite's 12 s on purpose), `tools/emu/scripts/ju06_factory.txt` (BRASS with chorus I,
  MOVING STRGS with chorus II), `web/test_sounds.mjs`, `web/test_manager.mjs`, `web/test_installer.mjs`,
  `tests/install_test.py` (the version rule, the removal, the factory table).
- **On the unit** (the user's FM-1, 2026-12-08: 0.46-ju06.4 installed over 0.46-ju06.3 with the local installer):
  no PRESETS MISSING, JU-06 lists INIT JU-06 then BRASS .. OWGAN with their chorus, the installer removed the
  untouched copies from the user slots; back to 0.46-ju06.3, JU-06 has no factory presets but INIT; installed again,
  they are back.

### Closer to the Juno-106 (0.46-ju06.5, 2026-12-11)

A Juno engine of its own (FM-106's, measured 2026-12-11) does not fit the FM-1: 6 to 17 KB of code against 164 B
left, about 45 % more CPU than JU-06. So JU-06 came closer to the Juno inside the VA's voice, on what set the
conversion furthest from it over the 117 factory presets: the HPF played flat (92 presets), the chorus as the FM-1's
send (60), a resonance that would not self-oscillate (17 at RES 115 and up), decays and releases past the VA's 10 s
(13 and 9). Three settings of the patch's version 6 ("The patch and the blob"), the FM-1 only (`VA_JN`, under
`FELUCCA_JU06`: the SMK-37's build is the bytes it was), each off by default, so every sound saved before plays as it
did, bit for bit (`tests/golden.txt`: every VA render the same). The constants are FM-106's (PatttF/fm-106 a17aeb5,
GPL-3.0-only as ChoralRoot: LICENSING.md), rewritten in fixed point; no code of it is copied.

- **HPF** (FILTER+ col 1; the panel's VCF lane 2): the Juno's four positions, on the part after its voices
  (`engine_t.post`, `eng_va.c va_post`, in RAM with `CR_HOT_VA`), as the Juno has its HPF after the VCA and FM-106
  filters the sum of its voices (`fm106_hpf_process`). BOOST: two 1-pole TPT shelves, +10.5 dB at DC, +1.4 dB up
  high; FLAT: nothing runs; 236HZ and 754HZ: a 1-pole TPT high-pass. Not FLAT, FM-106's 0.35 Hz DC blocker (C38) runs
  before it. Its output saturates at the mix's 884000. It takes the part's mid: the side of SPREAD and USPREAD passes
  unfiltered.
- **CHORUS** (VOICE col 1; the panel's LFO screen): FM-106's model of the Juno's BBD chorus (`fm106_chorus_process`),
  in the part (`va_post`): I 0.514 Hz +-81 samples, II 0.863 Hz +-75, I+II 9.75 Hz +-9 (the triangle rounded towards
  a sine), round 154 samples (3.5 ms); I and II read the line left and right in antiphase (the part's side: L = mid -
  side, R = mid + side, so `engine_t.post` takes the side and its flag), I+II both at once (a vibrato, mono); dry x
  0.647, wet x 0.943 (FM-106's IC6 0.863 : 1.257). Simplified: two 1-pole 9.6 kHz low-passes into the line instead of
  its two 2nd-order Butterworths, a linear read as the FM-1's own chorus (`cr_fx.c xc_block`) instead of its Hermite,
  no soft limit, the delay moved by the block. The line: 256 `int16` a part (the part / 32), 1 KB in RAM; the
  states (the HPF's, the triangle, the line's filters) in the pool, afresh at the part's first block without a voice.
  The FM-1's CHORUS send stays the part's: the converter writes 0, the user may add it.
- **JUNO** (VOICE col 2; the panel's LFO screen; on in INIT JU-06 and every new conversion): the Juno's ranges.
  ENV n's DEC and REL last 3 times as long (`va_env_c`: a third of the coefficient), 3 ms .. 30 s instead of 1 ms ..
  10 s, shown on the glide's scale (`F_GLIDE`); the VCA gate's values (ATK 6, DEC 0, SUS 127, REL 16) stay the
  converter's, its release 9.6 ms. RES up to 96 is the VA's law, above it the Juno's: the damping (2432 + 120) u^2 /
  961 - 120 with u = 127 - RES (`VA_JK0`, `VA_JKB`), 0 at about RES 120 (the Juno-106 at about 119 of 127, its
  ladder's k at 4), slightly negative from 121: the filter sings at its cutoff. On the plain low-pass alone (no
  SPREAD, USPREAD or FTYPE between types: those keep the VA's law, and do not self-oscillate), through a loop whose
  band-pass state is soft-saturated (`soft_knee`, `VA_JKNEE` 6000) instead of the hard clamp: the oscillation
  settles at 0.25 .. 0.37 of a voice, THD under 0.4 %, its pitch the cutoff's; a fresh voice at RES's top is seeded
  (`VA_JSEED`), so the filter sings with no oscillator, from 10 to 160 ms (the lowest cutoffs slowest).
- **The converter** (`web/fm1juno.js junoToVa`, `panel`): the HPF's position (`(hpf + 3) & 3`), the chorus, JUNO;
  DEC and REL on the x3 scale; RES on the Juno's law (`jvResOf`: 127 when the Juno's k is 4 or more); P_CHOR 0; the
  `hp` and `subHp` level factors gone (the HPF acts); a note past 30 s ("JU-06's longest decay / release is 30 s":
  6 decays and 4 releases of the presets go up to 106 s at FM-106). A VA sound (no `panel`) keeps its layout, the
  VA's ranges and the drifting copy for the chorus. The presets, INIT JU-06 and the packs are converted again
  (`ju06_presets.h`, the factory A / B, Future Classic, Lixor and `factory-ju-06` packs).
- **Levels** against FM-106's renders (`tests/va_levels.c`, the 128 factory sounds, VA minus FM-106 about their
  median): the spread from 6.75 dB to 5.72 dB; the sounds at Juno RES 115 and up from -7.1 dB to -1.3 dB, the knee
  chosen for it (24000: +4.5 dB, three of them +12 .. +19; 3000: -5.2). The HPF groups closer to 0. No global trim:
  the pack's median against the VA factory's moved nearer (held -21.9 to -19.2 LUFS against -16.3, phrase -20.3 to
  -18.5 against -17.9, notes -26.0 to -23.9 against -23.5).
- **The sounds already on an FM-1** (Future Classic and Lixor placed by the manager, user sounds) stay as they are:
  version 5, the VA's ranges, their chorus the send. Placed again from the manager, they get the new conversion.
  The installers' `ju-06-install.json` keeps the digests of the copies they placed until 0.46-ju06.4 (the copies on
  the units; `tests/fixtures/ju06-placed.json` holds those sounds for the tests).
- **Limits**: past 30 s a decay or release is capped (a note); the chorus's Butterworths, soft limit and Hermite
  read are simplified (above); SPREAD and USPREAD's side passes the HPF and the chorus unfiltered; the
  self-oscillation is the plain low-pass's only.
- **Room** (the device build, GitHub Actions run 48793515761 on the fork): the new code is about 1 900 B of XIP
  (`va_post` 1 KB and the JUNO loop, both in RAMTEXT and so in the image too; the columns, `desc`, the version 6),
  and 0.46-ju06.4 had 164 B left. The first build failed the pool's 8 KiB rule (7 920 B spare with the chorus's
  lines there: they are in RAM, 1 KB of its 2.9), the second overflowed XIP by 1 428 B. Found: QUAD's lists and
  patches (1 344 B) and GRAIN's and WHEEL's (312 B) in the third region (their readers ask `CR_REGION_GONE`: refused,
  NO PRESET), with room made there by JU-06's presets dropping the columns their `preset_t` carries (the macros and
  ENV 1, -763 B: the 118 patches decode byte for byte as before); 88 more of the engines' main-loop functions built
  for size on the FM-1 (`tools/size_fns.py SIZE_FUNCS_FM1`: the deep pages, blobs, preset patches and sound loads,
  about 540 B; no audio function touched, the SMK-37 build as it was). XIP 573 028 B of 573 440: 412 B left. Not
  taken: the JUNO loop folded into the plain one (-450 B on a Thumb build, but a test a sample in every VA voice).
- **Cost**: host instructions a sample (`tests/regress.c`, 8 notes): INIT JU-06 1347 (1350 before), STRINGS (BOOST,
  chorus II) 1733 (1638), PLUCK BELL (BOOST, chorus II) 1782 (1684), SYNTH BASS I 1836 (1791), CLOCK CHIMES (BOOST,
  chorus I, RES 127) 1673: under the VA's heaviest (2648).
- **Tests**: `tests/cr_va_test.c` (`t_juno`: the columns and their bits beside slot 8's fine flag, versions 4 / 5 /
  6 and the round trip, DEC / REL on the glide's scale and a release 3 times as long; `t_jres`: RES 127 with no
  oscillator sings at the cutoff (the pitch from interpolated zero crossings), settled by 0.25 s at 0.25 .. 0.37 of
  a voice, at several cutoffs; RES 118 rings and does not sing, JUNO off at 127 is silent; RES 0 / 48 / 96 the VA's
  samples bit for bit; RES 127 with DRIVE 127, FENV 63 and 6 voices within 6 voices' peak; `t_jdsp`: FLAT and OFF
  touch nothing; the HPF's gain at 9 frequencies within 0.05 dB of FM-106's float reference, -3 dB at 236 Hz and
  754 Hz, BOOST +10.1 dB at 20 Hz and +1.4 high; BOOST on a loud low note within the mix's bound; the chorus's taps
  (left 154 - depth, right 154 + depth, I+II both at 154 - 9 and no side) and its triangle within the line; the
  state afresh at rest), `tests/cr_ju06_test.c` (33 panel columns), `tests/cr_layout_test.c`,
  `tests/gen_layout_test.py`, `tests/cr_pool_test.c` and `tests/cr_res2_test.c` (BRASS's chorus I in its patch, the
  send 0), `tests/regress.c` (the five JU-06 goldens), `web/test_juno.mjs` (the converter: the bits, the x3 times
  within 4 %, the RES law's damping against the VA's, the gate), `web/test_sounds.mjs` and `tests/install_test.py`
  (`vaV6Of` / `vaToV5`, `va_v6_of` / `va_to_v5`: the notes, the remapped RES, the chorus as the send).

## Tests

| test | what |
| --- | --- |
| `tests/cr_va_test.c` (`sh tests/run_cr_tests.sh`) | blob round trip of 2000 random patches; bad blobs -> init; the page table against the patch ranges; set clamps; macros both ways; `va_track_loaded`; every preset's blob and macros; the envelopes reach sustain, end, and keep ATK / HOLD times; the LFO SYNC divisions at 60 / 120 / 180 BPM (1 %); 1.4 s of a 6-note chord per preset (no int32 wrap, peak < 0.9 FS at LEVEL 92, voices free after the release); the matrix at its extremes on every wave and filter type (no overflow) |
| `tests/cr_va_test.c`, version 2 | a version-1 blob (1000 random ones) and a version-1 store (`va_store_v1`, empty and bad slots) import with every old value, the new ones at init; the page table (MODE first on OSC n+, VOICE USPREAD, MOD 1 at 24); `desc` and `set`'s NOISE rules (WAVE clamped, KTRK off once); MORPH at SIN / TRI / RAMP / PULSE = the BASIC wave aligned (+-1 LSB, 50000 phases), at SAW / SQR = BASIC SAW / SQR through the whole voice bit for bit; MORPH continuous (no step > 64 between neighbouring positions up to the square; the pulse's width moves only its edges); BROWN's HF energy < 1/50 of white's (SHAPE 0) and its level, VINYL sparse (~4 clicks / s at DENS 40, 0.06 % loud samples) and denser at 127; FTYPE 0 / 32 / 64 / 96 = the discrete types bit for bit (the plain loop against the crossfade loop), 16 between LP and BP, 127 next to LP; SPREAD 0: render2 = the mono render bit for bit, no side, every preset; SPREAD 127: R brighter than L; USPREAD voice 0 hard left, voice 7 right, none in POLY; the matrix extremes with the modes, FTYPE, SPREAD, USPREAD (no overflow, voices end) |
| `tests/cr_va_test.c`, version 3 | the page layout (FILTER: CUT RES FTYPE FENV; FILTER+: KTRK, blank, SPREAD, DRIVE; labels, FTYPE's descriptor and 128 names, the matrix's `FTYPE`); macros through the new columns (CUT, FENV, DRIVE); a version-2 blob for every TYPE x MORPH (512) -> FTYPE = TYPE x 32 + MORPH, every other value kept, a v3 round trip; a version-2 store converted in place (`va_store_v2`, empty and bad slots); the WAVE column per MODE (`get` / `set` / `desc`): BASIC `WAVE`, MORPH `MORPH` (= SHAPE both ways, clamped 0..127, names per value as version 2's, the wave kept for BASIC), NOISE `NOISE` (types, a stored value above VINYL reads WHITE), SHAPE's labels; the version-1 import's FTYPE = TYPE x 32 |
| `tests/cr_va_test.c`, `t_dst2` | the appended destinations' names and numbers (FTYPE 22, 30 in all); `mod_dst` for every page and column (OSC n / n+, MORPH's WAVE column, FILTER, FILTER+, LFO n, none on ENV / LFO SYN / VOICE / MOD, the track parameters); VEL -> DRIVE / SPRD / FENV / DEP1 each changes the sound (DEP1: LFO 1 at DEPTH 0 onto PITCH, opened by the matrix); their extremes (LFOs and ENVs at +-64 / 63 onto all of them, render2): no overflow, voices end |
| `tests/cr_va_test.c`, version 4 (`t_hires`, `t_lfo_sync`) | FENV in hundredths: set / get (-64.00 clamps, 0.04 = whole 0 + 4, -0.01 = -1 + 99, 63.99, the macro P_E2 the whole number and a macro move clears the hundredths), the page's F_FIX2 range = the patch's x 100; one note at FENV 0.00 / 0.04 / 1.00 renders three different sounds (0.04 nearer 0.00); the blob carries -12.34, hundredths 100 and version 5 refused; every factory preset as a version-3 blob = the same patch, and sounds. The sync list: 42 names (<= 5 characters), every item's period at 60 / 120 / 300 BPM within 0.1 % (the ms ones in ms), the cycles in 8 bars at 120 BPM, the phase after 8 bars through `va_block` (1/4: back at 0; 8BARD: 2/3 on), the matrix's RATE1 to both ends, version 3's 14 divisions to the same lengths and a version-3 blob's synced RATE (all 128 values) converted, a free RATE kept; `desc` (synced: the list, F_ENUM; free: the column), SYNC on / off moving RATE (70 -> 22 -> 67), the clamp, the text `1/16T` |
| `tests/cr_va_test.c`, version 5 (`t_fine`, `t_coarse_golden`) | the AMT column's turns (from 0 a slow detent 0.10; 5.90 -> 6.00 -> 7.00 and back; a quick one from 0 6.00, from 6 12.00, from 12 down 5.70; the clamps), each slot's own flag (MFINE0 bits 0..6, MFINE1 bit 0) and its AMT; the flags through the blob (version 5) and back; a whole slot clears only its flag; a sound without a fine amount packs as version 4 and reads back as it is; the pitch at a full source (VEL 127 -> PITCH, OSC 1's increment): 0.10 1.9 ct .. 63 1181 ct, within 1 ct (the render's 1/256 st), rising; AMP closed by 0.5 / 5.9 / 6 (the level 1 - a / 64); every destination from 8 tenths slots at a blob's -6.4 / +6.3 (no overflow, the voices end). The whole amounts bit for bit: a render hash of every preset and 64 random patches with 8 random whole slots (render2's mid and side) = 5e1e8a7's (0.22-beta4) |
| `tests/cr_c1_thread_test.c` (3y177) | six pairs with the VA on the chord part: the job inline = on a thread = the unsplit render = every chord voice on core 1 = none, every sample (mid and side); each core rendered chord voices; ThreadSanitizer: no report |
| `tools/emu/scripts/cr_va_eight.txt` (`test_cr.sh`, 3y177) | MORPH PAD, eight MIDI notes, PUNCH BASS under them, a chord change: eight voices and the bass on two cores; inline = `EMU_C1=thread` bit for bit; core 1's average job at least half core 0's; `EMU_C1=nostart` the chord seven under the bass; `EMU_C1=hang` one core's WAV, Dual Core Off |
| `tools/emu/scripts/cr_va_mod_fine.txt` (`test_cr.sh`) | LUSH PAD's MOD 2 (LFO2 -> PITCH 3): KNOB 3 slow detents 2.90 .. 2.60, a reversal's first two a tenth, quick ones 9 and 15, a slow one above 6 a whole (14), GLO held whole (13); LFO held + KNOB 2 on FILT: `mod: LFO1 -> RES +0.1 slot 3` |
| `tools/emu/scripts/cr_va_sync_list.txt` (`test_cr.sh`) | LUSH PAD in the editor: LFO 1 SYNC on (RATE 50 -> 1/2), the RATE list down and up one item a detent slow and quick, GLO held the straight ones (2BAR 3BAR 4BAR, 3BAR); FENV 9.99 9.98, GLO 10.00 |
| `tests/cr_trans_test.c` (`run_cr_tests.sh`) | TRANSPOSE through `cr_out.c`'s stream callbacks: +12 / -5 / clamps at 0 and 127, MIDI out as played, a change while held keeps the held notes and their note-offs end them, the parts' own values, panic, a re-route while held |
| `tests/regress.c` | golden renders + health + CPU of the 23 presets (`preset/VA/*`, `cpu/VA/*`); the 20 version-1 renders unchanged |
| `tools/emu/scripts/va_chord.txt` (`test_cr.sh`) | LUSH PAD from the bank, a held chord, a chord change: sound, screenshots, silence after the tails |
| `tools/emu/test_persist.sh` (`va_persist_set.txt` / `va_persist_check.txt`) | a VA sound edited on a deep page, saved to U01, the emulator restarted on the same flash file, U01 loaded: the same patch CRC |
| `tools/emu/perf.sh (f)` | 6-note VA chord + VA bass: CPU, clicks |
| `tests/va_levels.c` | the limiter table and the CPU above (a tool, not pass / fail) |

Clicks (`tools/emu/wavclicks.py`): every VA preset with a held chord and two chord changes, and the basses, shows no
jump and no hole. The only clicks are the attacks from silence of the sounds with ATK 0..10 (POLY KEYS, PWM KEYS, SOFT
LEAD, HOLLOW, PUNCH BASS, SYNC BASS) and CLAV's new chords after its own decay (the same thing). These are the
"attack from silence" of perf.sh (a). Version 2: perf (f) and its MORPH PAD / WIDE STRINGS variants show only PUNCH
BASS's attacks (1.14 s; on MORPH PAD also its retrigger at the chord change, 4.14 s, at the x12 threshold: the chord
alone shows 0 clicks).
