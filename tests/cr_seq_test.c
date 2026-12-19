/* SPDX-License-Identifier: GPL-3.0-only
 * Host tests of the ChoralRoot step sequencer (firmware/src/cr_seq.c) on the real engine (cr_engine.c):
 *   cc -std=c99 -Wall -Wextra -Werror -pedantic -o build/host/cr_seq_test tests/cr_seq_test.c \
 *      firmware/src/cr_seq.c firmware/src/cr_engine.c
 * Time runs in 1 ms steps: cr_tick then cr_seq_tick, as cr_out.c's audio block does. One line per check. */
#include <stdio.h>
#include <string.h>
#include "../firmware/src/cr_seq.h"

static cr_t C;
static cr_seq_t S;
static uint32_t NOW;
static int passed, failed;
static uint8_t SND[CR_NREG][128];
static int dup_on, stray_off;
typedef struct { char k; uint8_t s, note, vel; uint32_t rt; } ev_t;
static ev_t LOG[40000];
static int nlog;
static uint32_t drum_ticks[64], ndrum;
static uint8_t drum_lanes[64], drum_acc[64];
static int clicks[3];

static void cb_on(void *ud, cr_stream_t s, uint8_t n, uint8_t v)
{
    (void)ud;
    if (SND[s][n]) dup_on++;
    SND[s][n] = 1;
    if (nlog < 40000) { LOG[nlog].k = '+'; LOG[nlog].s = (uint8_t)s; LOG[nlog].note = n; LOG[nlog].vel = v; LOG[nlog].rt = S.rt; nlog++; }
}
static void cb_off(void *ud, cr_stream_t s, uint8_t n)
{
    (void)ud;
    if (!SND[s][n]) stray_off++;
    SND[s][n] = 0;
    if (nlog < 40000) { LOG[nlog].k = '-'; LOG[nlog].s = (uint8_t)s; LOG[nlog].note = n; LOG[nlog].vel = 0; LOG[nlog].rt = S.rt; nlog++; }
}
static void cb_all(void *ud, cr_stream_t s) { (void)ud; memset(SND[s], 0, sizeof SND[s]); }
static void cb_gesture(void *ud, uint32_t gid, int16_t root, uint8_t q, uint8_t ext, uint8_t vel, int on)
{
    (void)ud;
#if CR_NLANE > 1
    cr_seq_gesture_b(&S, gid, root, q, ext, vel, on, C.gest_bass);   /* (cr_out.c's: the chord's bass for T3) */
#else
    cr_seq_gesture(&S, gid, root, q, ext, vel, on);
#endif
}
static const cr_out_t OUT = { cb_on, cb_off, cb_all, NULL, cb_gesture };
#if CR_NLANE > 1
static unsigned prog_src(unsigned p, unsigned i, uint8_t notes[CR_CHORD_MAX])   /* (a progression: key 0 C (48 52 55),
                                                                                * key 1 A minor (57 60 64)) */
{
    static const uint8_t K[2][3] = { { 48, 52, 55 }, { 57, 60, 64 } };
    if (p || i > 1u) return 0;
    memcpy(notes, K[i], 3);
    return 3;
}
#endif

static void ok(int c, const char *name)
{
    if (c) passed++; else failed++;
    printf("%s %s\n", c ? "ok  " : "FAIL", name);
}
static void step(uint32_t ms)
{
    while (ms--) {
        NOW++;
        cr_tick(&C, NOW);
        cr_seq_tick(&S, &C, NOW);
        if (S.dhit) {                                /* (the audio block takes the drums) */
            if (ndrum < 64) { drum_ticks[ndrum] = S.rt; drum_lanes[ndrum] = S.dhit; drum_acc[ndrum] = S.dacc; ndrum++; }
            S.dhit = S.dacc = 0;
        }
        if (S.click) { clicks[S.click]++; S.click = 0; }
    }
}
static void to_tick(uint32_t t) { while ((int32_t)(S.rt - t) < 0) step(1); }
static int sounding(void)
{
    int s, n, k = 0;
    for (s = 0; s < CR_NREG; s++) for (n = 0; n < 128; n++) k += SND[s][n];
    return k;
}
static void sixteenths(sq_pat_t *p)                /* every track a 16th a step (the checks below were written so;
                                                     * a new pattern's speeds are checked first) */
{
    uint32_t t;
    for (t = 0; t < SQ_TRACKS; t++) p->t[t].speed = SQ_SPEED_16;
}
static void reset(void)
{
    memset(SND, 0, sizeof SND);
    dup_on = stray_off = nlog = 0;
    ndrum = 0;
    memset(clicks, 0, sizeof clicks);
    NOW = 1000;
    cr_init(&C, &OUT);
    cr_seq_init(&S);
    sixteenths(&S.p);
    cr_tick(&C, NOW);
    cr_seq_tick(&S, &C, NOW);
}
/* a note logged on stream ls counts for s: the same, or s the MAIN stream and ls lane 1's (T2's: CR_STREAM_LANE); hits_on
 * and first_on: that stream alone */
#if CR_NLANE > 1
static int lane_exact;
#endif
static int on_s(int ls, cr_stream_t s)
{
#if CR_NLANE > 1
    if (!lane_exact && s == CR_STREAM_MAIN && ls == CR_STREAM_LANE) return 1;
#endif
    return ls == (int)s;
}
/* the chord hits (note-ons on the main stream) whose tick is in t0 .. t1, counted once per tick */
static int hits(cr_stream_t s, uint32_t t0, uint32_t t1)
{
    int i, n = 0;
    uint32_t last = 0xFFFFFFFFu;
    for (i = 0; i < nlog; i++)
        if (LOG[i].k == '+' && on_s(LOG[i].s, s) && LOG[i].rt >= t0 && LOG[i].rt <= t1 && LOG[i].rt != last) {
            n++;
            last = LOG[i].rt;
        }
    return n;
}
static int first_note(cr_stream_t s, uint32_t t0, uint32_t t1)   /* the lowest note struck in t0 .. t1 (-1: none) */
{
    int i, lo = -1;
    for (i = 0; i < nlog; i++)
        if (LOG[i].k == '+' && on_s(LOG[i].s, s) && LOG[i].rt >= t0 && LOG[i].rt <= t1 && (lo < 0 || LOG[i].note < lo))
            lo = LOG[i].note;
    return lo;
}
#if CR_NLANE > 1
static int ons(cr_stream_t s, uint32_t t0, uint32_t t1)   /* every note-on of stream s alone in t0 .. t1 */
{
    int i, n = 0;
    for (i = 0; i < nlog; i++)
        if (LOG[i].k == '+' && LOG[i].s == (uint8_t)s && LOG[i].rt >= t0 && LOG[i].rt <= t1) n++;
    return n;
}
#endif
static void put(uint32_t t, uint32_t k, uint8_t root, uint8_t q, uint8_t vel, uint8_t len)
{
    sq_step_t *e = &S.p.t[t].s[k];
    memset(e, 0, sizeof *e);
    e->root = root;
    e->qx = (uint8_t)(q << 4);
    e->vel = vel;
    e->len = len;
}
static void chord(int note, cr_mod_t m, uint32_t hold)
{
    cr_mod(&C, m, 1); cr_key(&C, (uint8_t)note, 100, 1);
    step(hold);
    cr_key(&C, (uint8_t)note, 100, 0); cr_mod(&C, m, 0);
}

