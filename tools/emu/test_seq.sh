#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Headless acceptance of the step sequencer (CR_SEQ, docs/SEQUENCER.md) on its emulator, build/host/emu_seq:
#   sh tools/emu/test_seq.sh       builds it (EMU_SEQ=1 tools/emu/build.sh) when a source is newer, runs
#                                  tools/emu/scripts/seq_*.txt and reads their dumps' "seq:" / "seqTn:" lines
#                                  and the patterns across a relaunch (seq_persist_set / _check on one flash file)
# Screenshots: build/emu/test/seq_*.ppm (and the logs).
set -u
export LC_ALL=C                     # (the logs carry the firmware's raw glyph bytes: see test_cr.sh)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
EMU=build/host/emu_seq
OUT=build/emu/test
S=tools/emu/scripts
fail=0
ok()  { echo "  ok    $*"; }
bad() { echo "  FAIL  $*"; fail=1; }

if [ ! -x "$EMU" ] || [ -n "$(find tools/emu firmware/src tests/hostsim.c -newer "$EMU" -name '*.[ch]' 2>/dev/null | head -1)" ]; then
    EMU_SEQ=1 sh tools/emu/build.sh || { echo "build failed"; exit 1; }
fi
mkdir -p "$OUT"
rm -f "$OUT"/seq_*

run() {   # run NAME: tools/emu/scripts/NAME.txt to its end, the log in $OUT/NAME.log
    "$EMU" --headless --script "$S/$1.txt" >"$OUT/$1.log" 2>&1
    st=$?
    if [ $st -eq 0 ]; then ok "$1: exit 0"; else bad "$1: exit $st (see $OUT/$1.log)"; fi
}
Q()  { grep '^  seq:' "$OUT/$1.log" | sed -n "$2p"; }                 # Q NAME N: the Nth dump's seq line
T()  { grep "^  seqT$3:" "$OUT/$1.log" | sed -n "$2p" | awk '{print $NF}'; }   # T NAME N TRACK: its steps
f()  { echo "$1" | sed -n "s/.* $2 \([0-9A-F/-]*\) .*/\1/p"; }        # f LINE FIELD: a field's value

# ---- the GRID: steps tapped, a held step played into and set, T4's lanes, PLAY, the PATTERN menu
run seq_grid
[ "$(T seq_grid 1 1)" = "x...x..........." ] && ok "F3 and C4 tapped in the GRID: steps 1 and 5 on T1" \
    || bad "steps tapped: $(T seq_grid 1 1)"
[ "$(T seq_grid 2 1)" = "xx..x..........." ] && ok "G3 held, Dm played into it: step 2 holds it" \
    || bad "a held step played into: $(T seq_grid 2 1)"
[ "$(T seq_grid 3 1)" = "xx..x..........." ] && ok "F3 held, KNOB 3 turned, let go: not a tap (still 3 steps)" \
    || bad "a held step set: $(T seq_grid 3 1)"
[ "$(T seq_grid 4 1)" = "xx.............." ] && ok "C4 tapped again: step 5 empties" || bad "a step emptied: $(T seq_grid 4 1)"
a=$(Q seq_grid 5)
[ "$(f "$a" sel)" = 4 ] && [ "$(f "$a" lane)" = 1 ] && [ "$(T seq_grid 5 4)" = "1.2............." ] &&
    ok "T4: F3 = KICK on step 1; LANE: SNARE, A3 = SNARE on step 3" || bad "T4's lanes: $(T seq_grid 5 4) / $a"
a=$(Q seq_grid 6)
[ "$(f "$a" state)" = 2 ] && [ "$(f "$a" bar)" = 1 ] && ok "PLAY: playing (bar 1 beat $(f "$a" beat) after 1.5 s)" \
    || bad "PLAY: $a"
a=$(Q seq_grid 7)
[ "$(f "$a" pattern)" = 2 ] && [ "$(f "$a" used)" = 0001 ] && [ "$(f "$a" dirty)" = 0 ] &&
    [ "$(T seq_grid 7 1)" = "................" ] && grep -q "^seq: save pattern 1 " "$OUT/seq_grid.log" &&
    ok "PATTERN menu, G3: pattern 2 opens empty; pattern 1 saved first (used 0001)" || bad "pattern 2: $a"
a=$(Q seq_grid 8)
[ "$(f "$a" pattern)" = 1 ] && [ "$(T seq_grid 8 1)" = "xx.............." ] && [ "$(T seq_grid 8 4)" = "1.2............." ] &&
    ok "F3: pattern 1 again, read back from flash (T1 and T4 as saved)" || bad "pattern 1 back: $a"
