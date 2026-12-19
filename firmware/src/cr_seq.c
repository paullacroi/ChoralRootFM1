/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca) */
/* ChoralRoot FM-1: the step sequencer (cr_seq.h, docs/SEQUENCER.md).
 *
 * Each track keeps the step it is on (k) and the ticks into it (tk), advanced one tempo tick at a time: no division
 * per tick but the swing's. A step plays at its first tick (an odd step: later by the swing's share of it); its
 * condition and chance as the loop editor's (cr_loop.c crl_cond, crl_chance: the same tables); a chord on a loop voice
 * (cr_loop_event_v), released after its length, a ratchet striking it again (cr_loop.c crl_play_ev, crl_offs: the
 * same rules); the drums' lanes ORed into dhit for the audio block. The pattern queued is taken at the bar's first
 * tick, where every track restarts. The clock is cr_loop.c's (cr_loop_tick, cr_loop_ext_pulse, cr_loop_clock_*) */
#include "cr_seq.h"

static const uint16_t SQ_ST[SQ_NSPEED] = {384, 192, 128, 96, 64, 48, 32, 24, 16, 12};
static const uint8_t SQ_SPEED_V1[7] = {1, 3, 5, 6, 7, 8, 9};   /* record version 1's speeds (x1/8 .. x2 of a
                                                                 * sixteenth) as these: the same ticks */

static void sq_zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--) *b++ = 0;
}
static void sq_copy(void *d, const void *s, uint32_t n)
{
    uint8_t *a = (uint8_t *)d;
    const uint8_t *b = (const uint8_t *)s;
    while (n--) *a++ = *b++;
}
static uint32_t sq_xs(uint32_t x)                  /* xorshift32 (cr_engine.c crx_rand's) */
{
    if (!x) x = 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return x;
}

uint32_t cr_seq_step_ticks(uint32_t speed) { return SQ_ST[speed < SQ_NSPEED ? speed : SQ_SPEED_16]; }
static int sq_has(const sq_track_t *tr)            /* the track holds a step */
{
    uint32_t k;
    for (k = 0; k < SQ_STEPS; k++)
        if (tr->s[k].vel) return 1;
    return 0;
}
static uint32_t sq_bar(const cr_seq_t *s) { return s->sig == CRL_SIG_44 ? 4u * SQ_PPQN : 3u * SQ_PPQN; }
static uint32_t sq_beat(const cr_seq_t *s) { return s->sig == CRL_SIG_68 ? SQ_PPQN / 2u : SQ_PPQN; }

void cr_seq_pat_init(sq_pat_t *p)
{
    uint32_t t;
    sq_zero(p, sizeof *p);
    for (t = 0; t < SQ_TRACKS; t++) {
        p->t[t].len = 16;
        p->t[t].speed = SQ_SPEED_NEW(t);
        p->t[t].swing = SQ_SWING_MIN;
    }
    p->swing = SQ_SWING_MIN;
}

void cr_seq_seed(cr_seq_t *s, uint32_t seed)
{
    uint32_t t;
    for (t = 0; t < SQ_TRACKS; t++) s->ts[t].rnd = sq_xs(seed + (t + 1u) * 0x9E3779B1u);
}

void cr_seq_init(cr_seq_t *s)
{
    uint32_t t;
    sq_zero(s, sizeof *s);
    cr_seq_pat_init(&s->p);
    s->count_in = 1;
    s->level = 100;
    s->metro_vol = 70;
    s->undo_t = 0xFF;
    cr_seq_seed(s, 0x2545F491u);
    for (t = 0; t < SQ_TRACKS; t++) {                /* before anything is played: C major, C2, the kick */
        s->last[t].root = (uint8_t)(t < SQ_T_BASS ? 60u : t == SQ_T_BASS ? 36u : 1u << SQ_KICK);
        s->last[t].qx = (uint8_t)(t < SQ_T_BASS ? CR_Q_MAJ << 4 : 0u);
        s->last[t].vel = 100;
    }
}

void cr_seq_changed(cr_seq_t *s)
{
    s->dirty = 1;
    s->gen++;
}

/* ------------------------------------------------------------ playback --- */
/* a step's condition on its track's pass, and its chance roll: cr_loop.c crl_cond and crl_chance, per track */
static int sq_cond(uint32_t pass12, uint32_t pass_n, uint32_t cd)
{
    static const uint16_t M[10] = {0xFFFu, 0x555u, 0xAAAu, 0x249u, 0x492u, 0x924u, 0x111u, 0x222u, 0x444u, 0x888u};
    if (cd < 10u) return (M[cd] >> pass12) & 1u;
    return cd == CRL_C_FIRST ? !pass_n : pass_n != 0;
}
static int sq_chance(uint32_t rnd, uint32_t ch, uint32_t k)
{
    static const uint8_t T[8] = {255, 230, 192, 154, 128, 102, 64, 26};   /* CRL_CHANCE_PCT of 256 */
    uint32_t x = rnd + (k + 1u) * 0x9E3779B1u;
    x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u;
    return (x >> 24) < T[ch & 7u];
}

static void sq_voices_off(cr_seq_t *s, cr_t *c)
{
    int lv;
    for (lv = 0; lv < CR_MAX_LOOPV; lv++)
        if (s->pv[lv].used) {
            cr_loop_event(c, lv, 0, 0, 0, 0, 0);
            s->pv[lv].used = 0;
        }
    s->dr.hits = 0;
}

