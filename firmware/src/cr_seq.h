/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca) */
/* ChoralRoot FM-1: the step sequencer (docs/SEQUENCER.md), the looper's replacement on the FM-1 (CR_SEQ).
 * Portable C99, integer only, no allocation; host tests in tests/cr_seq_test.c on the real engine (cr_engine.c).
 *
 * Four tracks of 64 steps: two chord tracks (T1, T2: each its own sound), the bass (T3), the drums (T4, five lanes;
 * 0.46-seq.1 .. .3 had five: T1-T3 chords, T4 bass, T5 drums). Each track has
 * its own length and speed (MONO2K's polymeter, InigoHernandez/mono2k, GPL-3.0-only); a pattern has a swing and a
 * transpose. A step keeps a chord as the looper's events did (cr_loop.h: crl_ev_t's root and qx, a progression's
 * reference packed above the qualities, CRL_Q_PROG0), and the loop editor's step properties (st0: ratchet | condition
 * << 2; st1: voicing | chance << 5), so the voicing, the bass and the chord sound apply when it plays.
 *
 * Time: tempo ticks (SQ_PPQN a quarter) from the ms clock at the engine's BPM, or locked to MIDI Clock In; the clock
 * is cr_loop.c's (cr_loop_tick, the ext pulse and its hold), copied rather than shared so the SMK builds' looper stays
 * byte for byte as it is. cr_seq_tick runs in the audio ISR after cr_tick; every other call is made where the ISR
 * cannot run in between (cr_out.c's queue, or with the interrupts off) */
#ifndef CR_SEQ_H
#define CR_SEQ_H

#include <stdint.h>
#include "cr_engine.h"
#include "cr_loop.h"             /* (the encodings a step shares with the loop's events: CRL_C_*, CRL_Q_PROG0, ...) */

#define SQ_PPQN 96u
#define SQ_TRACKS 4u            /* T1, T2 chords (each its own sound: parts 0 and 2), T3 bass, T4 drums. 0.46-seq.1 .. .3
                                 * had five, a third chord track on T1's sound; the owner dropped it for T2's own sound
                                 * (0.46-seq.4: "On supprime T3 et on aurait donc 4 pistes") */
#define SQ_T_BASS 2u
#define SQ_T_DRUM 3u
#define SQ_T_LANE1 1u             /* T2: the chord engine's lane 1 (CR_NLANE), its own sound: part 2 (cr_out.c) */
#define SQ_IS_CHORD(t) ((t) < SQ_T_BASS)
#define SQ_STEPS 64u
#define SQ_PATTERNS 16u
#define SQ_NSPEED 10u           /* a step is 1, 1/2, 1/3, 1/4, 1/6, 1/8, 1/12, 1/16, 1/24, 1/32 of a bar of 4/4 (the owner,
                                 * after the first test on the FM-1; shown so since 0.46-seq.5, "x1" .. "x32" before):
                                 * 384 192 128 96 64 48 32 24 16 12 ticks. (0.46-seq.1 and .2: x1/8 .. x2 of a sixteenth,
                                 * record version 1: cr_seq_unpack) */
#define SQ_SPEED_BAR 0u         /* 1: a step a bar, a new chord or bass track's (0.46-seq.5, the owner: "la valeur par
                                 * défaut soit la mesure") */
#define SQ_SPEED_16 7u          /* 1/16: a new drum track's (the owner's choice), and Grids' fill */
#define SQ_SPEED_NEW(t) ((t) == SQ_T_DRUM ? SQ_SPEED_16 : SQ_SPEED_BAR)
#define SQ_NLANE 5u
enum { SQ_KICK, SQ_SNARE, SQ_CLAP, SQ_HAT, SQ_OPEN };   /* T4's lanes: bit n of a drum step's root */
#define SQ_ACCENT 100u          /* a drum step's velocity from here: the hard hit (the drum's B setting) */
#define SQ_SWING_MIN 50u
#define SQ_SWING_MAX 75u
#define SQ_TF_MUTE 1u
#define SQ_TF_SRC 6u            /* T3's (record version 4): whose bass line it holds: 0 none (played on T3, or empty), 1
                                 * T1's, 2 T2's: the chords' bass, Bass on while that track was played into (0.46-seq.5).
                                 * A line from another source is replaced by the next one written (cr_seq_gesture_b) */