int main(void)
{
    uint32_t t0, i;
    int n;

    /* ---- an empty pattern */
    reset();
    {
        sq_pat_t f;
        cr_seq_pat_init(&f);
        ok(f.t[0].len == 16 && f.t[0].speed == SQ_SPEED_BAR && f.t[1].speed == SQ_SPEED_BAR &&
           f.t[SQ_T_BASS].speed == SQ_SPEED_BAR && f.t[SQ_T_DRUM].speed == SQ_SPEED_16 && f.swing == 50 &&
           f.t[0].swing == 50 && f.t[SQ_T_DRUM].swing == 50,
           "init: 16 steps a track, T1-T3 a bar a step, T4 1/16, swing 50 (the pattern's, each track's)");
    }
    ok(cr_seq_step_ticks(SQ_SPEED_16) == 24 && cr_seq_step_ticks(0) == 384 && cr_seq_step_ticks(1) == 192 &&
       cr_seq_step_ticks(9) == 12, "speeds: 1/16 a 16th (24 ticks), 1 a bar of 4/4 (384), 1/2 a half (192), 1/32 (12)");

    /* ---- four chords on T1: steps 1, 5, 9, 13 at x1 = every quarter */
    reset();
    for (i = 0; i < 16; i += 4) put(0, i, 60, CR_Q_MAJ, 100, 2);
    t0 = S.rt;
    ok(cr_seq_play(&S, &C) == SQ_DID_PLAY && S.state == SQ_PLAYING, "PLAY: playing");
    to_tick(t0 + 384 * 2 + 10);
    ok(hits(CR_STREAM_MAIN, t0, t0 + 2) == 1, "step 1 at once");
    ok(hits(CR_STREAM_MAIN, t0 + 95, t0 + 97) == 1 && hits(CR_STREAM_MAIN, t0 + 3, t0 + 94) == 0, "step 5 a quarter later");
    ok(hits(CR_STREAM_MAIN, t0, t0 + 384 * 2 - 1) == 8, "two bars: eight chords");
    ok(first_note(CR_STREAM_MAIN, t0, t0 + 2) >= 48 && first_note(CR_STREAM_MAIN, t0, t0 + 2) <= 72, "a C chord around C4");
    cr_seq_stop(&S, &C);
    step(5);
    ok(sounding() == 0 && dup_on == 0 && stray_off == 0, "stop: nothing sounds, no double on, no stray off");

    /* ---- polymeter: T1 three steps long, T2 four: T1 every 3 steps, T2 every 4 */
    reset();
    put(0, 0, 60, CR_Q_MAJ, 100, 1);
    put(1, 0, 67, CR_Q_MIN, 100, 1);
    S.p.t[0].len = 3;
    S.p.t[1].len = 4;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 12 * 24 + 5);
    n = 0;
    for (i = 0; i < 12; i++) n += hits(CR_STREAM_MAIN, t0 + i * 24, t0 + i * 24 + 2) > 0;
    ok(n == 6, "polymeter 3 against 4 over 12 steps: hits on steps 0 3 4 6 8 9 (6 of 12)");
    ok(S.ts[0].pass12 == 4 && S.ts[1].pass12 == 3, "each track counts its own passes");
#if CR_NLANE > 1
    {
    int k = 0;
    lane_exact = 1;
    n = 0;
    for (i = 0; i < 12; i++) n += hits(CR_STREAM_MAIN, t0 + i * 24, t0 + i * 24 + 2) > 0;
    for (i = 0; i < 12; i++) k += hits(CR_STREAM_LANE, t0 + i * 24, t0 + i * 24 + 2) > 0;
    ok(n == 4 && k == 3 && first_note(CR_STREAM_LANE, t0, t0 + 2) >= 55 && first_note(CR_STREAM_MAIN, t0, t0 + 2) <= 60,
       "T1 on the MAIN stream (steps 0 3 6 9), T2 on lane 1's (0 4 8: its own sound, part 2)");
    lane_exact = 0;
    }