a=$(Q seq_grid 9)
[ "$(f "$a" grid)" = 0 ] && [ "$(f "$a" pattern)" = 1 ] && ok "HOME (the PATTERN menu open): the menu and the GRID close" || bad "HOME: $a"
for c in a c e f g; do
    [ -s "$OUT/seq_grid_$c.ppm" ] || bad "screenshot seq_grid_$c.ppm missing"
done

# ---- the beat keys: GLO + SEQ is the drum machine (0.47-seq.10: the click is the PATTERN menu's), SEQ held keeps the
# drum pages, the Beat page's OCT+ fills T4
run seq_beat
L=$OUT/seq_beat.log
[ "$(grep -c '^metro: on (drums)$' "$L")" = 1 ] && [ "$(grep -c '^metro: off (drums)$' "$L")" = 1 ] && ! grep -q '^metro: on$' "$L" &&
    ok "GLO + SEQ after power-on: the drum machine on, then off (no click)" || bad "GLO + SEQ: $(grep '^metro:' "$L" | head -3)"
! grep -q '^metro: algorithm preset' "$L" && grep -q '^seq: T4 filled from the map' "$L" &&
    ok "SEQ held: ALGORITHM picks nothing; the Beat page's OCT+ fills T4" || bad "the drums' layer: $(grep -E '^(metro|seq):' "$L" | head -5)"