#define SQ_SRC_OF(t) ((uint8_t)(((t) + 1u) << 1))

/* a step: vel 0 = empty. T1, T2: root and qx as crl_ev_t's (a progression's chord packed: CRL_EV_PROG); T3: root the
 * note (qx 0); T4: root the lanes. len: quarter steps (1 .. 255; T5: unused). st0 / st1: the loop editor's step
 * properties (cr_loop.h CRL_C_*, CRL_NVOIC, CRL_CHANCE_PCT) */
typedef struct { uint8_t root, qx, vel, len, st0, st1; } sq_step_t;
/* a track: its steps, length (1..64), speed (SQ_NSPEED), flags (SQ_TF_*), swing (SQ_SWING_MIN..MAX, its own since
 * 0.46-seq.7, record version 5; was a spare byte). A pattern: its tracks, the swing last set for all of them
 * (the PATTERN menu's Pattern page; each track plays its own), the transpose */
typedef struct { sq_step_t s[SQ_STEPS]; uint8_t len, speed, flags, swing; } sq_track_t;
typedef struct { sq_track_t t[SQ_TRACKS]; uint8_t swing; int8_t transpose; uint8_t rsv[2]; } sq_pat_t;

enum { SQ_STOPPED, SQ_COUNTIN, SQ_PLAYING };
enum { SQ_REC_OFF, SQ_REC_STEP, SQ_REC_LIVE };

typedef struct {
    sq_pat_t p;                               /* the open pattern: what plays and what is edited */
    const sq_pat_t *next;                     /* queued (next_on): taken at the next bar's first tick (0: empty) */
    uint8_t next_on;
    uint8_t state, rec, sel;                   /* SQ_STOPPED ..; SQ_REC_*; the selected track (what REC records) */
    uint8_t sig, metro, count_in, level;       /* CRL_SIG_*; the click; a bar of clicks before a take; velocity % */
    uint8_t metro_vol;                         /* the click's level 0..100 (cr_out.c cr_click_mix) */
    uint8_t drums;                             /* the drum machine's beat (the SEQ layer's Drums): the map plays by
                                                * itself on the click's grid, beside T5 (cr_drum.c crd_beat_step) */
    uint8_t dirty;                             /* the pattern changed since it was loaded or saved */
    uint8_t loads;                             /* + 1 whenever a pattern is taken (set, or queued and reached) */
    uint16_t gen;                              /* + 1 whenever the steps change (the UI's redraw) */
    /* the clock (cr_loop.c's): rt, tempo ticks; MIDI Clock In's lock */
    uint32_t rt, acc, last_ms, ext_rt, ext_ms;
    uint8_t clk_on, ext_on, ext_src, ext_first;
    /* the transport: the bar's tick, the bars since PLAY; the count-in's start; the click's grid when stopped */
    uint32_t bt, bars, cin0, met0;
    /* each track: the step it is on, the ticks into it, its pass (mod 12, the A:B conditions; pass_n 0 on the
     * first), a step not to play this pass + 1 (written live just ahead of the playhead: it was heard as played),
     * its chance word (new each pass) */
    struct { uint16_t tk; uint8_t k, pass12, pass_n, skip; uint32_t rnd; } ts[SQ_TRACKS];
    /* the loop voices (cr_loop_event_v, CR_MAX_LOOPV): used 1 sounding (off: its end), 2 a ratchet waiting for its
     * next hit (off: when); hits still to come, slice apart, each gate long but the last, `last` long */
    struct {
        uint32_t off; uint16_t last, slice, gate; uint8_t used, hits, root, qx, vel; int8_t voic;
#if CR_NLANE > 1
        uint8_t lane;                                /* (its track's lane: SQ_T_LANE1's 1) */
        uint8_t nob;                                 /* (a chord track's while T3 holds steps: T3 plays the bass) */
#endif
    } pv[CR_MAX_LOOPV];
    struct { uint32_t next; uint16_t slice; uint8_t hits, lanes, acc; } dr;   /* T5's ratchet: the hits to come */
    /* out: the drums due (lanes, and the accented ones), taken and cleared by the audio block (choralroot.c
     * mix_block: cr_drum.c crd_hits); the click (1 beat, 2 the bar's first); the beat it is on + 1; the drum
     * machine's step due + 1 (0..31: 32nds of the bar; crd_beat_step) */
    uint8_t dhit, dacc, click, bpos, dstep;
    /* recording: the step-entry cursor (and a chord written at it since the keys were last all up); the held steps
     * of the selected track (the GRID: what is played goes into them); the gestures open while recording live */
    uint8_t cur, cur_w;
    uint64_t held;
    struct {                                    /* (t: its track (the one selected); k: live, the step it went to;
                                                 * kb: T3's, the chord's bass going there; bn: that bass, 0xFF none;
                                                 * cw: the track itself takes it, 0 a bass-side key's for T3 alone) */
        uint32_t gid, t0; uint8_t used, k, t, kb, bn, cw;
    } open[4];
    /* what was last played on each track (a tap on an empty step places it) */
    struct { uint8_t root, qx, vel; } last[SQ_TRACKS];
    /* one undo: a track as it was before a recording run, a clear, a fill (undo_t 0xFF: none); or, undo_t SQ_UNDO_PAT,
     * the whole pattern before it was cleared, in *pundo (the caller's: 0, no undo for a pattern's clear) */
    sq_track_t undo;
    uint8_t undo_t;
    uint8_t undo_b;                            /* .. and with it T3, in undo3 (a chord track's recording run: the
                                                * chords' bass went into T3) */
    sq_track_t undo3;
    sq_pat_t *pundo;
    uint32_t played;                           /* hits (diagnostics) */
} cr_seq_t;