static void sq_hit(cr_seq_t *s, cr_t *c, int lv)    /* voice lv sounds its chord (a ratchet: again) */
{
    uint32_t qx = s->pv[lv].qx;
#if CR_NLANE > 1
#define SQ_LEV(r, q, x) cr_loop_event_vl(c, lv, r, q, x, s->pv[lv].vel, 1, s->pv[lv].voic, s->pv[lv].lane, s->pv[lv].nob)
#else
#define SQ_LEV(r, q, x) cr_loop_event_v(c, lv, r, q, x, s->pv[lv].vel, 1, s->pv[lv].voic)
#endif
    if (CRL_EV_PROG(qx))                             /* a progression's chord: its reference (cr_loop.h CRL_Q_PROG0) */
        SQ_LEV(CRL_PROG_REF(s->pv[lv].root, qx), CR_Q_PROG, (uint8_t)(qx & 15u));
    else
        SQ_LEV(s->pv[lv].root, (uint8_t)(qx >> 4), (uint8_t)(!(qx & 0xF0u) && (qx & CRL_X_BASS) ? CR_GX_BASS : qx & 15u));
#undef SQ_LEV
    s->pv[lv].used = 1;
    s->pv[lv].off = s->rt + (s->pv[lv].hits ? s->pv[lv].gate : s->pv[lv].last);
    s->played++;
}

/* the voices' ends, a ratchet's next hit (cr_loop.c crl_offs), T5's ratchet */
static void sq_offs(cr_seq_t *s, cr_t *c)
{
    int lv;
    for (lv = 0; lv < CR_MAX_LOOPV; lv++) {
        if (!s->pv[lv].used) continue;
        if (s->pv[lv].used == 2u) {
            if ((int32_t)(s->rt - s->pv[lv].off) >= 0) sq_hit(s, c, lv);
            continue;
        }
        if (!cr_loop_busy(c, lv)) s->pv[lv].used = 0;            /* (a panic took it) */
        else if ((int32_t)(s->rt - s->pv[lv].off) >= 0) {
            cr_loop_event(c, lv, 0, 0, 0, 0, 0);
            s->pv[lv].used = 0;
            if (s->pv[lv].hits) {
                s->pv[lv].hits--;
                if (s->pv[lv].gate >= s->pv[lv].slice) sq_hit(s, c, lv);
                else {
                    s->pv[lv].used = 2;
                    s->pv[lv].off += (uint32_t)s->pv[lv].slice - s->pv[lv].gate;
                }
            }
        }
    }
    if (s->dr.hits && (int32_t)(s->rt - s->dr.next) >= 0) {
        s->dhit |= s->dr.lanes;
        s->dacc |= s->dr.acc;
        s->dr.hits--;
        s->dr.next += s->dr.slice;
    }
}

/* a chord moved by the pattern's transpose: a note clamped, a progression's chord within -7 .. +7 (cr_loop.c
 * crl_ev_chord's packing) */
static void sq_tr(uint8_t *root, uint8_t *qx, int tr)
{
    if (!tr) return;
    if (CRL_EV_PROG(*qx)) {
        int t = CRL_PROG_T(*root, *qx) + tr;
        uint32_t i = *root % 48u, u;
        while (t > 7) t -= 12;
        while (t < -7) t += 12;
        u = (uint32_t)(t + 7);
        *root = (uint8_t)(i + 48u * (u / 3u));
        *qx = (uint8_t)((CRL_Q_PROG0 + u % 3u) << 4 | (*qx & 15u));
    } else {
        int r = *root + tr;
        *root = (uint8_t)(r < 0 ? 0 : r > 127 ? 127 : r);
    }
}

/* track t's step k is due at this tick (an odd step: the track's swing's share later, on tracks of eighths or shorter:
 * a slower track's every other step is not swung) */
static void sq_fire(cr_seq_t *s, cr_t *c, uint32_t t)
{
    const sq_track_t *tr = &s->p.t[t];
    const sq_step_t *e;
    uint32_t k = s->ts[t].k, st = cr_seq_step_ticks(tr->speed), at = 0, a, b, n, sl, vel, dur, g;
    int lv, best = -1;
    if ((k & 1u) && tr->swing > SQ_SWING_MIN && st <= CRL_PPQN / 2u)
        at = (uint32_t)(tr->swing - SQ_SWING_MIN) * 2u * st / 100u;
    if (s->ts[t].tk != at) return;
    if (s->ts[t].skip == k + 1u) {                   /* written live just before: heard as played */
        s->ts[t].skip = 0;
        return;
    }
    e = &tr->s[k];
    if ((tr->flags & SQ_TF_MUTE) || !e->vel) return;
    a = e->st0;
    b = e->st1;
    if ((a >> 2) && !sq_cond(s->ts[t].pass12, s->ts[t].pass_n, a >> 2)) return;
    if ((b >> 5) && !sq_chance(s->ts[t].rnd, b >> 5, k)) return;
    vel = (uint32_t)e->vel * s->level / 100u;
    if (!vel) return;
    n = a & 3u;
    sl = st / (n + 1u);
    if (t == SQ_T_DRUM) {
        s->dhit |= (uint8_t)(e->root & 31u);
        if (e->vel >= SQ_ACCENT) s->dacc |= (uint8_t)(e->root & 31u);
        s->dr.hits = (uint8_t)n;
        s->dr.slice = (uint16_t)sl;
        s->dr.next = s->rt + sl;
        s->dr.lanes = (uint8_t)(e->root & 31u);
        s->dr.acc = (uint8_t)(e->vel >= SQ_ACCENT ? e->root & 31u : 0u);
        s->played++;
        return;
    }
    for (lv = 0; lv < CR_MAX_LOOPV; lv++)
        if (!s->pv[lv].used) { best = lv; break; }
    if (best < 0)                                   /* all busy: the one that would end first */
        for (lv = 0; lv < CR_MAX_LOOPV; lv++)
            if (best < 0 || (int32_t)(s->pv[lv].off - s->pv[best].off) < 0) best = lv;
    s->pv[best].root = e->root;
    s->pv[best].qx = (uint8_t)(t == SQ_T_BASS ? CRL_X_BASS : e->qx);
#if CR_NLANE > 1
    s->pv[best].lane = (uint8_t)(t == SQ_T_LANE1);
    s->pv[best].nob = (uint8_t)(t < SQ_T_BASS && sq_has(&s->p.t[SQ_T_BASS]));   /* (T3 holds the bass line: the
                                                     * chords play without theirs, the owner: "cela revient à désactiver
                                                     * ENV sur T1 et T2") */
#endif
    sq_tr(&s->pv[best].root, &s->pv[best].qx, s->p.transpose);
    s->pv[best].vel = (uint8_t)vel;
    s->pv[best].voic = (int8_t)(t < SQ_T_BASS && (b & 31u) && (b & 31u) < CRL_NVOIC ? (int)(b & 31u) - 13
                                                                                      : CR_VOIC_FOLLOW);
    s->pv[best].hits = (uint8_t)n;
    s->pv[best].slice = (uint16_t)sl;
    dur = (uint32_t)e->len * st / 4u;
    if (!dur) dur = 1;
    if (n) {                                         /* the hits before the last: <= a slice; the last: the rest */
        g = dur >= st ? sl : sl * dur / st;
        if (!g) g = 1;
        s->pv[best].gate = (uint16_t)g;
        dur = dur > st ? dur - n * sl : g;
    }
    s->pv[best].last = (uint16_t)dur;
    sq_hit(s, c, best);
}