a=$(T seq_beat 1 4)
echo "$a" | grep -q '[^.]' && [ ${#a} = 32 ] && ! T seq_beat 2 5 | grep -q '[^.]' &&
    ok "the fill, straight after power-on: T4 holds the map's beat ($a); REC held takes it back" ||
    bad "the fill and its undo (the kit and map not in RAM at power-on?): $a / $(T seq_beat 2 4)"

# ---- the drum machine: SEQ held is its layer alone (0.47-seq.10: no Metronome there), PRESETS starts its beat: heard
# with T4 empty, nothing playing; a Mix page's send turned switches FX on
"$EMU" --headless --script "$S/seq_drums.txt" --wav "$OUT/seq_drums.wav" >"$OUT/seq_drums.log" 2>&1 || bad "seq_drums: exit status"
L=$OUT/seq_drums.log
pk=$(python3 -I -c '
import sys, wave, array
w = wave.open(sys.argv[1]); a = array.array("h", w.readframes(w.getnframes())); r = w.getframerate() * w.getnchannels()
print(max((abs(x) for x in a[int(r * 1.0):int(r * 2.6)]), default=0))' "$OUT/seq_drums.wav" 2>/dev/null || echo 0)
grep -q '^metro: on (drums)$' "$L" && [ "$(T seq_drums 1 4)" = "................" ] &&
    [ "$(f "$(Q seq_drums 1)" state)" = 0 ] && [ "${pk:-0}" -gt 1000 ] &&
    ok "SEQ held, PRESETS on: the drum machine plays by itself, T4 empty (peak $pk)" ||
    bad "the drum machine: peak ${pk:-?}, $(grep '^metro:' "$L" | tr '\n' '/')"
! grep -q 'metro: algorithm preset\|^metro: on$' "$L" && [ "$(grep -c '^metro: on (drums)$' "$L")" = 2 ] &&
    ok "ALGORITHM picks nothing in the layer (no Metronome): PRESETS starts the drums again" ||
    bad "the layer's ALGORITHM: $(grep '^metro:' "$L" | tr '\n' '/')"
grep -q '^fx: off$' "$L" && grep -q '^metro: mix drum 0 chorus 0 delay 0 reverb [1-9]' "$L" &&
    grep -q 'session fx: on 1 ' "$L" && [ "$(grep 'session fx: on' "$L" | sed -n 2p | cut -c1-20)" = "  session fx: on 1 s" ] &&
    ok "FX off, Kick Mix's Reverb turned: the send up and FX on again" ||
    bad "a drum's send with FX off: $(grep '^fx:\|^metro: mix' "$L" | tr '\n' '/') $(grep 'session fx: on' "$L" | cut -c1-30 | tr '\n' '/')"
[ -s "$OUT/seq_drums.ppm" ] || bad "screenshot seq_drums.ppm missing"

# ---- REC takes the drum machine's beat into T4 (0.47-seq.10): a live take on T1 leaves T4 empty; on T4 it holds the
# machine's hits
"$EMU" --headless --script "$S/seq_beatrec.txt" >"$OUT/seq_beatrec.log" 2>&1 || bad "seq_beatrec: exit status"
a=$(T seq_beatrec 1 4); b=$(T seq_beatrec 2 4)
[ "$a" = "................" ] && echo "$b" | grep -q '[^.]' &&
    ok "the drum machine playing: REC on T1 leaves T4 empty; REC on T4 writes its hits ($b)" ||
    bad "the beat recorded: T1's take $a, T4's $b"

# ---- the PATTERN menu's pages: the track's (Mute), Pattern (Swing), Metronome (Beat: Off / Click / Drums, Meter)
run seq_menu
L=$OUT/seq_menu.log
[ "$(grep "^  seqT1:" "$L" | sed -n 1p | awk '{print $7}')" = 1 ] && grep -q '^seq: track 1 muted$' "$L" &&
    ok "PATTERN menu, the track's page: KNOB 4 mutes T1" || bad "the menu's Mute: $(grep '^  seqT1:' "$L" | head -1)"
[ "$(f "$(Q seq_menu 2)" swing)" = 55 ] && ok "Pattern page: KNOB 1 +5, swing 55 %" || bad "the menu's Swing: $(Q seq_menu 2)"
[ "$(grep '^seq: beat ' "$L" | tr '\n' '/')" = "seq: beat click/seq: beat drums/seq: beat click/seq: beat off/" ] &&
    [ "$(f "$(Q seq_menu 3)" metro)" = 0 ] &&
    ok "Metronome page: KNOB 1 steps Off, Click, Drums and back" || bad "the menu's Beat: $(grep '^seq: beat ' "$L" | tr '\n' '/')"
for p in track pattern metro; do [ -s "$OUT/seq_menu_$p.ppm" ] || bad "screenshot seq_menu_$p.ppm missing"; done

# ---- each track its own swing (0.46-seq.7): the track's page KNOB 3, the Pattern page's Swing all
run seq_swing
SW() { grep "^  seqT$3:" "$OUT/$1.log" | sed -n "$2p" | sed -n 's/.* swing \([0-9]*\) .*/\1/p'; }   # SW NAME N TRACK
CV() { grep '^  screen reads:' "$OUT/$1.log" | sed -n "$2p" | sed -n "s/.* 0\.$3:[^=]*=\([^ ]*\).*/\1/p"; }   # CV NAME N CELL
[ "$(SW seq_swing 1 1)/$(SW seq_swing 1 2)/$(SW seq_swing 1 3)/$(SW seq_swing 1 4)" = "55/50/50/50" ] &&
    [ "$(CV seq_swing 1 2)" = "55%" ] && ok "the track's page, KNOB 3 +5: T1's swing 55 %, the other tracks 50" ||
    bad "a track's swing: $(SW seq_swing 1 1)/$(SW seq_swing 1 2)/$(SW seq_swing 1 3)/$(SW seq_swing 1 4) cell $(CV seq_swing 1 2)"
[ "$(CV seq_swing 2 0)" = mixed ] && [ "$(f "$(Q seq_swing 3)" swing)" = 53 ] &&
    [ "$(SW seq_swing 3 1)/$(SW seq_swing 3 2)/$(SW seq_swing 3 3)/$(SW seq_swing 3 4)" = "53/53/53/53" ] &&
    [ "$(CV seq_swing 3 0)" = "53%" ] && ok "the Pattern page's Swing all: mixed, then KNOB 1 +3 sets every track to 53 %" ||
    bad "Swing all: $(CV seq_swing 2 0) then $(SW seq_swing 3 1)/$(SW seq_swing 3 2)/$(SW seq_swing 3 3)/$(SW seq_swing 3 4)"

# ---- the PATTERN menu's copy (GLO + a white key; OCT+ over a pattern that holds steps) and the clear (GLO + REC held)
run seq_copy
L=$OUT/seq_copy.log
a=$(Q seq_copy 2)
[ "$(f "$a" pattern)" = 1 ] && [ "$(f "$a" used)" = 0002 ] && grep -q "^seq: pattern 1 copied to 2$" "$L" &&
    grep -q "^seq: save pattern 2 " "$L" && ok "GLO + G3: pattern 1 copied into the empty pattern 2 and saved; pattern 1 still open" ||
    bad "the copy into an empty pattern: $a"
[ "$(f "$(Q seq_copy 3)" pattern)" = 2 ] && [ "$(T seq_copy 3 1)" = "x...x..........." ] &&
    ok "G3: pattern 2 opens as copied" || bad "pattern 2 after the copy: $(T seq_copy 3 1)"
[ "$(sed -n '/^seq: copy into pattern 1: OCT+ to confirm$/,$p' "$L" | grep -c '^seq: pattern 2 copied to 1$')" = 1 ] &&
    [ "$(grep -c '^seq: pattern 2 copied to 1$' "$L")" = 1 ] &&
    [ -z "$(sed -n '/^seq: copy into pattern 1: OCT+ to confirm$/,/^  seq:/p' "$L" | grep '^seq: pattern 2 copied')" ] &&
    ok "GLO + F3 over pattern 1 (it holds steps): asked first, copied only at OCT+" || bad "the copy over a pattern: $(grep '^seq: \(copy\|pattern\)' "$L" | tr '\n' '/')"
[ "$(f "$(Q seq_copy 6)" pattern)" = 1 ] && [ "$(T seq_copy 6 1)" = "x...xx.........." ] &&
    ok "F3: pattern 1 opens as pattern 2 was copied over it" || bad "pattern 1 after the copy over it: $(T seq_copy 6 1)"
[ "$(T seq_copy 7 1)" = "................" ] && grep -q "^seq: pattern 1 cleared$" "$L" &&
    [ "$(T seq_copy 8 1)" = "x...xx.........." ] && [ "$(T seq_copy 9 1)" = "x...xx.........." ] &&
    [ "$(grep -c '^seq: pattern 1 cleared$' "$L")" = 1 ] &&
    ok "GLO + REC held 1.2 s: pattern 1 cleared; REC held: back; held 0.3 s: nothing cleared" ||
    bad "the clear: $(T seq_copy 7 1) / $(T seq_copy 8 1) / $(T seq_copy 9 1)"
a=$(Q seq_copy 10)
[ "$(f "$a" state)" = 2 ] && [ "$(f "$a" used)" = 0007 ] && grep -q "^seq: pattern 1 copied to 3$" "$L" &&
    [ -z "$(sed -n '/^seq: pattern 1 copied to 3$/,/^seq: stop$/p' "$L" | grep '^seq: save pattern 3')" ] &&
    grep -q "^seq: save pattern 3 " "$L" && [ "$(f "$(Q seq_copy 11)" state)" = 0 ] &&
    ok "a copy while playing: kept, written at the stop" || bad "the copy while playing: $a"
[ -s "$OUT/seq_copy_ask.ppm" ] || bad "screenshot seq_copy_ask.ppm missing"

# ---- T2's own sound (0.46-seq.4): its part, 2, takes PRESETS while T2 is selected and plays T2's steps; T1's on part 0
rm -f "$OUT/seq_t2.flash"
"$EMU" --headless --flash "$OUT/seq_t2.flash" --script "$S/seq_t2.txt" >"$OUT/seq_t2.log" 2>&1 && ok "seq_t2: exit 0" ||
    bad "seq_t2: exit status (see $OUT/seq_t2.log)"
P() { grep "^  part $3:" "$OUT/$1.log" | sed -n "$2p"; }             # P NAME N PART: the Nth dump's part line
v() { echo "$1" | sed -n 's/.*voices \([0-9]*\),.*/\1/p'; }         # v LINE: its voices
case "$(P seq_t2 1 0)/$(P seq_t2 1 2)" in
*"TINE EP, "*/*"FM BASS, "*) grep -q "^sound: chord part 2 TINE EP$" "$OUT/seq_t2.log" &&
    ok "T2 selected: PRESETS +2 moves its part 2 (TINE EP -> FM BASS), T1's part 0 stays TINE EP" ||
    bad "T2's part not shown: $(grep '^sound: chord' "$OUT/seq_t2.log" | head -1)" ;;
*) bad "T2's sound: $(P seq_t2 1 0) / $(P seq_t2 1 2)" ;;
esac
[ "$(v "$(P seq_t2 2 2)")" -gt 0 ] 2>/dev/null && [ "$(v "$(P seq_t2 2 0)")" = 0 ] &&
    [ "$(v "$(P seq_t2 3 0)")" -gt 0 ] 2>/dev/null && [ "$(v "$(P seq_t2 3 2)")" = 0 ] &&
    ok "PLAY: T2's step 1 on part 2 alone ($(v "$(P seq_t2 2 2)") voices), T1's step 2 on part 0 ($(v "$(P seq_t2 3 0)"))" ||
    bad "the parts while playing: $(P seq_t2 2 0) / $(P seq_t2 2 2) / $(P seq_t2 3 0) / $(P seq_t2 3 2)"
case "$(P seq_t2 4 0)/$(P seq_t2 4 2)" in
*"TINE EP, "*/*"BRASS, "*) ok "T2 again, PRESETS +1: its part from where it was left (FM BASS -> BRASS), part 0 kept" ;;
*) bad "T2's sound kept: $(P seq_t2 4 0) / $(P seq_t2 4 2)" ;;
esac
"$EMU" --headless --flash "$OUT/seq_t2.flash" --script "$S/seq_t2_check.txt" >"$OUT/seq_t2_check.log" 2>&1 ||
    bad "seq_t2_check: exit status"
case "$(P seq_t2_check 1 0)/$(P seq_t2_check 1 2)" in
*"TINE EP, "*/*"BRASS, "*) ok "relaunched: T1's sound on part 0 (TINE EP), T2's on part 2 (BRASS), from the session" ;;
*) bad "T2's sound across a relaunch: $(P seq_t2_check 1 0) / $(P seq_t2_check 1 2)" ;;
esac
p2=$(P seq_t2_check 2 2)
case "$p2" in
*"BRASS, "*|*"TINE EP, "*) bad "T2's place after a relaunch: PRESETS +1 gave $p2" ;;
*"FM6 / "*) ok "T2 selected after the relaunch, PRESETS +1: one place past BRASS (${p2#*/ })" ;;
*) bad "T2's place after a relaunch: $p2" ;;
esac