void cr_seq_init(cr_seq_t *s);
void cr_seq_seed(cr_seq_t *s, uint32_t seed);  /* the chance rolls (the host tests: the same seed, the same passes) */
void cr_seq_pat_init(sq_pat_t *p);            /* an empty pattern: 16 steps a track, a bar each (the drums: 1/16),
                                               * swing 50 */
uint32_t cr_seq_step_ticks(uint32_t speed);    /* a step's ticks at a speed (SQ_NSPEED) */

/* the clock (the audio ISR, after cr_tick) and MIDI Clock In, as cr_loop.c's */
void cr_seq_tick(cr_seq_t *s, cr_t *c, uint32_t now_ms);
int  cr_seq_clock_pulse(cr_seq_t *s, uint32_t src, uint32_t now_ms);
void cr_seq_clock_start(cr_seq_t *s, uint32_t now_ms);
void cr_seq_clock_idle(cr_seq_t *s, uint32_t now_ms);
void cr_seq_ext_off(cr_seq_t *s);

/* the transport. PLAY stopped: from step 1 (step entry armed: the count-in if on, then playing and recording live);
 * playing: stop. REC stopped: step entry on / off; playing: live recording on / off. Each returns what it did */
enum { SQ_DID_NOTHING, SQ_DID_PLAY, SQ_DID_STOP, SQ_DID_COUNTIN, SQ_DID_STEP, SQ_DID_STEP_DONE, SQ_DID_REC,
       SQ_DID_REC_DONE, SQ_DID_UNDO };
int  cr_seq_play(cr_seq_t *s, cr_t *c);
int  cr_seq_rec(cr_seq_t *s, cr_t *c);
int  cr_seq_undo(cr_seq_t *s);                 /* REC held: the track back as it was (once) */
void cr_seq_stop(cr_seq_t *s, cr_t *c);
void cr_seq_panic(cr_seq_t *s);                /* after cr_panic: stopped, the steps kept */
enum { SQ_STEP_KEYSUP, SQ_STEP_REST, SQ_STEP_BACK };
void cr_seq_step(cr_seq_t *s, int op);         /* step entry: every key up (the cursor moves on after a chord), OCT+, OCT- */