static void sq_restart(cr_seq_t *s)                /* every track at step 1, its first pass */
{
    uint32_t t;
    for (t = 0; t < SQ_TRACKS; t++) {
        s->ts[t].k = s->ts[t].tk = s->ts[t].pass12 = s->ts[t].pass_n = s->ts[t].skip = 0;
        s->ts[t].rnd = sq_xs(s->ts[t].rnd ^ s->rt * 0x9E3779B1u);
    }
    s->bt = 0;
}

static void sq_adv(cr_seq_t *s, uint32_t t)        /* one tick of track t */
{
    const sq_track_t *tr = &s->p.t[t];
    if (++s->ts[t].tk < cr_seq_step_ticks(tr->speed)) return;
    s->ts[t].tk = 0;
    if (++s->ts[t].k < tr->len) return;
    s->ts[t].k = 0;                                  /* the track's next pass */
    s->ts[t].pass12 = (uint8_t)(s->ts[t].pass12 >= 11u ? 0u : s->ts[t].pass12 + 1u);
    s->ts[t].pass_n = 1;
    s->ts[t].rnd = sq_xs(s->ts[t].rnd);
}

static void sq_close_open(cr_seq_t *s);

static void sq_take_next(cr_seq_t *s)
{
    sq_close_open(s);
    if (s->next) sq_copy(&s->p, s->next, sizeof s->p);
    else cr_seq_pat_init(&s->p);
    s->next = 0;
    s->next_on = 0;
    s->dirty = 0;
    s->loads++;
    s->undo_t = 0xFF;                                /* (another pattern's track) */
    s->gen++;
}

static void sq_start(cr_seq_t *s, cr_t *c)
{
    uint32_t t;
    s->state = SQ_PLAYING;
    s->bars = 0;
    sq_restart(s);
    for (t = 0; t < SQ_TRACKS; t++) sq_fire(s, c, t);
    if (s->metro) s->click = 2;
    s->bpos = 1;
}

/* one tempo tick (adv 0: the clock's first call) */
static void sq_tick1(cr_seq_t *s, cr_t *c, int adv)
{
    uint32_t bar = sq_bar(s), beat = sq_beat(s), t, rel = 0;
    int on = 0;
    if (adv) s->rt++;
    sq_offs(s, c);
    if (s->state == SQ_COUNTIN && s->rt - s->cin0 >= bar) {
        sq_start(s, c);
        s->rec = SQ_REC_LIVE;
        return;
    }
    if (s->state == SQ_PLAYING) {
        if (adv) {
            if (++s->bt >= bar) {
                s->bt = 0;
                s->bars++;
            }
            if (!s->bt && s->next_on) {
                sq_take_next(s);
                sq_restart(s);
            } else {
                for (t = 0; t < SQ_TRACKS; t++) sq_adv(s, t);
            }
        }
        for (t = 0; t < SQ_TRACKS; t++) sq_fire(s, c, t);
        if (s->bt % beat == 0u) s->bpos = (uint8_t)(s->bt / beat + 1u);
    }
    if (s->state == SQ_COUNTIN) { rel = s->rt - s->cin0; on = 1; }
    else if (s->metro) { rel = s->state == SQ_PLAYING ? s->bt : s->rt - s->met0; on = 1; }
    if (on && rel % beat == 0u) {
        s->click = rel % bar == 0u ? 2u : 1u;
        if (s->state != SQ_PLAYING) s->bpos = (uint8_t)((rel % bar) / beat + 1u);
    }
    if (!on && s->state != SQ_PLAYING) s->bpos = 0;
    if (s->drums) {                                  /* the drum machine: a 32nd's step of the bar, on the click's grid */
        rel = s->state == SQ_PLAYING ? s->bt : s->state == SQ_COUNTIN ? s->rt - s->cin0 : s->rt - s->met0;
        if (rel % (CRL_PPQN / 8u) == 0u) s->dstep = (uint8_t)((rel % bar) / (CRL_PPQN / 8u) + 1u);
    }
}

/* ----------------------------------------------------------- the clock --- */
/* cr_loop.c cr_loop_tick and its MIDI Clock In, unchanged but for the names (docs there) */
void cr_seq_tick(cr_seq_t *s, cr_t *c, uint32_t now_ms)
{
    uint32_t dms, bpm = c->bpm ? c->bpm : 120u;
#if CR_NLANE > 1
    cr_seq_keys(s, c);                               /* (T3 changes as it is recorded, cleared, undone, loaded) */
#endif
    if (!s->clk_on) {
        s->clk_on = 1;
        s->last_ms = now_ms;
        sq_tick1(s, c, 0);
        return;
    }
    dms = now_ms - s->last_ms;
    s->last_ms = now_ms;
    if (dms > 1000u) dms = 1000u;
    s->acc += dms * bpm * SQ_PPQN;
    while (s->acc >= 60000u) {
        if (s->ext_on && (int32_t)(s->rt - s->ext_rt) >= (int32_t)(SQ_PPQN / 24u - 1u)) {
            s->acc = 0;                              /* ahead of the master: wait for its next pulse */
            break;
        }
        s->acc -= 60000u;
        sq_tick1(s, c, 1);
    }
    while (s->ext_on && (int32_t)(s->ext_rt - s->rt) > 0)
        sq_tick1(s, c, 1);                          /* behind the master: to its pulse now */
}