# ---- T3 takes the chords' bass (0.46-seq.5): Bass on, a chord played into T1's held step puts its bass in T3 (T1's
# line, flags 2); T3 selected, a key plays the bass alone (Bass off too), PRESETS moves the bass sound; T3 holding the
# line (muted), T1 plays its chord without bass, Bass on
run seq_bass
FL() { grep "^  seqT$3:" "$OUT/$1.log" | sed -n "$2p" | sed -n 's/.* flags \([0-9]*\) .*/\1/p'; }   # FL NAME N TRACK
BS() { grep '^  cr: key' "$OUT/$1.log" | sed -n "$2p" | sed -n 's/.* bass \([0-9]\) .*/\1/p'; }   # BS NAME N: Bass
[ "$(T seq_bass 1 1)" = "x..............." ] && [ "$(T seq_bass 1 3)" = "x..............." ] && [ "$(FL seq_bass 1 3)" = 2 ] &&
    ok "Bass on, Dm played into T1's step 1: T3's step 1 takes its bass, T1's line (flags 2)" ||
    bad "the chord's bass into T3: T1 $(T seq_bass 1 1) T3 $(T seq_bass 1 3) flags $(FL seq_bass 1 3)"
[ "$(BS seq_bass 2)" = 0 ] && [ "$(v "$(P seq_bass 2 1)")" -gt 0 ] 2>/dev/null && [ "$(v "$(P seq_bass 2 0)")" = 0 ] &&
    ok "T3 selected, Bass off: C4 plays the bass alone (part 1, $(v "$(P seq_bass 2 1)") voice), part 0 silent" ||
    bad "T3's keys: bass $(BS seq_bass 2) / $(P seq_bass 2 0) / $(P seq_bass 2 1)"
