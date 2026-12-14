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

# ---- the GRID: steps tapped, a held step played into and set, T5's lanes, PLAY, the PATTERN menu
run seq_grid
[ "$(T seq_grid 1 1)" = "x...x..........." ] && ok "F3 and C4 tapped in the GRID: steps 1 and 5 on T1" \
    || bad "steps tapped: $(T seq_grid 1 1)"
[ "$(T seq_grid 2 1)" = "xx..x..........." ] && ok "G3 held, Dm played into it: step 2 holds it" \
    || bad "a held step played into: $(T seq_grid 2 1)"
[ "$(T seq_grid 3 1)" = "xx..x..........." ] && ok "F3 held, KNOB 3 turned, let go: not a tap (still 3 steps)" \
    || bad "a held step set: $(T seq_grid 3 1)"
[ "$(T seq_grid 4 1)" = "xx.............." ] && ok "C4 tapped again: step 5 empties" || bad "a step emptied: $(T seq_grid 4 1)"
a=$(Q seq_grid 5)
[ "$(f "$a" sel)" = 5 ] && [ "$(f "$a" lane)" = 1 ] && [ "$(T seq_grid 5 5)" = "1.2............." ] &&
    ok "T5: F3 = KICK on step 1; LANE: SNARE, A3 = SNARE on step 3" || bad "T5's lanes: $(T seq_grid 5 5) / $a"
a=$(Q seq_grid 6)
[ "$(f "$a" state)" = 2 ] && [ "$(f "$a" bar)" = 1 ] && ok "PLAY: playing (bar 1 beat $(f "$a" beat) after 1.5 s)" \
    || bad "PLAY: $a"
a=$(Q seq_grid 7)
[ "$(f "$a" pattern)" = 2 ] && [ "$(f "$a" used)" = 0001 ] && [ "$(f "$a" dirty)" = 0 ] &&
    [ "$(T seq_grid 7 1)" = "................" ] && grep -q "^seq: save pattern 1 " "$OUT/seq_grid.log" &&
    ok "PATTERN menu, G3: pattern 2 opens empty; pattern 1 saved first (used 0001)" || bad "pattern 2: $a"
a=$(Q seq_grid 8)
[ "$(f "$a" pattern)" = 1 ] && [ "$(T seq_grid 8 1)" = "xx.............." ] && [ "$(T seq_grid 8 5)" = "1.2............." ] &&
    ok "F3: pattern 1 again, read back from flash (T1 and T5 as saved)" || bad "pattern 1 back: $a"
a=$(Q seq_grid 9)
[ "$(f "$a" grid)" = 0 ] && [ "$(f "$a" pattern)" = 1 ] && ok "HOME (the PATTERN menu open): the menu and the GRID close" || bad "HOME: $a"
for c in a c e f g; do
    [ -s "$OUT/seq_grid_$c.ppm" ] || bad "screenshot seq_grid_$c.ppm missing"
done

# ---- the patterns across a relaunch (the file-backed flash, as tools/emu/test_persist.sh): run 1 sets patterns 1 and 2
# and opens 3 (each saved as it is left), quits without the global SAVE; run 2 on the same file reads them back
FLASH=$OUT/seq_flash.bin
rm -f "$FLASH"
"$EMU" --headless --flash "$FLASH" --script "$S/seq_persist_set.txt" >"$OUT/seq_persist_1.log" 2>&1 || bad "seq_persist_set: exit status"
"$EMU" --headless --flash "$FLASH" --script "$S/seq_persist_check.txt" >"$OUT/seq_persist_2.log" 2>&1 || bad "seq_persist_check: exit status"
a=$(Q seq_persist_1 3)
[ "$(f "$a" pattern)" = 3 ] && [ "$(f "$a" used)" = 0003 ] && grep -q "^seq: save pattern 1 " "$OUT/seq_persist_1.log" &&
    grep -q "^seq: save pattern 2 " "$OUT/seq_persist_1.log" && ok "run 1: patterns 1 and 2 saved as they were left (used 0003)"     || bad "run 1: $a"
a=$(Q seq_persist_2 1)
[ "$(f "$a" used)" = 0003 ] && [ "$(f "$a" pattern)" = 1 ] && [ "$(T seq_persist_2 1 1)" = "x...x..........." ] &&
    [ "$(T seq_persist_2 1 5)" = "1..............." ] && ok "run 2: at power-on patterns 1 and 2 used, pattern 1 open as saved"     || bad "run 2 at power-on: $a / $(T seq_persist_2 1 1) / $(T seq_persist_2 1 5)"
a=$(Q seq_persist_2 3)
[ "$(f "$a" pattern)" = 2 ] && [ "$(T seq_persist_2 3 5)" = "..1............." ] && [ "$(T seq_persist_2 3 1)" = "................" ] &&
    ok "run 2: pattern 2 read from flash (T5 KICK on step 3)" || bad "run 2 pattern 2: $a / $(T seq_persist_2 3 5)"

echo
if [ $fail -eq 0 ]; then echo "test_seq: all checks passed"; else echo "test_seq: FAILED"; fi
exit $fail