#endif
    cr_seq_stop(&S, &C);

    /* ---- speed x32: a 32nd a step; x1: a bar a step, swing not moving it */
    reset();
    put(0, 1, 60, CR_Q_MAJ, 100, 1);
    S.p.t[0].speed = 9;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 30);
    ok(hits(CR_STREAM_MAIN, t0 + 11, t0 + 13) == 1, "x32: step 2 at tick 12");
    cr_seq_stop(&S, &C);
    reset();
    put(0, 1, 60, CR_Q_MAJ, 100, 4);
    S.p.t[0].speed = 0;
    S.p.t[0].swing = 75;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 384 + 30);
    ok(hits(CR_STREAM_MAIN, t0 + 383, t0 + 385) == 1 && hits(CR_STREAM_MAIN, t0 + 1, t0 + 380) == 0,
       "x1: step 2 a bar after step 1 (384 ticks), not swung");
    cr_seq_stop(&S, &C);

    /* ---- swing 75: step 2 half a step late */
    reset();
    put(0, 1, 60, CR_Q_MAJ, 100, 1);
    put(0, 2, 60, CR_Q_MAJ, 100, 1);
    S.p.t[0].swing = 75;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 60);
    ok(hits(CR_STREAM_MAIN, t0 + 35, t0 + 37) == 1 && hits(CR_STREAM_MAIN, t0 + 23, t0 + 25) == 0, "swing 75: step 2 at 36");
    ok(hits(CR_STREAM_MAIN, t0 + 47, t0 + 49) == 1, "swing: step 3 on the grid");
    cr_seq_stop(&S, &C);

    /* ---- each track its own swing (0.46-seq.7): T1 straight, T3 at 75, both 1/16 */
    reset();
    put(0, 1, 60, CR_Q_MAJ, 100, 1);
    put(SQ_T_BASS, 1, 36, 0, 100, 1);
    S.p.swing = 75;                                  /* (the pattern's byte: what the Pattern page set last, not played) */
    S.p.t[SQ_T_BASS].swing = 75;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 60);
    ok(hits(CR_STREAM_MAIN, t0 + 23, t0 + 25) == 1 && hits(CR_STREAM_MAIN, t0 + 35, t0 + 37) == 0 &&
       first_note(CR_STREAM_BASS, t0 + 35, t0 + 37) == 36 && first_note(CR_STREAM_BASS, t0 + 23, t0 + 25) < 0,
       "swing per track: T1 (50) step 2 at 24, T3 (75) step 2 at 36");
    cr_seq_stop(&S, &C);

    /* ---- conditions: 1:2 plays on passes 1, 3, 5 (counted from 1); 1st only on the first */
    reset();
    put(0, 0, 60, CR_Q_MAJ, 100, 1);
    S.p.t[0].s[0].st0 = CRL_C_1_2 << 2;
    put(1, 0, 67, CR_Q_MAJ, 100, 1);
    S.p.t[1].s[0].st0 = CRL_C_FIRST << 2;
    S.p.t[0].len = S.p.t[1].len = 1;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 6 * 24 + 5);
    n = 0;
    for (i = 0; i < 6; i++) n += first_note(CR_STREAM_MAIN, t0 + i * 24, t0 + i * 24 + 2) >= 0;
    ok(n == 3, "1:2 over six passes: three");
    n = 0;
    for (i = 0; i < 6; i++) n += hits(CR_STREAM_MAIN, t0 + i * 24, t0 + i * 24 + 2);
    ok(n == 3 && hits(CR_STREAM_MAIN, t0, t0 + 2) == 1, "1st: the first pass only (with 1:2's first)");
    cr_seq_stop(&S, &C);

    /* ---- ratchet x2 on a one-step chord: hits at 0 and 12 */
    reset();
    put(0, 0, 60, CR_Q_MAJ, 100, 4);
    S.p.t[0].s[0].st0 = 1;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 23);
    ok(hits(CR_STREAM_MAIN, t0, t0 + 2) == 1 && hits(CR_STREAM_MAIN, t0 + 11, t0 + 13) == 1, "ratchet x2: 0 and 12");
    cr_seq_stop(&S, &C);
    step(3);
    ok(sounding() == 0 && dup_on == 0, "ratchet: clean");

    /* ---- chance 10 %: some passes silent, some not, the same with the same seed */
    reset();
    put(0, 0, 60, CR_Q_MAJ, 100, 1);
    S.p.t[0].s[0].st1 = 7u << 5;
    S.p.t[0].len = 1;
    cr_seq_seed(&S, 1234);
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 100 * 24);
    n = hits(CR_STREAM_MAIN, t0, t0 + 100 * 24);
    ok(n >= 2 && n <= 25, "chance 10 %: a few of 100 passes");
    cr_seq_stop(&S, &C);

    /* ---- a pattern queued while playing: taken at the bar */
    {
        static sq_pat_t p2;
        reset();
        put(0, 0, 60, CR_Q_MAJ, 100, 1);
        cr_seq_pat_init(&p2);
        p2.t[0].s[0].root = 65;
        p2.t[0].s[0].qx = CR_Q_MIN << 4;
        p2.t[0].s[0].vel = 100;
        p2.t[0].s[0].len = 1;
        t0 = S.rt;
        cr_seq_play(&S, &C);
        to_tick(t0 + 100);
        cr_seq_queue(&S, &C, &p2);
        ok(S.next_on && S.p.t[0].s[0].root == 60, "queued: the open pattern plays on");
        to_tick(t0 + 384 + 4);
        ok(S.p.t[0].s[0].root == 65 && !S.next_on, "taken at the bar");
        ok(first_note(CR_STREAM_MAIN, t0 + 384, t0 + 386) >= 0 && S.ts[0].k == 0, "the new pattern starts at its step 1");
        cr_seq_stop(&S, &C);
        cr_seq_queue(&S, &C, 0);
        ok(S.p.t[0].s[0].vel == 0, "stopped: loaded at once (0: empty)");
    }

    /* ---- transpose and mute */
    reset();
    put(1, 0, 60, CR_Q_NONE, 100, 1);
    S.p.transpose = 2;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    step(5);
    ok(first_note(CR_STREAM_RAW, t0, t0 + 2) == 62 || first_note(CR_STREAM_MAIN, t0, t0 + 2) == 62, "transpose +2: C plays D");
    cr_seq_stop(&S, &C);
    S.p.t[1].flags = SQ_TF_MUTE;
    nlog = 0;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 400);
    ok(hits(CR_STREAM_MAIN, t0, t0 + 400) == 0, "muted: silent");
    cr_seq_stop(&S, &C);

    /* ---- the bass track: a bass-side note */
    reset();
    put(SQ_T_BASS, 0, 36, 0, 100, 2);
    t0 = S.rt;
    cr_seq_play(&S, &C);
    step(5);
    ok(hits(CR_STREAM_BASS, t0, t0 + 2) == 1, "T3: on the bass stream");
    cr_seq_stop(&S, &C);

    /* ---- the drums */
    reset();
    put(SQ_T_DRUM, 0, 1u << SQ_KICK | 1u << SQ_HAT, 0, 110, 0);
    put(SQ_T_DRUM, 2, 1u << SQ_HAT, 0, 80, 0);
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 60);
    ok(ndrum >= 2 && drum_lanes[0] == (1u << SQ_KICK | 1u << SQ_HAT) && drum_acc[0] == drum_lanes[0],
       "T4: kick and hat at step 1, accented");
    ok(drum_lanes[1] == 1u << SQ_HAT && drum_acc[1] == 0 && drum_ticks[1] - drum_ticks[0] >= 47 &&
       drum_ticks[1] - drum_ticks[0] <= 49, "T4: the hat at step 3, soft");
    cr_seq_stop(&S, &C);

    /* ---- the GRID: taps */
    reset();
    S.last[0].root = 62; S.last[0].qx = CR_Q_MIN << 4; S.last[0].vel = 90;
    ok(cr_seq_tap(&S, 0, 4, 0) == 1 && S.p.t[0].s[4].root == 62 && S.p.t[0].s[4].len == 4 && S.dirty,
       "tap an empty step: the last chord played, a step long");
    ok(cr_seq_tap(&S, 0, 4, 0) == 0 && S.p.t[0].s[4].vel == 0, "tap it again: empty");
    cr_seq_tap(&S, SQ_T_DRUM, 0, SQ_SNARE);
    cr_seq_tap(&S, SQ_T_DRUM, 0, SQ_HAT);
    ok(S.p.t[SQ_T_DRUM].s[0].root == (1u << SQ_SNARE | 1u << SQ_HAT), "T4: taps toggle lanes into a step");
    cr_seq_tap(&S, SQ_T_DRUM, 0, SQ_SNARE);
    cr_seq_tap(&S, SQ_T_DRUM, 0, SQ_HAT);
    ok(S.p.t[SQ_T_DRUM].s[0].vel == 0, "T4: the last lane out empties it");

    /* ---- hold a step, play a chord: it goes into the step */
    reset();
    S.held = (uint64_t)1 << 4;
    chord(62, CR_MOD_MIN, 50);
    S.held = 0;
    ok(S.p.t[0].s[4].vel && (S.p.t[0].s[4].qx >> 4) == CR_Q_MIN, "a held step takes the chord played (Dm)");
    ok(S.last[0].qx >> 4 == CR_Q_MIN, "what was played is the track's last chord");

    /* ---- step entry */
    reset();
    ok(cr_seq_rec(&S, &C) == SQ_DID_STEP && S.rec == SQ_REC_STEP, "REC stopped: step entry");
    chord(60, CR_MOD_MAJ, 30);
    cr_seq_step(&S, SQ_STEP_KEYSUP);
    chord(65, CR_MOD_MAJ, 30);
    cr_seq_step(&S, SQ_STEP_KEYSUP);
    cr_seq_step(&S, SQ_STEP_REST);
    chord(67, CR_MOD_MAJ, 30);
    cr_seq_step(&S, SQ_STEP_KEYSUP);
    ok(S.p.t[0].s[0].vel && S.p.t[0].s[1].vel && !S.p.t[0].s[2].vel && S.p.t[0].s[3].vel && S.cur == 4,
       "C, F, a rest, G: steps 1 2 4, the cursor on 5");
    cr_seq_step(&S, SQ_STEP_BACK);
    ok(S.cur == 3, "OCT-: back a step");
    ok(cr_seq_rec(&S, &C) == SQ_DID_STEP_DONE && S.rec == SQ_REC_OFF, "REC again: done");
    ok(cr_seq_undo(&S) == SQ_DID_UNDO && !S.p.t[0].s[0].vel, "REC held: the run taken back");
    ok(cr_seq_undo(&S) == SQ_DID_UNDO && S.p.t[0].s[0].vel, "again: back again");

    /* ---- live: the nearest step, the length held, no double hit */
    reset();
    t0 = S.rt;
    cr_seq_play(&S, &C);
    ok(cr_seq_rec(&S, &C) == SQ_DID_REC && S.rec == SQ_REC_LIVE, "REC playing: live");
    to_tick(t0 + 44);                                /* 4 ticks before step 3 (48) */
    nlog = 0;
    chord(60, CR_MOD_MAJ, 160);                      /* ~30 ticks */
    ok(S.p.t[0].s[2].vel && !S.p.t[0].s[1].vel, "a chord 4 ticks early goes to the step it is nearest (3)");
    ok(S.p.t[0].s[2].len >= 4 && S.p.t[0].s[2].len <= 6, "its length: the time it was held, in quarter steps");
    ok(hits(CR_STREAM_MAIN, t0 + 47, t0 + 60) == 0, "not struck again at its step on the pass it was played");
    to_tick(t0 + 384 + 50);
    ok(hits(CR_STREAM_MAIN, t0 + 384 + 47, t0 + 384 + 49) == 1, "the next pass plays it");
    ok(cr_seq_rec(&S, &C) == SQ_DID_REC_DONE, "REC: done, playing on");
    cr_seq_stop(&S, &C);

    /* ---- the drum machine's hits into T4 (0.47-seq.10, the owner: REC takes the beat it plays): only T4 selected and
     * recording live; the lanes added to the step's, its accent kept; heard already, so the step ahead is skipped */
    reset();
    t0 = S.rt;
    cr_seq_play(&S, &C);
    cr_seq_beat_rec(&S, 1u << SQ_KICK, 1u << SQ_KICK);
    ok(!S.p.t[SQ_T_DRUM].s[0].vel, "the drum machine, T4 selected, playing, not recording: T4 untouched");
    cr_seq_rec(&S, &C);
    cr_seq_beat_rec(&S, 1u << SQ_KICK, 1u << SQ_KICK);
    ok(!S.p.t[SQ_T_DRUM].s[0].vel, ".. recording T1: T4 untouched");
    cr_seq_stop(&S, &C);
    reset();
    S.sel = SQ_T_DRUM;
    t0 = S.rt;
    cr_seq_play(&S, &C);
    cr_seq_rec(&S, &C);
    cr_seq_beat_rec(&S, 1u << SQ_KICK, 1u << SQ_KICK);
    cr_seq_beat_rec(&S, 1u << SQ_HAT, 0);
    ok(S.p.t[SQ_T_DRUM].s[0].root == (1u << SQ_KICK | 1u << SQ_HAT) && S.p.t[SQ_T_DRUM].s[0].vel == SQ_ACCENT + 10u,
       "T4 recording live: the machine's kick (accented) then hat on step 1, the accent kept");
    to_tick(t0 + 20);                                /* (past the middle of a 16th: 24 ticks) */
    cr_seq_beat_rec(&S, 1u << SQ_SNARE, 0);
    ok(S.p.t[SQ_T_DRUM].s[1].root == 1u << SQ_SNARE && S.p.t[SQ_T_DRUM].s[1].vel == SQ_ACCENT - 10u &&
       S.ts[SQ_T_DRUM].skip == 2u, "a hit past the step's middle: the next step, skipped this pass (heard once)");
    cr_seq_stop(&S, &C);

    /* ---- the count-in: step entry armed, PLAY: a bar of clicks, then a live take */
    reset();
    cr_seq_rec(&S, &C);
    t0 = S.rt;
    ok(cr_seq_play(&S, &C) == SQ_DID_COUNTIN && S.state == SQ_COUNTIN, "REC then PLAY: the count-in");
    to_tick(t0 + 383);
    ok(S.state == SQ_COUNTIN && clicks[1] + clicks[2] >= 3, "a bar of clicks");
    to_tick(t0 + 385);
    ok(S.state == SQ_PLAYING && S.rec == SQ_REC_LIVE, "then playing, recording live");
    cr_seq_stop(&S, &C);
    ok(S.rec == SQ_REC_OFF, "stop: the take ends");