case "$(P seq_bass 3 0)/$(P seq_bass 3 1)" in
*"TINE EP, "*/*"PUNCH BASS, "*) ok "T3 selected, PRESETS +1: the bass sound one on (DEEP SUB -> PUNCH BASS), part 0 kept" ;;
*) bad "T3's PRESETS: $(P seq_bass 3 0) / $(P seq_bass 3 1)" ;;
esac
[ "$(BS seq_bass 4)" = 1 ] && [ "$(v "$(P seq_bass 4 0)")" -gt 0 ] 2>/dev/null && [ "$(v "$(P seq_bass 4 1)")" = 0 ] &&
    [ "$(FL seq_bass 4 3)" = 3 ] && ok "T3 holding the line (muted), Bass on: T1's step plays Dm without bass" ||
    bad "T1 without its bass: bass $(BS seq_bass 4) / $(P seq_bass 4 0) / $(P seq_bass 4 1) / T3 flags $(FL seq_bass 4 3)"
# ---- the GRID's pages on a short track: SELECT turns them (not the tempo), a page after the end shows empty, a tap there
# brings the end to it
run seq_pages
SR() { grep '^  screen reads:' "$OUT/$1.log" | sed -n "$2p" | sed -n "s/.*value '\([^']*\)'.*/\1/p"; }   # SR NAME N: value
BPM() { grep '^  cr: key' "$OUT/$1.log" | sed -n "$2p" | sed -n 's/.* bpm \([0-9]*\) .*/\1/p'; }
[ "$(SR seq_pages 1)" = "page 1/1" ] && [ "$(f "$(Q seq_pages 2)" page)" = 2 ] &&
    case "$(SR seq_pages 2)" in "page 2 "*"past the end") true ;; *) false ;; esac &&
    [ "$(T seq_pages 2 1)" = "x.x............." ] &&
    ok "a 16-step track, P2: page 2 shown past the end (empty), the track kept at 16 steps" ||
    bad "P2 on a short track: $(SR seq_pages 1) / $(SR seq_pages 2) / page $(f "$(Q seq_pages 2)" page) / $(T seq_pages 2 1)"
[ "$(f "$(Q seq_pages 3)" page)" = 3 ] && [ "$(BPM seq_pages 3)" = 120 ] && [ "$(f "$(Q seq_pages 4)" page)" = 1 ] &&
    [ "$(SR seq_pages 4)" = "page 1/1" ] && ok "SELECT in the GRID turns the page (3, then 1), the tempo kept at 120" ||
    bad "SELECT in the GRID: page $(f "$(Q seq_pages 3)" page) bpm $(BPM seq_pages 3), then page $(f "$(Q seq_pages 4)" page)"