static void sq_ext_pulse(cr_seq_t *s)
{
    if (!s->ext_on) {
        s->ext_on = 1;
        s->ext_rt = s->rt;
    } else if (s->ext_first) {
        s->ext_first = 0;
    } else {
        s->ext_rt += SQ_PPQN / 24u;
    }
}

void cr_seq_ext_off(cr_seq_t *s) { s->ext_on = 0; s->ext_src = 0; s->ext_first = 0; }

int cr_seq_clock_pulse(cr_seq_t *s, uint32_t src, uint32_t now_ms)
{
    if (s->ext_on && s->ext_src && src != s->ext_src)
        return 0;
    s->ext_src = (uint8_t)src;
    s->ext_ms = now_ms;
    sq_ext_pulse(s);
    return 1;
}

void cr_seq_clock_start(cr_seq_t *s, uint32_t now_ms)
{
    s->ext_on = 1;
    s->ext_first = 1;
    s->ext_rt = s->rt;
    s->ext_ms = now_ms;
}

void cr_seq_clock_idle(cr_seq_t *s, uint32_t now_ms)
{
    if (s->ext_on && now_ms - s->ext_ms > CRL_EXT_HOLD_MS)
        cr_seq_ext_off(s);
}

/* ------------------------------------------------------------- editing --- */
static void sq_empty(sq_step_t *e) { sq_zero(e, sizeof *e); }

/* what is played into step k of track t: a chord (a note, lanes); len 0 keeps the step's length (an empty one: a step) */
static void sq_put(cr_seq_t *s, uint32_t t, uint32_t k, uint8_t root, uint8_t qx, uint8_t vel, uint32_t len)
{
    sq_step_t *e = &s->p.t[t].s[k];
    if (!e->vel) {
        sq_empty(e);
        e->len = 4;
    }
    e->root = root;
    e->qx = qx;
    e->vel = (uint8_t)(vel ? (vel > 127u ? 127u : vel) : 1u);
    if (len) e->len = (uint8_t)(len > 255u ? 255u : len);
    cr_seq_changed(s);
}

void cr_seq_keep(cr_seq_t *s, uint32_t t)
{
    if (t >= SQ_TRACKS) return;
    sq_copy(&s->undo, &s->p.t[t], sizeof s->undo);
    s->undo_t = (uint8_t)t;
    s->undo_b = 0;
}
static void sq_keep_rec(cr_seq_t *s)                /* before a recording run: the track, and T3 with a chord track's
                                                     * (the chords' bass may go there) */
{
    cr_seq_keep(s, s->sel);
    if (s->sel < SQ_T_BASS) {
        sq_copy(&s->undo3, &s->p.t[SQ_T_BASS], sizeof s->undo3);
        s->undo_b = 1;
    }
}

int cr_seq_undo(cr_seq_t *s)                        /* the track and its copy swap: REC held again redoes */
{
    sq_track_t tmp;
    if (s->undo_t == SQ_UNDO_PAT && s->pundo) {     /* the pattern and its copy swap, byte by byte (no 1.9 KB on
                                                     * the ISR's stack) */
        uint8_t *a = (uint8_t *)&s->p, *b = (uint8_t *)s->pundo, x;
        uint32_t i;
        for (i = 0; i < sizeof s->p; i++) { x = a[i]; a[i] = b[i]; b[i] = x; }
        cr_seq_changed(s);
        return SQ_DID_UNDO;
    }
    if (s->undo_t >= SQ_TRACKS) return SQ_DID_NOTHING;
    sq_copy(&tmp, &s->p.t[s->undo_t], sizeof tmp);
    sq_copy(&s->p.t[s->undo_t], &s->undo, sizeof tmp);
    sq_copy(&s->undo, &tmp, sizeof tmp);
    if (s->undo_b) {                                 /* (T3 as it was before the chords' bass went in) */
        sq_copy(&tmp, &s->p.t[SQ_T_BASS], sizeof tmp);
        sq_copy(&s->p.t[SQ_T_BASS], &s->undo3, sizeof tmp);
        sq_copy(&s->undo3, &tmp, sizeof tmp);
    }
    cr_seq_changed(s);
    return SQ_DID_UNDO;
}

void cr_seq_clear(cr_seq_t *s, uint32_t t)
{
    if (t >= SQ_TRACKS) return;
    cr_seq_keep(s, t);
    sq_zero(s->p.t[t].s, sizeof s->p.t[t].s);
    if (t == SQ_T_BASS) s->p.t[t].flags &= (uint8_t)~SQ_TF_SRC;   /* (nobody's line now) */
    cr_seq_changed(s);
}

void cr_seq_clear_all(cr_seq_t *s)
{
    if (s->pundo) {
        sq_copy(s->pundo, &s->p, sizeof s->p);
        s->undo_t = SQ_UNDO_PAT;
    } else {
        s->undo_t = 0xFF;                            /* (a track's copy would not fit the empty pattern) */
    }
    s->undo_b = 0;
    cr_seq_pat_init(&s->p);
    cr_seq_changed(s);
}