#if CR_NLANE > 1
    /* ---- the chords' bass into T3 (0.46-seq.5, the owner: with Bass on, T1's or T2's bass line goes to T3; T3 holding
     * steps, the chords play without their bass; T3 selected, the keys play the bass alone). Since 0.46-seq.8 ("T3
     * protégée") a line T3 holds is never replaced: only an empty T3 or the same track's line takes the bass, and the
     * keys of the other chord track sound no bass meanwhile */
    {
        sq_track_t *b = &S.p.t[SQ_T_BASS];
        reset();
        cr_set_bass(&C, 1);
        cr_seq_rec(&S, &C);                          /* T1, step entry */
        chord(60, CR_MOD_MAJ, 30);
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        chord(65, CR_MOD_MIN, 30);
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_seq_rec(&S, &C);
        ok(S.p.t[0].s[0].vel && S.p.t[0].s[1].vel && b->s[0].vel && b->s[1].vel && !b->s[2].vel &&
           b->s[0].root == 36 && b->s[1].root == 41 && (b->flags & SQ_TF_SRC) == SQ_SRC_OF(0),
           "T1 with Bass on, step entry C, Fm: T3 takes their bass at the same steps (C2, F2), T1's line");
        nlog = 0;
        t0 = S.rt;
        cr_seq_play(&S, &C);
        to_tick(t0 + 20);
        ok(ons(CR_STREAM_BASS, t0, t0 + 20) == 1 && first_note(CR_STREAM_BASS, t0, t0 + 20) == 36 &&
           hits(CR_STREAM_MAIN, t0, t0 + 20) == 1, "playing: step 1's chord without its bass, T3's C2 alone");
        cr_seq_stop(&S, &C);
        b->flags |= SQ_TF_MUTE;                      /* (muted, T3 still holds the line: the chords stay without) */
        nlog = 0;
        t0 = S.rt;
        cr_seq_play(&S, &C);
        to_tick(t0 + 20);
        ok(ons(CR_STREAM_BASS, t0, t0 + 20) == 0, "T3 muted: no bass (the line is T3's)");
        cr_seq_stop(&S, &C);
        cr_set_bass_mode(&C, CR_BASS_SOLO);          /* (Bass Behaviour Solo: T1's step as with Bass off, its chord) */
        nlog = 0;
        t0 = S.rt;
        cr_seq_play(&S, &C);
        to_tick(t0 + 20);
        ok(hits(CR_STREAM_MAIN, t0, t0 + 20) == 1 && ons(CR_STREAM_BASS, t0, t0 + 20) == 0,
           "Bass Behaviour Solo, T3 holding the line (muted): T1's step still plays its chord");
        cr_seq_stop(&S, &C);
        cr_set_bass_mode(&C, CR_BASS_CHORDS_ONLY);
        b->flags &= (uint8_t)~SQ_TF_MUTE;

        S.sel = 1;                                   /* T2 recorded, Bass on: T1's line kept, T2's chord without bass */
        cr_set_key_lane(&C, 1);
        cr_seq_keys(&S, &C);                         /* (as SQ_OP_SEL does) */
        cr_seq_rec(&S, &C);
        nlog = 0;
        t0 = S.rt;
        chord(67, CR_MOD_MAJ, 30);
        ok(ons(CR_STREAM_BASS, t0, S.rt) == 0 && hits(CR_STREAM_LANE, t0, S.rt) == 1,
           "T2 selected, T3 holding T1's line: T2's chord sounds without its bass");
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_seq_rec(&S, &C);
        ok(S.p.t[1].s[0].vel && b->s[0].root == 36 && b->s[1].root == 41 && !b->s[2].vel &&
           (b->flags & SQ_TF_SRC) == SQ_SRC_OF(0), "T2 recorded with Bass on: T2's step, T3 still T1's line (C2, F2)");
        ok(cr_seq_undo(&S) == SQ_DID_UNDO && !S.p.t[1].s[0].vel && b->s[0].root == 36 && b->s[1].root == 41,
           "REC held: T2's run taken back, T3 as it was");
        cr_seq_undo(&S);                             /* (redo: T2's step again) */

        S.sel = 0;                                   /* T1 again: its own line, added to */
        cr_set_key_lane(&C, 0);
        cr_seq_keys(&S, &C);
        nlog = 0;
        t0 = S.rt;
        chord(64, CR_MOD_MIN, 30);                   /* (only played: T1's keys sound their bass again, T3 left) */
        ok(ons(CR_STREAM_BASS, t0, S.rt) == 1 && b->s[0].root == 36 && !b->s[2].vel,
           "T1 selected, T3 holding T1's line: T1's chord sounds its bass; only played, T3 left");
        cr_seq_rec(&S, &C);
        chord(62, CR_MOD_MIN, 30);
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_seq_rec(&S, &C);
        cr_seq_rec(&S, &C);
        cr_seq_step(&S, SQ_STEP_REST);
        cr_seq_step(&S, SQ_STEP_REST);
        chord(64, CR_MOD_MIN, 30);
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_seq_rec(&S, &C);
        ok(b->s[0].root == 38 && b->s[1].root == 41 && b->s[2].vel && b->s[2].root == 40 &&
           (b->flags & SQ_TF_SRC) == SQ_SRC_OF(0), "T1 again: its line takes D2 at step 1, its next run E2 at step 3");

        nlog = 0;                                    /* only played (no REC, no held step): T3 left as it is */
        chord(69, CR_MOD_MIN, 30);
        ok(b->s[0].root == 38 && b->s[2].root == 40 && !b->s[3].vel, "chords only played: T3 as it was");

        cr_set_bass(&C, 0);                          /* Bass off: nothing for T3 */
        S.held = 1u << 5;
        chord(71, CR_MOD_MAJ, 30);
        S.held = 0;
        ok(S.p.t[0].s[5].vel && !b->s[5].vel, "Bass off: a held step of T1 takes the chord, T3 nothing");
        cr_set_bass(&C, 1);
        S.held = 1u << 6;                            /* a held step, Bass on: T3's step too */
        chord(72, CR_MOD_MAJ, 30);
        S.held = 0;
        ok(S.p.t[0].s[6].vel && b->s[6].vel && b->s[6].root == 36, "Bass on: a held step of T1, T3's same step too");

        S.sel = SQ_T_BASS;                           /* T3 selected: the keys play the bass alone, Bass on or off */
        cr_set_key_solo(&C, 1);
        cr_set_bass(&C, 0);
        nlog = 0;
        t0 = S.rt;
        chord(50, CR_MOD_MAJ, 30);
        ok(ons(CR_STREAM_MAIN, t0, S.rt) == 0 && ons(CR_STREAM_BASS, t0, S.rt) == 1 &&
           first_note(CR_STREAM_BASS, t0, S.rt) == 50, "T3 selected, Bass off: a key plays the bass alone, in its octave");
        cr_seq_clear(&S, SQ_T_BASS);
        ok(!(b->flags & SQ_TF_SRC), "T3 cleared: nobody's line");
        cr_seq_rec(&S, &C);                          /* a line played on T3, then T1 recorded with Bass on: kept */
        chord(45, CR_MOD_MAJ, 30);
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_seq_rec(&S, &C);
        ok(b->s[0].vel && b->s[0].root == 45 && !(b->flags & SQ_TF_SRC), "played on T3 (A1): its own line");
        S.sel = 0;
        cr_set_key_solo(&C, 0);
        cr_set_bass(&C, 1);
        cr_seq_keys(&S, &C);
        cr_seq_clear(&S, 0);
        cr_seq_rec(&S, &C);
        nlog = 0;
        t0 = S.rt;
        chord(60, CR_MOD_MAJ, 30);
        ok(ons(CR_STREAM_BASS, t0, S.rt) == 0 && hits(CR_STREAM_MAIN, t0, S.rt) == 1,
           "T1 selected, T3 holding its own line: T1's chord sounds without its bass");
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_seq_rec(&S, &C);
        ok(S.p.t[0].s[0].vel && S.p.t[0].s[0].root == 60 && b->s[0].root == 45 && !b->s[1].vel &&
           !(b->flags & SQ_TF_SRC), "then T1 with Bass on: T1's step C, T3's own line kept (A1)");
        cr_seq_clear(&S, SQ_T_BASS);                 /* T3 cleared: T1's keys sound their bass and write T3 again */
        cr_seq_rec(&S, &C);
        nlog = 0;
        t0 = S.rt;
        step(1);                                     /* (a tick: the keys follow T3) */
        chord(62, CR_MOD_MIN, 30);
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_seq_rec(&S, &C);
        ok(ons(CR_STREAM_BASS, t0, S.rt) == 1 && b->s[0].root == 38 && (b->flags & SQ_TF_SRC) == SQ_SRC_OF(0),
           "T3 cleared: T1's chord sounds its bass again, T3 takes it (D2), T1's line");
        ok(!dup_on && !stray_off, "no note twice, no stray end");

        S.sel = SQ_T_BASS;                           /* T3 selected, the Prog keyboard: a progression's chord gives T3 the
                                                     * note the bass plays (its lowest), live and step by step */
        cr_set_key_solo(&C, 1);
        cr_prog_source(prog_src);
        cr_seq_clear(&S, SQ_T_BASS);
        cr_seq_rec(&S, &C);
        nlog = 0;
        t0 = S.rt;
        cr_prog_key(&C, 60, 0, 0, 100, 1);
        step(30);
        ok(ons(CR_STREAM_MAIN, t0, S.rt) == 0 && ons(CR_STREAM_BASS, t0, S.rt) == 1 &&
           first_note(CR_STREAM_BASS, t0, S.rt) == 48, "T3 selected, Prog: key 1 plays its bass alone (C3)");
        cr_prog_key(&C, 60, 0, 0, 100, 0);
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_prog_key(&C, 62, 0, 1, 90, 1);
        step(30);
        cr_prog_key(&C, 62, 0, 1, 90, 0);
        cr_seq_step(&S, SQ_STEP_KEYSUP);
        cr_seq_rec(&S, &C);
        ok(b->s[0].vel && b->s[0].root == 48 && b->s[1].vel == 90 && b->s[1].root == 57 && !b->s[2].vel,
           "step entry on T3 with Prog: C3 then A3, the progression's bass notes");
        cr_seq_clear(&S, SQ_T_BASS);
        S.p.t[SQ_T_BASS].len = 4;
        t0 = S.rt;
        cr_seq_play(&S, &C);
        cr_seq_rec(&S, &C);                          /* live on T3 with Prog: step 3 (a 16th a step) */
        to_tick(t0 + 2u * 24u);
        cr_prog_key(&C, 60, 0, 1, 100, 1);
        step(40);
        cr_prog_key(&C, 60, 0, 1, 100, 0);
        cr_seq_rec(&S, &C);
        cr_seq_stop(&S, &C);
        ok(!b->s[0].vel && !b->s[1].vel && b->s[2].vel && b->s[2].root == 57 && !b->s[3].vel,
           "live on T3 with Prog: A3 at step 3");
        cr_prog_source(NULL);
        S.sel = 0;
        cr_set_key_solo(&C, 0);
        ok(!dup_on && !stray_off, "no note twice, no stray end (Prog)");
    }