[ "$(T seq_pages 5 1)" = "x.x................x............" ] && [ "$(SR seq_pages 5)" = "page 2/2" ] &&
    ok "a tap on page 2 past the end: the track to 32 steps, step 20 on" ||
    bad "a tap past the end: $(T seq_pages 5 1) / $(SR seq_pages 5)"
run seq_bass_prog
[ "$(T seq_bass_prog 1 3)" = "x..............." ] && [ "$(v "$(P seq_bass_prog 1 1)")" -gt 0 ] 2>/dev/null &&
    [ "$(v "$(P seq_bass_prog 1 0)")" = 0 ] && [ "$(T seq_bass_prog 2 3)" = "xx.............." ] &&
    ok "T3 selected, the Prog keyboard, live: C4 and D4 play the bass alone, T3's steps 1 and 2 take their bass" ||
    bad "T3 with Prog: T3 $(T seq_bass_prog 1 3) then $(T seq_bass_prog 2 3), parts $(P seq_bass_prog 1 0) / $(P seq_bass_prog 1 1)"

# ---- T3 keeps its line (0.46-seq.8, "T3 protégée"): T1 then T2 recorded over it with Bass on, the Prog keyboard
run seq_bass_keep
ST() { grep "^  seqS$3:" "$OUT/$1.log" | sed -n "$2p" | sed 's/^  seqS[0-9]: *//'; }   # ST NAME N TRACK: its held steps
[ "$(ST seq_bass_keep 1 3)" = "1=36/00/100/1 2=45/00/100/1" ] && [ "$(ST seq_bass_keep 2 3)" = "$(ST seq_bass_keep 1 3)" ] &&
    [ "$(T seq_bass_keep 2 1)" = "xx.............." ] && ok "T3 played by hand (C2, A2), then T1 recorded with Bass on: T1's steps, T3's line kept" ||
    bad "T3 under T1: $(ST seq_bass_keep 1 3) then $(ST seq_bass_keep 2 3), T1 $(T seq_bass_keep 2 1)"
[ "$(v "$(P seq_bass_keep 3 1)")" = 0 ] && [ "$(v "$(P seq_bass_keep 3 2)")" -gt 0 ] 2>/dev/null &&
    ok "T2 selected, T3 holding its own line: G4 plays T2's chord (part 2) without its bass (part 1 silent)" ||
    bad "T2's key over T3's line: parts $(P seq_bass_keep 3 1) / $(P seq_bass_keep 3 2)"
[ "$(T seq_bass_keep 4 2)" = "xx.............." ] && [ "$(ST seq_bass_keep 4 3)" = "$(ST seq_bass_keep 1 3)" ] &&
    [ "$(grep '^  seqT3:' "$OUT/seq_bass_keep.log" | sed -n 4p | awk '{print $7}')" = 0 ] &&
    ok "then T2 recorded with Bass on: T2's steps 1 and 2, T3 still its own line (flags 0)" ||
    bad "T3 under T2: $(ST seq_bass_keep 4 3), T2 $(T seq_bass_keep 4 2)"