int cr_seq_tap(cr_seq_t *s, uint32_t t, uint32_t k, uint32_t lane)
{
    sq_step_t *e;
    if (t >= SQ_TRACKS || k >= SQ_STEPS) return 0;
    e = &s->p.t[t].s[k];
    if (t == SQ_T_BASS && !sq_has(&s->p.t[t]))
        s->p.t[t].flags &= (uint8_t)~SQ_TF_SRC;      /* (an empty T3 written on by hand: nobody's line) */
    if (t == SQ_T_DRUM) {
        uint8_t b = (uint8_t)(1u << (lane < SQ_NLANE ? lane : 0u));
        if (!e->vel) sq_put(s, t, k, b, 0, s->last[t].vel, 0);
        else if (!(e->root ^= b)) sq_empty(e);
    } else if (e->vel) {
        sq_empty(e);
    } else {
        sq_put(s, t, k, s->last[t].root, s->last[t].qx, s->last[t].vel, 0);
    }
    cr_seq_changed(s);
    return e->vel != 0;
}

/* ------------------------------------------------------------ recording --- */
/* the step nearest the playhead on track t (live): the one it is in, or the next past its middle */
static uint32_t sq_near(const cr_seq_t *s, uint32_t t)
{
    uint32_t k = s->ts[t].k, len = s->p.t[t].len;
    if (2u * s->ts[t].tk >= cr_seq_step_ticks(s->p.t[t].speed)) k = k + 1u < len ? k + 1u : 0u;
    return k;
}

static int sq_ahead(const cr_seq_t *s, uint32_t t, uint32_t k) { return k != s->ts[t].k; }

static uint32_t sq_quarters(const cr_seq_t *s, uint32_t t, uint32_t k, uint32_t ticks)
{
    uint32_t st = cr_seq_step_ticks(s->p.t[t].speed), q = (ticks * 4u + st / 2u) / st,
             most = (s->p.t[t].len > k ? s->p.t[t].len - k : 1u) * 4u;   /* (cut at the track's end) */
    if (!q) q = 1;
    return q > most ? most : q > 255u ? 255u : q;
}

/* the gestures open while recording end where they are (a stop, REC off, a pattern taken) */
static void sq_close_open(cr_seq_t *s)
{
    uint32_t i, t;
    for (i = 0; i < 4u; i++) {
        if (!s->open[i].used) continue;
        s->open[i].used = 0;
        t = s->open[i].t;
        if (s->open[i].k != 0xFFu && t < SQ_T_DRUM && s->p.t[t].s[s->open[i].k].vel)
            s->p.t[t].s[s->open[i].k].len = (uint8_t)sq_quarters(s, t, s->open[i].k, s->rt - s->open[i].t0);
        if (s->open[i].kb != 0xFFu && s->p.t[SQ_T_BASS].s[s->open[i].kb].vel)   /* (the chord's bass in T3) */
            s->p.t[SQ_T_BASS].s[s->open[i].kb].len =
                (uint8_t)sq_quarters(s, SQ_T_BASS, s->open[i].kb, s->rt - s->open[i].t0);
    }
}

/* a chord as a step keeps it: cr_loop.c crl_ev_chord (a progression's reference packed above the qualities) */
typedef char sq_prog_q[CRL_Q_PROG0 == CR_Q_COUNT && CR_Q_PROG == CR_Q_COUNT ? 1 : -1];
static void sq_chord(uint8_t *root, uint8_t *qx, int16_t r, uint8_t q, uint8_t ext)
{
    if (q == CR_Q_PROG) {
        int t = CR_PROG_TR(r);
        uint32_t i = CR_PROG_KEY(r) % 48u, u;
        while (t > 7) t -= 12;
        while (t < -7) t += 12;
        u = (uint32_t)(t + 7);
        *root = (uint8_t)(i + 48u * (u / 3u));
        *qx = (uint8_t)((CRL_Q_PROG0 + u % 3u) << 4 | (ext & 15u));
        return;
    }
    if (q >= CR_Q_COUNT) q = 0;
    *root = (uint8_t)(r < 0 ? 0 : r > 127 ? 127 : r);
    *qx = (uint8_t)(q << 4 | (q ? ext & 15u : 0u));
}

/* what is played into track t: the GRID's held steps, step entry's cursor, live the step kl (0xFF: not live; its
 * length at the gesture's end) */
static void sq_write(cr_seq_t *s, uint32_t t, uint32_t slot, uint32_t kl, uint8_t root, uint8_t qx, uint8_t vel, int end)
{
    uint32_t k;
    uint64_t h = s->held;
    for (k = 0; h && k < SQ_STEPS; k++, h >>= 1)    /* the GRID's held steps */
        if (h & 1u) sq_put(s, t, k, root, qx, vel, 0);
    if (s->rec == SQ_REC_STEP && s->state == SQ_STOPPED && s->cur < SQ_STEPS) {
        sq_put(s, t, s->cur, root, qx, vel, 0);
        s->cur_w = 1;
    }
    if (kl != 0xFFu)                                /* live: the step it went to, its length at the end */
        sq_put(s, t, kl, root, qx, vel, end ? sq_quarters(s, t, kl, s->rt - s->open[slot].t0) : 4u);
}

/* something played goes somewhere: a held step, step entry, or recording live while playing */
static int sq_takes(const cr_seq_t *s)
{
    return s->held || (s->rec == SQ_REC_STEP && s->state == SQ_STOPPED && s->cur < SQ_STEPS) ||
           (s->rec == SQ_REC_LIVE && s->state == SQ_PLAYING);
}

#if CR_NLANE > 1
int cr_seq_bass_other(const cr_seq_t *s, uint32_t t)
{
    const sq_track_t *b = &s->p.t[SQ_T_BASS];
    return t < SQ_T_BASS && sq_has(b) && (b->flags & SQ_TF_SRC) != SQ_SRC_OF(t);
}
void cr_seq_keys(const cr_seq_t *s, cr_t *c) { cr_set_key_nobass(c, cr_seq_bass_other(s, s->sel)); }
#endif