/* patterns: load now (stops) / queue (playing: at the next bar; else now); p = 0: an empty pattern */
void cr_seq_set(cr_seq_t *s, cr_t *c, const sq_pat_t *p);
void cr_seq_queue(cr_seq_t *s, cr_t *c, const sq_pat_t *p);

/* what is played: cr_out_t.gesture's body (the chord tracks and the bass), and a drum key (T5's lanes, played here
 * too). Recorded as the transport says: live at the nearest step, step entry at the cursor, into the held steps */
void cr_seq_gesture(cr_seq_t *s, uint32_t gid, int16_t root, uint8_t q, uint8_t ext, uint8_t vel, int on);
/* .. with the bass the chord sounds (cr_t.gest_bass, -1 none): while T1 or T2 is played into (recording, or a held
 * step), T3 takes it at the same place, as it takes a bass-side key (Split Bass), when T3 is empty or holds that
 * track's line; a line of another source in T3 is kept, the bass dropped (SQ_TF_SRC, cr_seq_bass_other) */
void cr_seq_gesture_b(cr_seq_t *s, uint32_t gid, int16_t root, uint8_t q, uint8_t ext, uint8_t vel, int on, int bass);
void cr_seq_drum(cr_seq_t *s, uint32_t lane, uint8_t vel);
/* the drum machine's hits (heard already: cr_drum.c crd_beat_step) written into T4 while it is selected and records
 * live (0.47-seq.10, the owner: REC takes the beat the drum machine plays): lanes as T4's, acc the accented ones, at
 * the nearest step as a drum key's */
void cr_seq_beat_rec(cr_seq_t *s, uint32_t lanes, uint32_t acc);
#if CR_NLANE > 1
/* T3 holds a line that is not chord track t's (played on T3, or the other chord track's): t's chords leave it as it
 * is (0.46-seq.8, the owner: "T3 protégée"), and its keys sound no bass (cr_seq_keys) */
int  cr_seq_bass_other(const cr_seq_t *s, uint32_t t);
void cr_seq_keys(const cr_seq_t *s, cr_t *c);   /* the keys' bass as the selected track and T3 say (each tick, a select) */
#endif

/* editing the open pattern (the GRID). A tap: an empty step takes what was last played on the track, a full one
 * empties (T5: the lane toggles in the step). Returns 1 when the step holds something after it */
int  cr_seq_tap(cr_seq_t *s, uint32_t t, uint32_t k, uint32_t lane);
void cr_seq_clear(cr_seq_t *s, uint32_t t);    /* a track's steps (undo keeps them) */
#define SQ_UNDO_PAT 0xFEu
void cr_seq_clear_all(cr_seq_t *s);            /* the open pattern emptied, its settings too (undo: *pundo keeps it) */
void cr_seq_keep(cr_seq_t *s, uint32_t t);     /* the undo copy of track t, before an edit that replaces it (a fill) */
void cr_seq_changed(cr_seq_t *s);              /* a step or a setting was edited in place: dirty, gen */

/* the playhead (the screens): track t's step (0 stopped); bar 1.. and beat 1.. since PLAY */
uint32_t cr_seq_pos(const cr_seq_t *s, uint32_t t);
void cr_seq_where(const cr_seq_t *s, uint32_t *bar, uint32_t *beat);

/* the record (docs/SEQUENCER.md "Data"): little-endian; unpack checks every field and refuses a bad record (0) */
#define SQ_MAGIC 0x31535243u                  /* "CRS1" */
#define SQ_PACK_MAX 1796u                     /* the longest record read: versions 1 and 2's five tracks (an object
                                               * keeps an older pattern's record as it was until it is saved again) */
#define SQ_PACK_OUT 1400u                     /* the longest cr_seq_pack writes (versions 3 and 4: four tracks) */
uint32_t cr_seq_pack(const sq_pat_t *p, uint8_t *out);
int cr_seq_unpack(sq_pat_t *p, const uint8_t *in, uint32_t n);

#endif