#endif

    /* ---- clear and undo */
    reset();
    put(0, 0, 60, CR_Q_MAJ, 100, 1);
    cr_seq_clear(&S, 0);
    ok(!S.p.t[0].s[0].vel, "clear: the track empty");
    cr_seq_undo(&S);
    ok(S.p.t[0].s[0].vel, "undo: back");

    /* ---- the whole pattern cleared (GLO + REC held) and undone, with the caller's copy; without one, no undo */
    {
        static sq_pat_t keep, was;
        reset();
        put(0, 0, 60, CR_Q_MAJ, 100, 1);
        put(SQ_T_DRUM, 3, 1u << SQ_SNARE, 0, 110, 0);
        S.p.t[1].len = 12;
        S.p.t[3].speed = 2;
        S.p.t[2].flags = SQ_TF_MUTE;
        S.p.swing = 60;
        S.p.transpose = -3;
        was = S.p;
        S.pundo = &keep;
        cr_seq_clear(&S, 0);                         /* (a track's undo first: the pattern's takes its place) */
        cr_seq_undo(&S);
        cr_seq_clear_all(&S);
        {
            sq_pat_t e;
            cr_seq_pat_init(&e);
            ok(memcmp(&S.p, &e, sizeof e) == 0 && S.undo_t == SQ_UNDO_PAT && S.dirty,
               "clear all: the empty pattern (16 steps a track at x1, swing 50, no transpose, nothing muted)");
            ok(cr_seq_undo(&S) == SQ_DID_UNDO && memcmp(&S.p, &was, sizeof was) == 0,
               "REC held: the pattern back as it was, its settings too");
            ok(cr_seq_undo(&S) == SQ_DID_UNDO && memcmp(&S.p, &e, sizeof e) == 0, "again: cleared again");
            cr_seq_undo(&S);
            cr_seq_clear(&S, SQ_T_DRUM);
            ok(S.undo_t == SQ_T_DRUM && cr_seq_undo(&S) == SQ_DID_UNDO && S.p.t[SQ_T_DRUM].s[3].vel == 110 &&
               memcmp(&S.p, &was, sizeof was) == 0, "a track cleared after it: one level, the track's undo now");
        }
        cr_seq_clear_all(&S);
        cr_seq_set(&S, &C, &was);
        ok(S.undo_t == 0xFF && cr_seq_undo(&S) == SQ_DID_NOTHING, "another pattern taken: the clear's undo gone");
        S.pundo = 0;
        cr_seq_clear_all(&S);
        ok(!S.p.t[0].s[0].vel && cr_seq_undo(&S) == SQ_DID_NOTHING, "no copy given: cleared, nothing to undo");
    }

    /* ---- eight voices: nine long chords at once never take a ninth */
    reset();
    for (i = 0; i < 9; i++) {
        put(i % 3u, i / 3u, (uint8_t)(48 + i), CR_Q_MAJ, 100, 64);
    }
    t0 = S.rt;
    cr_seq_play(&S, &C);
    to_tick(t0 + 384 * 2);
    cr_seq_stop(&S, &C);
    step(3);
    ok(sounding() == 0 && dup_on == 0 && stray_off == 0, "voices stolen cleanly, none left");

    /* ---- the record */
    {
        static sq_pat_t a, b;
        static uint8_t buf[SQ_PACK_MAX + 16];
        uint32_t t, k, len;
        cr_seq_pat_init(&a);
        for (t = 0; t < SQ_TRACKS; t++)
            for (k = 0; k < SQ_STEPS; k++) {
                sq_step_t *e = &a.t[t].s[k];
                e->root = (uint8_t)(t == SQ_T_DRUM ? 1u + k % 31u : 40u + k);
                e->qx = (uint8_t)(t < SQ_T_BASS ? (k % 13u) << 4 | (k & 15u) : 0u);
                e->vel = (uint8_t)(1u + k);
                e->len = (uint8_t)(t == SQ_T_DRUM ? 0u : 1u + k);
                e->st0 = (uint8_t)(k % 48u);
                e->st1 = (uint8_t)((k % 26u) | (k & 7u) << 5);
            }
        a.t[1].len = 12; a.t[2].speed = 9; a.t[3].speed = 0; a.t[3].flags = SQ_TF_MUTE;
        a.t[2].flags = (uint8_t)(SQ_TF_MUTE | SQ_SRC_OF(1));
        a.swing = 66; a.transpose = -5;
        for (t = 0; t < SQ_TRACKS; t++) a.t[t].swing = (uint8_t)(50u + 7u * t);
        a.t[0].s[0].st0 = a.t[0].s[0].st1 = 0;
        len = cr_seq_pack(&a, buf);
        ok(len <= SQ_PACK_OUT && len >= SQ_PACK_OUT - 10u, "a full pattern packs to SQ_PACK_OUT at most");
        ok(cr_seq_unpack(&b, buf, len) == (int)len && !memcmp(&a, &b, sizeof a), "unpack: the same pattern");
        cr_seq_pat_init(&a);
        len = cr_seq_pack(&a, buf);
        ok(len == 8u + 12u * SQ_TRACKS && buf[4] == 5u && buf[5] == 4u && buf[8u + 3u] == 50u && buf[8u + 39u] == 50u,
           "an empty pattern: 56 bytes, version 5, 4 tracks, each swing 50");
        ok(cr_seq_unpack(&b, buf, len) == (int)len, "an empty one unpacks");
        buf[8u + 12u + 3u] = 75;                     /* (T2's swing) */
        ok(cr_seq_unpack(&b, buf, len) == (int)len && b.t[1].swing == 75 && b.t[0].swing == 50 && b.swing == 50,
           "version 5: each track's swing read");
        buf[8u + 12u + 3u] = 76;
        ok(!cr_seq_unpack(&b, buf, len), "version 5: a track's swing past 75 refused");
        buf[8u + 12u + 3u] = 0;
        ok(!cr_seq_unpack(&b, buf, len), "version 5: a track's swing 0 refused");
        buf[4] = 4;                                  /* version 4: the track bytes 0, the pattern's swing on each */
        buf[6] = 62;
        for (t = 0; t < SQ_TRACKS; t++) buf[8u + 12u * t + 3u] = 0;
        ok(cr_seq_unpack(&b, buf, len) == (int)len && b.swing == 62 && b.t[0].swing == 62 && b.t[SQ_T_DRUM].swing == 62,
           "version 4: every track takes the pattern's swing (62)");
        buf[8u + 3u] = 60;
        ok(!cr_seq_unpack(&b, buf, len), "version 4: a track's swing byte not 0 refused");
        buf[8u + 3u] = 0;
        buf[8u + 24u + 2u] = SQ_SRC_OF(1);           /* (T3's flags: whose line) */
        ok(cr_seq_unpack(&b, buf, len) == (int)len && (b.t[SQ_T_BASS].flags & SQ_TF_SRC) == SQ_SRC_OF(1),
           "version 4: T3's source read (T2's line)");
        buf[8u + 2u] = SQ_SRC_OF(0);
        ok(!cr_seq_unpack(&b, buf, len), "a source on T1: refused");
        buf[8u + 2u] = 0;
        buf[8u + 24u + 2u] = SQ_TF_SRC;
        ok(!cr_seq_unpack(&b, buf, len), "a source past T2: refused");
        buf[8u + 24u + 2u] = SQ_SRC_OF(0);
        buf[4] = 3;
        ok(!cr_seq_unpack(&b, buf, len), "a source in a version 3 record: refused");
        buf[4] = 4;
        buf[8u + 24u + 2u] = 0;
        {   /* versions 1 and 2 (0.46-seq.1 .. .3): five tracks, T3 a third chord track (left out), T4 bass, T5 drums */
            static const uint8_t SP1[5] = {4, 0, 6, 1, 2};   /* (version 1's speeds: x1 x1/8 x2 x1/4 x1/2 of a 16th) */
            uint32_t v, r, n;
            for (v = 1; v <= 3u; v++) {
                n = 0;
                buf[n++] = 'C'; buf[n++] = 'R'; buf[n++] = 'S'; buf[n++] = '1';
                buf[n++] = (uint8_t)v; buf[n++] = 5; buf[n++] = 55; buf[n++] = (uint8_t)-2;
                for (r = 0; r < 5u; r++) {
                    buf[n++] = (uint8_t)(12u + r); buf[n++] = v == 1u ? SP1[r] : (uint8_t)(r + 1u);
                    buf[n++] = r == 3u ? SQ_TF_MUTE : 0u; buf[n++] = 0;
                    buf[n++] = (uint8_t)(1u << r); buf[n++] = 0; buf[n++] = 0; buf[n++] = 0;
                    buf[n++] = 0; buf[n++] = 0; buf[n++] = 0; buf[n++] = 0;   /* (step r used) */
                    buf[n++] = r == 4u ? 1u << SQ_KICK : (uint8_t)(60u + r);
                    if (r < 3u) buf[n++] = CR_Q_MIN << 4;
                    buf[n++] = (uint8_t)(90u + r);
                    if (r < 4u) buf[n++] = 4;
                }
                if (v < 3u) {
                    ok(cr_seq_unpack(&b, buf, n) == (int)n && b.swing == 55 && b.transpose == -2 &&
                       b.t[0].swing == 55 && b.t[SQ_T_DRUM].swing == 55 &&
                       b.t[0].len == 12 && b.t[0].s[0].root == 60 && b.t[0].s[0].qx == CR_Q_MIN << 4 &&
                       b.t[1].len == 13 && b.t[1].s[1].root == 61 &&
                       b.t[SQ_T_BASS].len == 15 && b.t[SQ_T_BASS].s[3].root == 63 && b.t[SQ_T_BASS].s[3].vel == 93 &&
                       b.t[SQ_T_BASS].flags == SQ_TF_MUTE && !b.t[SQ_T_BASS].s[2].vel &&
                       b.t[SQ_T_DRUM].len == 16 && b.t[SQ_T_DRUM].s[4].root == 1u << SQ_KICK && !b.t[SQ_T_DRUM].s[2].vel,
                       v == 1u ? "a version 1 record (5 tracks): T3 left out, T4 and T5 read as T3 and T4"
                               : "a version 2 record: the same");
                    ok(v == 1u ? b.t[0].speed == SQ_SPEED_16 && b.t[1].speed == 1 && b.t[SQ_T_BASS].speed == 3 &&
                                 b.t[SQ_T_DRUM].speed == 5
                               : b.t[0].speed == 1 && b.t[1].speed == 2 && b.t[SQ_T_BASS].speed == 4 &&
                                 b.t[SQ_T_DRUM].speed == 5,
                       v == 1u ? "version 1's speeds: x1 (a 16th) as x16, x1/8 as x2, x1/4 as x4, x1/2 as x8"
                               : "version 2's speeds as they are");
                } else
                    ok(cr_seq_unpack(&b, buf, n) == 0, "version 3 with five tracks: refused");
            }
            buf[4] = 1; buf[8 + 1] = 7;
            ok(cr_seq_unpack(&b, buf, n) == 0, "a version 1 speed past x2: refused");
            buf[4] = 6; buf[5] = 4;
            ok(cr_seq_unpack(&b, buf, n) == 0, "version 6: refused");
        }
        a.t[0].s[3].root = 60; a.t[0].s[3].vel = 100; a.t[0].s[3].len = 4;
        len = cr_seq_pack(&a, buf);
        buf[1] = 'X';
        ok(cr_seq_unpack(&b, buf, len) == 0, "a bad magic: refused");
        buf[1] = 'R';
        ok(cr_seq_unpack(&b, buf, len - 1u) == 0, "cut short: refused");
        buf[8] = 65;
        ok(cr_seq_unpack(&b, buf, len) == 0, "a track of 65 steps: refused");
        buf[8] = 16;
        buf[8 + 12 + 2] = 0x80 | 100;                /* (vel with st that are not there) */
        ok(cr_seq_unpack(&b, buf, len) == 0, "a step's properties missing: refused");
    }

    /* ---- MIDI Clock In: the ticks follow the pulses */
    reset();
    {
        uint32_t r0 = S.rt;
        for (i = 0; i < 48; i++) {                   /* 2 beats of pulses at ~300 BPM: faster than the engine's 120 */
            cr_seq_clock_pulse(&S, 1, NOW);
            step(8);
        }
        ok(S.rt - r0 >= 4 * 46 && S.rt - r0 <= 4 * 48 + 3, "locked: 4 ticks a pulse, the master's tempo");
        step(1500);
        cr_seq_clock_idle(&S, NOW);
        ok(!S.ext_on, "no pulse for a second: the lock goes");
    }

    printf("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