/* T3 about to take track t's bass line: 1 when it may. An empty T3 becomes t's line, t's own is added to; a line of
 * another source (played on T3, or the other chord track's) is kept, the bass dropped (0.46-seq.8, the owner: "T3
 * protégée"; 0.46-seq.5 replaced it: "l'enregistrement de T2 vient écraser l'enregistrement de T3 fait via T1") */
static int sq_bass_from(cr_seq_t *s, uint32_t t)
{
    sq_track_t *b = &s->p.t[SQ_T_BASS];
    if (sq_has(b) && (b->flags & SQ_TF_SRC) != SQ_SRC_OF(t)) return 0;
    if ((b->flags & SQ_TF_SRC) != SQ_SRC_OF(t)) {
        b->flags = (uint8_t)((b->flags & ~SQ_TF_SRC) | SQ_SRC_OF(t));
        cr_seq_changed(s);
    }
    return 1;
}

void cr_seq_gesture(cr_seq_t *s, uint32_t gid, int16_t root, uint8_t q, uint8_t ext, uint8_t vel, int on)
{
    cr_seq_gesture_b(s, gid, root, q, ext, vel, on, -1);
}

void cr_seq_gesture_b(cr_seq_t *s, uint32_t gid, int16_t root, uint8_t q, uint8_t ext, uint8_t vel, int on, int bass)
{
    uint32_t t = s->sel, i, slot = 4u, cw = 1, live;
    uint8_t r = 0, qx = 0;
    if (t >= SQ_T_DRUM) return;
    if (t == SQ_T_BASS) {
        if (q == CR_Q_PROG) return;                  /* (a progression's chord has no note to give the bass) */
        r = (uint8_t)(root < 0 ? 0 : root > 127 ? 127 : root);
        bass = -1;
    } else if (ext & CR_GX_BASS) {                   /* a bass-side key (Split Bass) while T1 / T2 is played into:
                                                     * T3's, as the chords' bass */
        cw = 0;
        bass = root < 0 ? 0 : root > 127 ? 127 : root;
    } else {
        sq_chord(&r, &qx, root, q, ext);
    }
    if (on == 1) {
        if (!sq_takes(s)) bass = -1;                 /* (only played: T3 is left as it is) */
        if (bass >= 0 && !sq_bass_from(s, t)) bass = -1;   /* (T3 holds another line: kept) */
        if (!cw && bass < 0) return;
        if (t == SQ_T_BASS && sq_takes(s) && !sq_has(&s->p.t[t]))
            s->p.t[t].flags &= (uint8_t)~SQ_TF_SRC;  /* (an empty T3 played into on T3: nobody's line) */
        for (i = 0; i < 4u; i++)
            if (!s->open[i].used) { slot = i; break; }
        if (slot == 4u) slot = 3u;                   /* (more than four held: the last one's slot) */
        s->open[slot].used = 1;
        s->open[slot].gid = gid;
        s->open[slot].t0 = s->rt;
        s->open[slot].k = s->open[slot].kb = 0xFF;
        s->open[slot].t = (uint8_t)t;
        s->open[slot].cw = (uint8_t)cw;
        s->open[slot].bn = (uint8_t)(bass >= 0 ? bass : 0xFF);
        live = s->rec == SQ_REC_LIVE && s->state == SQ_PLAYING;
        if (live && cw) {
            uint32_t k = sq_near(s, t);
            s->open[slot].k = (uint8_t)k;
            if (sq_ahead(s, t, k)) s->ts[t].skip = (uint8_t)(k + 1u);
        }
        if (live && bass >= 0) {
            uint32_t k = sq_near(s, SQ_T_BASS);
            s->open[slot].kb = (uint8_t)k;
            if (sq_ahead(s, SQ_T_BASS, k)) s->ts[SQ_T_BASS].skip = (uint8_t)(k + 1u);
        }
    } else {
        for (i = 0; i < 4u; i++)
            if (s->open[i].used && s->open[i].gid == gid) { slot = i; break; }
        if (slot == 4u) return;                      /* (begun before: a latched chord's end after its key-up) */
        if (s->open[slot].t != t) {                  /* (another track selected since: it ends there) */
            s->open[slot].used = 0;
            return;
        }
        cw = s->open[slot].cw;
        bass = s->open[slot].bn != 0xFFu ? s->open[slot].bn : -1;
    }
    if (cw) {
        s->last[t].root = r;
        s->last[t].qx = qx;
        s->last[t].vel = vel;
        sq_write(s, t, slot, s->open[slot].k, r, qx, vel, on != 1);
    }
    if (bass >= 0) {                                 /* the chord's bass: T3 at the same place (live: T3's nearest) */
        s->last[SQ_T_BASS].root = (uint8_t)bass;
        s->last[SQ_T_BASS].qx = 0;
        s->last[SQ_T_BASS].vel = vel;
        sq_write(s, SQ_T_BASS, slot, s->open[slot].kb, (uint8_t)bass, 0, vel, on != 1);
    }
    if (on != 1) s->open[slot].used = 0;
}

void cr_seq_drum(cr_seq_t *s, uint32_t lane, uint8_t vel)
{
    uint8_t b = (uint8_t)(1u << (lane < SQ_NLANE ? lane : 0u)), v = vel ? vel : 1u;
    uint32_t k, t = SQ_T_DRUM;
    uint64_t h = s->held;
    sq_step_t *e;
    s->dhit |= b;                                    /* heard */
    if (v >= SQ_ACCENT) s->dacc |= b;
    s->last[t].root = b;
    s->last[t].vel = v;
    if (s->sel != t) return;
    for (k = 0; h && k < SQ_STEPS; k++, h >>= 1)    /* held steps: the lane toggles */
        if (h & 1u) {
            e = &s->p.t[t].s[k];
            if (!e->vel) sq_put(s, t, k, b, 0, v, 0);
            else if (!(e->root ^= b)) sq_empty(e);
            cr_seq_changed(s);
        }
    k = 0xFFu;
    if (s->rec == SQ_REC_STEP && s->state == SQ_STOPPED && s->cur < SQ_STEPS) {
        k = s->cur;
        s->cur_w = 1;
    } else if (s->rec == SQ_REC_LIVE && s->state == SQ_PLAYING) {
        k = sq_near(s, t);
        if (sq_ahead(s, t, k)) s->ts[t].skip = (uint8_t)(k + 1u);
    }
    if (k == 0xFFu) return;
    e = &s->p.t[t].s[k];                             /* the lane added to the step's */
    sq_put(s, t, k, (uint8_t)((e->vel ? e->root : 0u) | b), 0, v, 0);
}