# ---- T4 sounds from power-on: the kit in RAM before any beat setting is touched (the WAV's peak after the hits)
"$EMU" --headless --script "$S/seq_kick.txt" --wav "$OUT/seq_kick.wav" >"$OUT/seq_kick.log" 2>&1 || bad "seq_kick: exit status"
pk=$(python3 -I -c '
import sys, wave, array
w = wave.open(sys.argv[1]); n = w.getnframes(); a = array.array("h", w.readframes(n))
r = w.getframerate() * w.getnchannels(); a = a[int(r * 0.8):]
print(max((abs(x) for x in a), default=0))' "$OUT/seq_kick.wav" 2>/dev/null || echo 0)
[ "${pk:-0}" -gt 1000 ] && ok "T4 from power-on: C4 / D4 play the kick and snare (peak $pk)" || bad "T4 silent at power-on (peak ${pk:-?})"

# ---- T1's chords from the sequencer: silent before PLAY (a tap in the GRID does not sound), heard after it
"$EMU" --headless --script "$S/seq_play.txt" --wav "$OUT/seq_play.wav" >"$OUT/seq_play.log" 2>&1 || bad "seq_play: exit status"
pp=$(python3 -I -c '
import sys, wave, array
w = wave.open(sys.argv[1]); a = array.array("h", w.readframes(w.getnframes())); r = w.getframerate() * w.getnchannels()
pk = lambda s, e: max((abs(x) for x in a[int(r * s):int(r * e)]), default=0)
print(pk(0.2, 0.9), pk(1.0, 2.0))' "$OUT/seq_play.wav" 2>/dev/null || echo "? ?")
set -- $pp
[ "${1:-1}" -lt 300 ] 2>/dev/null && [ "${2:-0}" -gt 1000 ] 2>/dev/null &&
    ok "T1 from the sequencer: silent while steps are tapped (peak $1), C major heard after PLAY (peak $2)" ||
    bad "T1 from the sequencer: peaks before / after PLAY: $pp"

# ---- the patterns across a relaunch (the file-backed flash, as tools/emu/test_persist.sh): run 1 sets patterns 1 and 2
# and opens 3 (each saved as it is left), quits without the global SAVE; run 2 on the same file reads them back
FLASH=$OUT/seq_flash.bin
rm -f "$FLASH"
"$EMU" --headless --flash "$FLASH" --script "$S/seq_persist_set.txt" >"$OUT/seq_persist_1.log" 2>&1 || bad "seq_persist_set: exit status"
"$EMU" --headless --flash "$FLASH" --script "$S/seq_persist_check.txt" >"$OUT/seq_persist_2.log" 2>&1 || bad "seq_persist_check: exit status"
a=$(Q seq_persist_1 3)
[ "$(f "$a" pattern)" = 3 ] && [ "$(f "$a" used)" = 0003 ] && grep -q "^seq: save pattern 1 " "$OUT/seq_persist_1.log" &&
    grep -q "^seq: save pattern 2 " "$OUT/seq_persist_1.log" && ok "run 1: patterns 1 and 2 saved as they were left (used 0003)"     || bad "run 1: $a"
a=$(grep '^  settings:' "$OUT/seq_persist_1.log" | sed -n 4p)
[ -n "$a" ] && echo "$a" | grep -q ' slot 2 pending 0 ' &&
    ok "run 1: 6 s of quiet on pattern 3: its number written with the automatic settings (slot 2, nothing pending)" || bad "run 1 the open pattern's number: $a"
a=$(Q seq_persist_2 1)
b=$(Q seq_persist_2 2)
[ "$(f "$a" used)" = 0003 ] && [ "$(f "$a" pattern)" = 3 ] && [ "$(T seq_persist_2 1 1)" = "................" ] &&
    [ "$(f "$b" pattern)" = 1 ] && [ "$(T seq_persist_2 2 1)" = "x...x..........." ] && [ "$(T seq_persist_2 2 4)" = "1..............." ] &&
    ok "run 2: at power-on patterns 1 and 2 used, pattern 3 open (the one left open); F3: pattern 1 as saved" ||
    bad "run 2 at power-on: $a / then $b / $(T seq_persist_2 2 1) / $(T seq_persist_2 2 4)"
a=$(Q seq_persist_2 3)
[ "$(f "$a" pattern)" = 2 ] && [ "$(T seq_persist_2 3 4)" = "..1............." ] && [ "$(T seq_persist_2 3 1)" = "................" ] &&
    ok "run 2: pattern 2 read from flash (T4 KICK on step 3)" || bad "run 2 pattern 2: $a / $(T seq_persist_2 3 4)"

# ---- the open pattern saved by itself (0.46-seq.9, "Auto à l'arrêt"): run 1 changes pattern 1, leaves it for 2, records
# on 2 and stops, then 8 s of quiet; never SAVE held. Run 2 on the same file: pattern 2 open as it was left
FLASH=$OUT/seq_auto_flash.bin
rm -f "$FLASH"
"$EMU" --headless --flash "$FLASH" --script "$S/seq_auto_set.txt" >"$OUT/seq_auto_1.log" 2>&1 || bad "seq_auto_set: exit status"
"$EMU" --headless --flash "$FLASH" --script "$S/seq_auto_check.txt" >"$OUT/seq_auto_2.log" 2>&1 || bad "seq_auto_check: exit status"
L=$OUT/seq_auto_1.log
[ "$(f "$(Q seq_auto_1 1)" dirty)" = 1 ] && [ "$(f "$(Q seq_auto_1 2)" dirty)" = 1 ] &&
    [ "$(grep -c '^seq: save pattern 2 ' "$L")" = 1 ] && [ "$(sed -n '/^seq: save pattern 2 /,$p' "$L" | grep -c '^  seq: ')" = 1 ] &&
    ok "run 1: nothing written while the input is recent or the notes sound; pattern 2 written once, in the quiet after the stop" ||
    bad "run 1 timing: $(grep -E '^seq: save|^  seq: ' "$L" | cut -c1-60 | tr '\n' '/')"
a=$(Q seq_auto_1 3)
[ "$(f "$a" dirty)" = 0 ] && [ "$(f "$a" used)" = 0003 ] && grep -q '^seq: pattern 2 saved by itself$' "$L" &&
    ok "run 1: 8 s of quiet after the stop: pattern 2 saved by itself (used 0003, no SAVE held)" || bad "run 1 after the quiet: $a"
a=$(Q seq_auto_2 1)
[ "$(f "$a" pattern)" = 2 ] && [ "$(f "$a" used)" = 0003 ] && [ "$(T seq_auto_2 1 1)" = "x..............." ] &&
    ok "run 2: at power-on pattern 2 open as it was left (its number saved by itself too), pattern 1 kept" ||
    bad "run 2 at power-on: $a / $(T seq_auto_2 1 1)"

# ---- the screen follows the selected track (0.47-seq.10): another track's chords never take it; T4 shows the kit
EMU_UI_LOG=0 "$EMU" --headless --script "$S/seq_show.txt" >"$OUT/seq_show.log" 2>&1 && ok "seq_show: exit 0" ||
    bad "seq_show: exit status (see $OUT/seq_show.log)"
C()  { grep '^  cr: voices' "$OUT/seq_show.log" | sed -n "$1p" | sed 's/.* chord \([A-G#b]*\) sounding \([01]\) .*/\1 \2/'; }
[ "$(C 1)" = "D 1" ] && ok "PLAY, T1 selected: T1's D shown" || bad "dump 1: $(C 1)"
[ "$(C 2)" = "D 0" ] && grep '^  cr: voices' "$OUT/seq_show.log" | sed -n 2p | grep -q '^  cr: voices 1 ' &&
    ok "T2's A sounding: the screen keeps T1's D (let go)" || bad "dump 2: $(C 2)"
[ "$(C 3)" = "A 1" ] && ok "T2 selected while its A sounds: A shown" || bad "dump 3: $(C 3)"
k=$(grep -c 'kit view 0 .* lights 2[0-9][0-9]/0/0/0/0' "$OUT/seq_show.log")
c=$(grep -c 'kit view 0 .* lights 0/0/2[0-9][0-9]/0/0' "$OUT/seq_show.log")
[ "$k" -gt 0 ] && [ "$c" -gt 0 ] && grep -q 'kit view 0 .* lights 0/0/0/0/0' "$OUT/seq_show.log" &&
    ok "T4 selected: the View is the kit, idle, the kick lit at C4 ($k frames), the clap at E4 ($c)" ||
    bad "T4's kit: kick $k frames, clap $c"

# ---- the external keyboard with the selected track, its bend and mod wheel (0.47-seq.11)
run seq_wheels
W() { grep '^  wheels:' "$OUT/seq_wheels.log" | sed -n "$1p" | sed 's/^  wheels: //'; }
V() { for p in 0 1 2; do grep "^  part $p:" "$OUT/seq_wheels.log" | sed -n "$1p" | sed 's/.*, voices \([0-9]*\),.*/\1/'; done | tr '\n' ' '; }
[ "$(V 1)" = "1 0 0 " ] && [ "$(W 1)" = "part 0 bend 512/0/0 mod 0/0/0" ] &&
    ok "T1: channel 1 plays part 0, bent 2 semitones" || bad "T1: voices $(V 1)/ $(W 1)"
a=$(for n in 2 3 4; do W $n | sed 's/.* bend \([-0-9]*\).*/\1/'; done | sort -u | wc -l | tr -d ' ')
[ "$a" -ge 2 ] && W 2 | grep -q 'mod 127/0/0$' && ok "T1 on FM TONE, the wheel up: a vibrato" || bad "vibrato: $(W 2) / $(W 3) / $(W 4)"
W 5 | grep -q '^part 2 bend 0/0/[-0-9]* mod 0/0/127$' && ok "T2 selected with a key down: the wheel goes with it, T1 at rest" || bad "T1 -> T2: $(W 5)"
[ "$(V 6)" = "0 0 1 " ] && [ "$(W 6)" = "part 2 bend 0/0/512 mod 0/0/0" ] &&
    ok "T2: channel 1 plays part 2, bent; no note left on T1" || bad "T2: voices $(V 6)/ $(W 6)"
[ "$(V 7)" = "0 1 0 " ] && [ "$(W 7)" = "part 1 bend 0/-512/0 mod 0/0/0" ] &&
    ok "T3: channel 1 plays the bass sound, bent down" || bad "T3: voices $(V 7)/ $(W 7)"
[ "$(V 8)" = "1 0 0 " ] && [ "$(W 8)" = "part 0 bend 0/0/0 mod 0/0/0" ] && ok "T1 again: part 0, straight" || bad "T1 again: voices $(V 8)/ $(W 8)"

echo
if [ $fail -eq 0 ]; then echo "test_seq: all checks passed"; else echo "test_seq: FAILED"; fi
exit $fail