void cr_seq_beat_rec(cr_seq_t *s, uint32_t lanes, uint32_t acc)
{
    uint32_t t = SQ_T_DRUM, k;
    uint8_t v = (uint8_t)(acc ? SQ_ACCENT + 10u : SQ_ACCENT - 10u);
    sq_step_t *e;
    lanes &= (1u << SQ_NLANE) - 1u;
    if (!lanes || s->sel != t || s->rec != SQ_REC_LIVE || s->state != SQ_PLAYING) return;
    k = sq_near(s, t);
    if (sq_ahead(s, t, k)) s->ts[t].skip = (uint8_t)(k + 1u);   /* (heard now: not again from the step this pass) */
    e = &s->p.t[t].s[k];
    if (e->vel > v) v = e->vel;                      /* (the lanes added to the step's, its accent kept) */
    sq_put(s, t, k, (uint8_t)((e->vel ? e->root : 0u) | lanes), 0, v, 0);
}

void cr_seq_step(cr_seq_t *s, int op)
{
    uint32_t len = s->sel < SQ_TRACKS ? s->p.t[s->sel].len : 16u;
    if (s->rec != SQ_REC_STEP || s->state != SQ_STOPPED) return;
    if (op == SQ_STEP_BACK) {
        s->cur = (uint8_t)(s->cur ? s->cur - 1u : len - 1u);
        s->cur_w = 0;
        return;
    }
    if (op == SQ_STEP_REST && s->sel < SQ_TRACKS && s->cur < SQ_STEPS) {
        sq_empty(&s->p.t[s->sel].s[s->cur]);
        cr_seq_changed(s);
    } else if (op == SQ_STEP_KEYSUP && !s->cur_w) {
        return;
    }
    s->cur = (uint8_t)(s->cur + 1u < len ? s->cur + 1u : 0u);
    s->cur_w = 0;
}

/* ----------------------------------------------------------- transport --- */
void cr_seq_stop(cr_seq_t *s, cr_t *c)
{
    sq_close_open(s);
    sq_voices_off(s, c);
    if (s->rec == SQ_REC_LIVE) s->rec = SQ_REC_OFF;
    s->state = SQ_STOPPED;
    s->next_on = 0;
    s->next = 0;
    s->met0 = s->rt;
    s->bpos = 0;
}

void cr_seq_panic(cr_seq_t *s)
{
    uint32_t i;
    for (i = 0; i < CR_MAX_LOOPV; i++) s->pv[i].used = 0;   /* (cr_panic silenced them) */
    for (i = 0; i < 4u; i++) s->open[i].used = 0;
    s->dr.hits = 0;
    s->state = SQ_STOPPED;
    s->rec = SQ_REC_OFF;
    s->next_on = 0;
    s->next = 0;
    s->bpos = 0;
}

int cr_seq_play(cr_seq_t *s, cr_t *c)
{
    if (s->state != SQ_STOPPED) {
        if (s->state == SQ_COUNTIN) s->rec = SQ_REC_OFF;
        cr_seq_stop(s, c);
        return SQ_DID_STOP;
    }
    if (s->rec == SQ_REC_STEP) {                    /* step entry armed: a live take on the same track */
        s->cur_w = 0;
        if (s->count_in) {
            s->state = SQ_COUNTIN;
            s->cin0 = s->rt;
            s->click = 2;
            s->bpos = 1;
            return SQ_DID_COUNTIN;
        }
        sq_start(s, c);
        s->rec = SQ_REC_LIVE;
        return SQ_DID_REC;
    }
    sq_start(s, c);
    return SQ_DID_PLAY;
}

int cr_seq_rec(cr_seq_t *s, cr_t *c)
{
    (void)c;
    if (s->state == SQ_PLAYING) {
        if (s->rec == SQ_REC_LIVE) {
            sq_close_open(s);
            s->rec = SQ_REC_OFF;
            return SQ_DID_REC_DONE;
        }
        sq_keep_rec(s);
        s->rec = SQ_REC_LIVE;
        return SQ_DID_REC;
    }
    if (s->state == SQ_COUNTIN) {                   /* (the count-in called off) */
        s->state = SQ_STOPPED;
        s->rec = SQ_REC_OFF;
        s->bpos = 0;
        return SQ_DID_STEP_DONE;
    }
    if (s->rec == SQ_REC_STEP) {
        s->rec = SQ_REC_OFF;
        return SQ_DID_STEP_DONE;
    }
    sq_keep_rec(s);
    s->rec = SQ_REC_STEP;
    s->cur = s->cur_w = 0;
    return SQ_DID_STEP;
}

/* ------------------------------------------------------------ patterns --- */
void cr_seq_set(cr_seq_t *s, cr_t *c, const sq_pat_t *p)
{
    cr_seq_stop(s, c);
    s->next = p;
    sq_take_next(s);
}

void cr_seq_queue(cr_seq_t *s, cr_t *c, const sq_pat_t *p)
{
    if (s->state != SQ_PLAYING) {
        cr_seq_set(s, c, p);
        return;
    }
    s->next = p;
    s->next_on = 1;
}

uint32_t cr_seq_pos(const cr_seq_t *s, uint32_t t)
{
    return s->state == SQ_PLAYING && t < SQ_TRACKS ? s->ts[t].k : 0u;
}

void cr_seq_where(const cr_seq_t *s, uint32_t *bar, uint32_t *beat)
{
    *bar = s->state == SQ_PLAYING ? s->bars + 1u : 0u;
    *beat = s->bpos;
}

/* -------------------------------------------------------------- record --- */
/* "CRS1", version 5, tracks (4), swing (the one last set for all), transpose; per track: len, speed, flags, swing, the
 * steps used (u64, bit k: step k), then each used step: root, qx (the chord tracks), vel | 0x80 when st0 st1 follow, len
 * (all but the drums), [st0, st1]. Versions 1-4 have 0 for the track's swing: each track takes the pattern's. Version
 * 4 is version 3 with T3's source (SQ_TF_SRC). Versions 1 and 2 (0.46-seq.1 .. .3) had five tracks, T3 a third chord
 * track: read without it, their T4 and T5 as T3 and T4; version 1's speeds as SQ_SPEED_V1 says */
uint32_t cr_seq_pack(const sq_pat_t *p, uint8_t *o)
{
    uint32_t n = 8, t, k, i;
    o[0] = 'C'; o[1] = 'R'; o[2] = 'S'; o[3] = '1';
    o[4] = 5;                                        /* (version 5: each track's swing; 4: T3's source, SQ_TF_SRC) */
    o[5] = SQ_TRACKS;
    o[6] = p->swing;
    o[7] = (uint8_t)p->transpose;
    for (t = 0; t < SQ_TRACKS; t++) {
        const sq_track_t *tr = &p->t[t];
        uint64_t used = 0;
        for (k = 0; k < SQ_STEPS; k++)
            if (tr->s[k].vel) used |= (uint64_t)1 << k;
        o[n++] = tr->len;
        o[n++] = tr->speed;
        o[n++] = tr->flags;
        o[n++] = tr->swing;
        for (i = 0; i < 8u; i++) o[n++] = (uint8_t)(used >> (8u * i));
        for (k = 0; k < SQ_STEPS; k++) {
            const sq_step_t *e = &tr->s[k];
            uint8_t f = (uint8_t)(e->st0 || e->st1 ? 0x80u : 0u);
            if (!e->vel) continue;
            o[n++] = e->root;
            if (t < SQ_T_BASS) o[n++] = e->qx;
            o[n++] = (uint8_t)(e->vel | f);
            if (t != SQ_T_DRUM) o[n++] = e->len;
            if (f) {
                o[n++] = e->st0;
                o[n++] = e->st1;
            }
        }
    }
    return n;
}

int cr_seq_unpack(sq_pat_t *p, const uint8_t *in, uint32_t n)
{
    uint32_t i = 8, r, t, k, b, nr, rb;               /* r: the record's track, t: the pattern's (SQ_TRACKS: left out) */
    sq_step_t x;                                     /* (a step of the track left out: read, checked, dropped) */
    if (n < 8u || in[0] != 'C' || in[1] != 'R' || in[2] != 'S' || in[3] != '1' || !in[4] || in[4] > 5u ||
        in[6] < SQ_SWING_MIN || in[6] > SQ_SWING_MAX || (int8_t)in[7] < -12 || (int8_t)in[7] > 12)
        return 0;
    nr = in[4] < 3u ? 5u : SQ_TRACKS;                /* versions 1, 2: T1-T3 chords, T4 bass, T5 drums */
    rb = nr - 2u;                                    /* the record's bass track: chords below it, the drums after */
    if (in[5] != nr)
        return 0;
    cr_seq_pat_init(p);
    p->swing = in[6];
    p->transpose = (int8_t)in[7];
    for (r = 0; r < nr; r++) {
        sq_track_t *tr;
        uint64_t used = 0;
        t = nr == SQ_TRACKS || r < 2u ? r : r == 2u ? SQ_TRACKS : r - 1u;
        tr = t < SQ_TRACKS ? &p->t[t] : 0;
        if (i + 12u > n || !in[i] || in[i] > SQ_STEPS || in[i + 1u] >= (in[4] == 1u ? 7u : SQ_NSPEED) ||
            (in[i + 2u] & ~(SQ_TF_MUTE | (in[4] >= 4u && r == rb ? SQ_TF_SRC : 0u))) ||
            (in[i + 2u] & SQ_TF_SRC) > SQ_SRC_OF(1u) ||
            (in[4] < 5u ? in[i + 3u] != 0u : in[i + 3u] < SQ_SWING_MIN || in[i + 3u] > SQ_SWING_MAX))
            return 0;
        if (tr) {
            tr->len = in[i];
            tr->speed = in[4] == 1u ? SQ_SPEED_V1[in[i + 1u]] : in[i + 1u];
            tr->flags = in[i + 2u];
            tr->swing = in[4] < 5u ? in[6] : in[i + 3u];   /* (before version 5: the pattern's, on every track) */
        }
        for (b = 0; b < 8u; b++) used |= (uint64_t)in[i + 4u + b] << (8u * b);
        i += 12u;
        for (k = 0; k < SQ_STEPS; k++) {
            sq_step_t *e = tr ? &tr->s[k] : &x;
            uint32_t need = r < rb ? 4u : r == rb ? 3u : 2u, v;
            if (!((used >> k) & 1u)) continue;
            if (i + need > n) return 0;
            x.qx = x.len = x.st0 = x.st1 = 0;
            e->root = in[i++];
            if (r < rb) e->qx = in[i++];
            v = in[i++];
            e->vel = (uint8_t)(v & 127u);
            if (r <= rb) e->len = in[i++];
            if (v & 0x80u) {
                if (i + 2u > n) return 0;
                e->st0 = in[i++];
                e->st1 = in[i++];
            }
            if (!e->vel || (e->st0 >> 2) >= CRL_NCOND || (e->st1 & 31u) >= CRL_NVOIC) return 0;
            if (r > rb ? !e->root || e->root > 31u
                       : !e->len || (CRL_EV_PROG(e->qx) ? e->root >= 240u : e->root > 127u))
                return 0;
        }
    }
    return (int)i;
}
