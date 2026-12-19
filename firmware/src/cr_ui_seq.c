/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca) */
/* THE STEP SEQUENCER'S UI (CR_SEQ, the FM-1's; docs/SEQUENCER.md): cr_ui.c includes it in the looper's place, so it
 * keeps the looper's names where the rest of cr_ui.c calls them (cu_rec, cu_seq_tap, cu_loop_load, cu_loop_frame,
 * cu_loop_write ...) and their meaning for a pattern: the "slot" is the open pattern (cs.loop_slot 0..15, cs.loop_used
 * a bit for each pattern holding steps). What is new: the GRID (SEQ tapped: the keys are the page's steps and the
 * tracks), a step held (the keys play into it, the knobs set it), the PATTERN menu (PLAY held: the L_LOOP layer), the
 * patterns in flash and the screens (CR_K_LOOPMENU's panel: the strip, the step grid, the knob row).
 * The ISR's sequencer (cr_out.c csq, cr_seq.c) is read here for the screens (a torn read: one frame wrong) and packed
 * with the IRQ off; every change goes through CRE_LOOP's SQ_OP_* */

/* the loop editor's calls left in cr_ui.c: never reached (cu.ledit is never set; the PATTERN menu's keys and knobs
 * are taken first) */
#define cu_ledit_close() ((void)0)
#define cu_ledit_open() ((void)0)
#define cu_ledit_clear() ((void)0)
#define cu_ledit_knob(k, s) ((void)(k), (void)(s))
#define cu_ledit_move(s) ((void)(s))
#define cu_ledit_snap(s) ((void)(s))
#define cu_ledit_voic(s, m, n) ((void)(s))
#define cu_loop_keys(v) ((void)(v))
#define cu_loop_turn(s) ((void)(s))
#define cu_loop_mode_turn(s) ((void)(s))
#define cu_rec_mode_next() ((void)0)
static uint32_t cu_key_vel(uint32_t k);

#define CU_SQ_OBJS (SQ_PATTERNS / 2u)              /* flash: two patterns an object, CRL_FL_TYPE + k */
#define CU_SQ_HOLD_MS 500u                         /* a page key held: the track ends with that page */
#define CU_SQ_CLR_MS 1000u                         /* GLO + REC held: the open pattern cleared */
#define CU_SQ_HOT 0xFEu                            /* cu_hot's layer for the GRID's knob row (no layer) */
#define CU_SQ_REC (4u + 2u * SQ_PACK_MAX)          /* an object's record: la, lb (16 bits each), A, B */
_Static_assert(CU_SQ_OBJS <= CRL_SLOTS, "patterns: two an object, in the loop slots' sectors");
_Static_assert(CU_SQ_REC <= CRL_REC_MAX && CU_SQ_REC <= CU_LOOP_BUF, "patterns: an object outgrows its record");
_Static_assert(SQ_PATTERNS <= 16u, "patterns: cs.loop_used has 16 bits");

static const uint8_t CU_SQ_WK[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};   /* F3 .. G5 */
enum { SQB_T1, SQB_T2, SQB_T3, SQB_T4, SQB_P1, SQB_P2, SQB_P3, SQB_P4, SQB_MUTE, SQB_LANE, SQB_N };
static const uint8_t CU_SQ_BK[SQB_N] = {1, 3, 5, 8, 13, 15, 17, 20, 22, 25};   /* F#3 G#3 A#3 C#4 (the tracks; D#4, T5's
                                                                                 * until 0.46-seq.4, does nothing) .. F#5 */
_Static_assert(SQB_T4 + 1 == SQ_TRACKS, "the GRID: a black key a track");
static const uint8_t CU_SQ_DK[SQ_NLANE] = {7, 9, 11, 12, 14};   /* T4: C4 D4 E4 F4 G4 (and an octave up) */
static const char *const CU_SQ_LANE[SQ_NLANE] = {"KICK", "SNARE", "CLAP", "HAT", "OPEN"};
static const char *const CU_SQ_TRK[SQ_TRACKS] = {"T1 Chords", "T2 Chords", "T3 Bass", "T4 Drums"};
static const char *const CU_SQ_SPEED[SQ_NSPEED] = {"1", "1/2", "1/3", "1/4", "1/6", "1/8", "1/12", "1/16", "1/24", "1/32"};   /* (of a bar: the owner, 0.46-seq.5; "x1" .. "x32" before) */
#define CU_SQ_NMPG 3u                               /* the PATTERN menu's pages: the track (named), Pattern, Metronome */
enum { CU_SQ_MP_TRACK, CU_SQ_MP_PAT, CU_SQ_MP_METRO };

static uint8_t cu_sq_pend[SQ_PACK_OUT] __attribute__((section(".pool"), aligned(4)));   /* a pattern left while
                                                    * playing, packed: written at the stop (no flash erase while
                                                    * playing); also the pack buffer of every save */
static struct {
    uint8_t grid;                                  /* the GRID open (SEQ tapped) */
    uint8_t sel;                                   /* the selected track (posted: SQ_OP_SEL) */
    uint8_t page, follow;                          /* the page shown 0..3; it follows the playhead */
    uint8_t lane;                                  /* T4: the lane a tap toggles */
    uint8_t hk, hstep, hused, kpage;               /* the white key held as a step + 1, its step, something went
                                                    * into it (no tap at its release), its knob page */
    uint8_t pk;                                    /* a page key down + 1 (its hold sets the track's end) */
    uint32_t pk_t;
    uint8_t mpage;                                 /* the PATTERN menu's page */
    uint8_t q, qfrom, qloads;                      /* a pattern queued + 1, the one before, csq.loads then */
    uint8_t pend;                                  /* cu_sq_pend's pattern + 1 (0: nothing waits) */
    uint16_t pend_n;
    uint8_t cpy;                                   /* the PATTERN menu: a copy into this pattern + 1 waits for OCT+ */
    uint32_t clr_t0;                               /* GLO and REC went down together (| 1): held, the pattern cleared */
    uint32_t did_seen;
    uint32_t auto_ms;                              /* the open pattern changed, stopped: since then (| 1; 0: nothing) */
} cu_sq;
#if CR_HAVE_SETTINGS
static int cr_settings_quiet(uint32_t change_ms);  /* (cr_settings.c, after this file: the quiet writes' rule) */
#endif

static void cu_gsave_now(void);
static int cu_playing(void) { return cr_snap.lstate == CRL_PLAYING; }
static uint32_t cu_sq_t(void) { return cu_sq.sel < SQ_TRACKS ? cu_sq.sel : 0u; }
static int32_t cu_sq_white(uint32_t k)
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        if (CU_SQ_WK[i] == k)
            return (int32_t)i;
    return -1;
}
static int32_t cu_sq_black(uint32_t k)
{
    uint32_t i;
    for (i = 0; i < SQB_N; i++)
        if (CU_SQ_BK[i] == k)
            return (int32_t)i;
    return -1;
}
static int32_t cu_sq_drumkey(uint32_t k)           /* T4's lane of key k (-1: none) */
{
    uint32_t i;
    for (i = 0; i < SQ_NLANE; i++)
        if (CU_SQ_DK[i] == k || CU_SQ_DK[i] + 12u == k)
            return (int32_t)i;
    return -1;
}
static void cu_slot_msg(const char *a, uint32_t k, const char *b, uint32_t col)
{
    char t[24], nb[4];
    cu_cpy(t, a, sizeof t);
    cu_int(nb, (int32_t)k + 1, 0, sizeof nb);
    cu_cat(t, nb, sizeof t);
    cu_cat(t, b, sizeof t);
    cu_message(t, col);
}
static int cu_sq_has_steps(const sq_pat_t *p)
{
    uint32_t t, k;
    for (t = 0; t < SQ_TRACKS; t++)
        for (k = 0; k < SQ_STEPS; k++)
            if (p->t[t].s[k].vel)
                return 1;
    return 0;
}

/* ------------------------------------------------------------ the patterns in flash --- */
/* Pattern i lives in object i / 2 (the loop slots' sectors, crl_fl_*, CRL_FL_TYPE 0x5130 + k: a loop's record is not
 * read as one, and is overwritten by the first pattern saved there): la, lb, then the two patterns packed (cr_seq.c
 * cr_seq_pack; a length 0: never saved, the empty pattern) */
static int cu_sq_obj(uint32_t o, uint32_t *la, uint32_t *lb)   /* the object read into cu_loop_buf: its length, -1 */
{
    int n;
    cu_loop_gen++;
    n = crl_fl_load(o, cu_loop_buf);
    if (n < 4)
        return -1;
    *la = cu_loop_buf[0] | (uint32_t)cu_loop_buf[1] << 8;
    *lb = cu_loop_buf[2] | (uint32_t)cu_loop_buf[3] << 8;
    if (*la > SQ_PACK_MAX || *lb > SQ_PACK_MAX || 4u + *la + *lb != (uint32_t)n)
        return -1;
    return n;
}
/* pattern i into p (the empty pattern if it was never saved). 0: read, -1: a bad record (p empty) */
static int cu_sq_read(uint32_t i, sq_pat_t *p)
{
    uint32_t la = 0, lb = 0, off, n;
    cr_seq_pat_init(p);
    if (cu_sq.pend == i + 1u)                      /* (left while playing, not written yet: that copy) */
        return cr_seq_unpack(p, cu_sq_pend, cu_sq.pend_n) > 0 ? 0 : -1;
    if (cu_sq_obj(i / 2u, &la, &lb) < 0)
        return 0;
    off = 4u + (i & 1u ? la : 0u);
    n = i & 1u ? lb : la;
    if (!n)
        return 0;
    if (cr_seq_unpack(p, cu_loop_buf + off, n) <= 0) {
        cr_seq_pat_init(p);
        return -1;
    }
    return 0;
}
/* n bytes from s to d, the two may overlap (the firmware's libc has no memmove) */
static void cu_sq_move(uint8_t *d, const uint8_t *s, uint32_t n)
{
    if (d < s)
        while (n--)
            *d++ = *s++;
    else if (d > s)
        while (n--)
            d[n] = s[n];
}
/* pattern i's record (n bytes in cu_sq_pend) into its object, the other pattern kept. 0: written */
static int cu_sq_write(uint32_t i, uint32_t n)
{
    uint32_t la = 0, lb = 0, o = i / 2u;
    int rc;
    if (cu_sq_obj(o, &la, &lb) < 0)
        la = lb = 0;
    if (i & 1u) {                                  /* B: after A */
        memcpy(cu_loop_buf + 4u + la, cu_sq_pend, n);
        lb = n;
    } else {                                       /* A: B moves to after it */
        cu_sq_move(cu_loop_buf + 4u + n, cu_loop_buf + 4u + la, lb);
        memcpy(cu_loop_buf + 4u, cu_sq_pend, n);
        la = n;
    }
    cu_loop_buf[0] = (uint8_t)la;
    cu_loop_buf[1] = (uint8_t)(la >> 8);
    cu_loop_buf[2] = (uint8_t)lb;
    cu_loop_buf[3] = (uint8_t)(lb >> 8);
    rc = crl_fl_save(o, cu_loop_buf, 4u + la + lb);
    cu_trace("seq: save pattern %u %u bytes rc %d\n", (unsigned)i + 1u, (unsigned)n, rc);
    return rc ? -1 : 0;
}
/* a pattern object's record from a backup (cr_backup.c): -1 bad, else bit 0 / 1: its pattern A / B holds steps
 * (csq_stage: free, the caller checked) */
static int cu_sq_rec_used(const uint8_t *raw, uint32_t len)
{
    uint32_t la, lb, h, used = 0;
    if (len < 4u)
        return -1;
    la = raw[0] | (uint32_t)raw[1] << 8;
    lb = raw[2] | (uint32_t)raw[3] << 8;
    if (la > SQ_PACK_MAX || lb > SQ_PACK_MAX || 4u + la + lb != len)
        return -1;
    for (h = 0; h < 2u; h++) {
        uint32_t n = h ? lb : la;
        if (!n)
            continue;
        if (cr_seq_unpack(&csq_stage, raw + 4u + (h ? la : 0u), n) != (int)n)
            return -1;
        used |= (uint32_t)cu_sq_has_steps(&csq_stage) << h;
    }
    return (int)used;
}
static void cu_loop_scan(void)                     /* which patterns hold steps (boot, a restore) */
{
    uint32_t i;
    cs.loop_used = 0;
    if (csq_stage_busy)
        return;
    for (i = 0; i < SQ_PATTERNS; i++)
        if (cu_sq_read(i, &csq_stage) == 0 && cu_sq_has_steps(&csq_stage))
            cs.loop_used |= (uint16_t)(1u << i);
}
/* the pattern left (cu_sq_pend, cu_sq.pend) -> flash. 0: written or nothing waits; -1: a flash error (the message) */
static int cu_loop_flush(const char *why)
{
    uint32_t i;
    if (!cu_sq.pend)
        return 0;
    i = cu_sq.pend - 1u;
    cu_sq.pend = 0;                                /* (cu_sq_write reads the object, not this copy) */
    (void)why;
    if (cu_sq_write(i, cu_sq.pend_n)) {
        cu_message("save error", CR_COL_RED);
        return -1;
    }
    return 0;
}
/* the open pattern, if it changed: packed, written now when stopped, kept for the stop while playing. 1: written,
 * 0: nothing to write (or kept), -1: a flash error */
static int cu_sq_keep(void)
{
    uint32_t n, used, k = cs.loop_slot;
    if (!cr_snap.ldirty || cr_safe || cr_restore_lock || !crl_fl_ready() || k >= SQ_PATTERNS)
        return 0;
    if (cu_loop_flush("before a keep"))            /* (one pending at a time) */
        return -1;
    fm1_irq_off();
    n = cr_seq_pack(&csq.p, cu_sq_pend);
    used = (uint32_t)cu_sq_has_steps(&csq.p);
    csq.dirty = 0;
    fm1_irq_on();
    cr_snap.ldirty = 0;
    if (used)
        cs.loop_used |= (uint16_t)(1u << k);
    else
        cs.loop_used &= (uint16_t)~(1u << k);
    cu_sq.pend = (uint8_t)(k + 1u);
    cu_sq.pend_n = (uint16_t)n;
    if (cu_playing())
        return 0;
    if (cu_loop_flush("now")) {
        fm1_irq_off();
        csq.dirty = 1;                             /* (still not saved) */
        fm1_irq_on();
        return -1;
    }
    return 1;
}
/* the global save's part (SAVE held; never while playing: cu_gsave waits for the stop) */
static int cu_loop_write(void)
{
    if (cu_loop_flush("a global save"))
        return -1;
    return cu_sq_keep() < 0 ? -1 : 0;
}
/* open pattern k (the PATTERN menu's keys, PRESETS): the one open kept first (unless revert: flash's copy again);
 * stopped: now; playing: queued for the next bar. < 0: refused (the message says why) */
static int cu_loop_load(uint32_t k, int revert)
{
    cu_sq.cpy = 0;
    if (k >= SQ_PATTERNS)
        return -1;
    if (csq_stage_busy) {
        cu_message("busy: one moment", CR_COL_RED);
        return -1;
    }
    if (!revert && k == cs.loop_slot && !cu_sq.q)
        return 0;
    if (!revert && cu_sq_keep() < 0)
        return -1;
    if (cu_sq_read(k, &csq_stage))
        cu_slot_msg("pattern ", k, ": unreadable", CR_COL_RED);
    csq_stage_busy = 1;
    if (cu_playing() && !revert) {
        cu_sq.q = (uint8_t)(k + 1u);
        cu_sq.qfrom = cs.loop_slot;
        cu_sq.qloads = cr_snap.sq_loads;
        cs.loop_slot = (uint8_t)k;
        cr_post(CRE_LOOP, SQ_OP_QUEUE, 0, 0);
        cu_slot_msg("next: P", k, "", CR_COL_RED);
    } else {
        cu_sq.q = 0;
        cs.loop_slot = (uint8_t)k;
        cr_post(CRE_LOOP, SQ_OP_SET, 0, 0);
    }
    cr_snap.ldirty = 0;
    cu_trace("seq: pattern %u %s\n", (unsigned)k + 1u, cu_sq.q ? "queued" : "open");
    return 0;
}
static uint32_t cu_lm_slot(void) { return cs.loop_slot; }
/* GLO held + a white key in the PATTERN menu: the open pattern, as it is now, copied into pattern k and saved (stopped:
 * at once; playing: at the stop, as a pattern left). Into a pattern that holds steps only once OCT+ says so (sure). The
 * open pattern stays open, its changes still to save */
static void cu_sq_copy(uint32_t k, int sure)
{
    uint32_t n, used;
    uint16_t was = cs.loop_used;
    cu_sq.cpy = 0;
    if (k >= SQ_PATTERNS)
        return;
    if (csq_stage_busy || cu_sq.q || cr_safe || cr_restore_lock || !crl_fl_ready()) {
        cu_message("busy: one moment", CR_COL_RED);
        return;
    }
    if (k == cs.loop_slot) {
        cu_slot_msg("P", k, " is open", CR_COL_WHITE);
        return;
    }
    if (!sure && ((cs.loop_used >> k) & 1u)) {
        cu_sq.cpy = (uint8_t)(k + 1u);
        cu_slot_msg("copy over P", k, "? OCT+", CR_COL_RED);
        cu_trace("seq: copy into pattern %u: OCT+ to confirm\n", (unsigned)k + 1u);
        return;
    }
    if (cu_loop_flush("before a copy"))            /* (one pending at a time, as cu_sq_keep) */
        return;
    fm1_irq_off();
    n = cr_seq_pack(&csq.p, cu_sq_pend);
    used = (uint32_t)cu_sq_has_steps(&csq.p);
    fm1_irq_on();
    cu_sq.pend = (uint8_t)(k + 1u);
    cu_sq.pend_n = (uint16_t)n;
    if (used)
        cs.loop_used |= (uint16_t)(1u << k);
    else
        cs.loop_used &= (uint16_t)~(1u << k);
    if (!cu_playing() && cu_loop_flush("a copy")) {
        cs.loop_used = was;
        return;
    }
    cu_slot_msg("copied to P", k, "", CR_COL_WHITE);
    cu_trace("seq: pattern %u copied to %u\n", (unsigned)cs.loop_slot + 1u, (unsigned)k + 1u);
}
/* GLO held + REC (cr_ui.c cu_btn_press): both held CU_SQ_CLR_MS, the open pattern cleared, its settings too (REC held:
 * back, until another pattern opens) */
static void cu_sq_clr_arm(void)
{
    cu_sq.clr_t0 = cu_now() | 1u;
    cu_slot_msg("hold to clear P", cs.loop_slot, "", CR_COL_RED);
}
static void cu_sq_clr_poll(uint32_t now)           /* (cr_ui_input) */
{
    uint32_t both = CU_BIT(BT_OPT) | CU_BIT(BT_REC);
    if (!cu_sq.clr_t0)
        return;
    if ((cu.bheld & both) != both) {
        cu_sq.clr_t0 = 0;
        return;
    }
    if (now - cu_sq.clr_t0 < CU_SQ_CLR_MS)
        return;
    cu_sq.clr_t0 = 0;
    if (csq_stage_busy || cu_sq.q) {               /* (a pattern waits for the bar: which one is open is moving) */
        cu_message("busy: one moment", CR_COL_RED);
        return;
    }
    cr_post(CRE_LOOP, SQ_OP_CLRPAT, 0, 0);
    cu_slot_msg("P", cs.loop_slot, " cleared", CR_COL_RED);
    cu_trace("seq: pattern %u cleared\n", (unsigned)cs.loop_slot + 1u);
}

/* ------------------------------------------------------------ the transport --- */
static void cu_loop_conf(void)                     /* the session's settings -> the ISR (power-on, a revert) */
{
    if (cs.loop_slot >= SQ_PATTERNS)
        cs.loop_slot = 0;
    cr_post(CRE_LOOP, SQ_OP_CONF, SQC_COUNTIN, cs.loop_count_in);
    cr_post(CRE_LOOP, SQ_OP_CONF, SQC_LEVEL, cs.loop_level);
    cr_post(CRE_LOOP, SQ_OP_CONF, SQC_SIG, cs.metro_sig);
    cr_post(CRE_LOOP, SQ_OP_CONF, SQC_VOL, cs.metro_vol);
    cu_beat_post(1);                               /* the kit, the drums' knobs and Grids' map into RAM (T4 is silent
                                                    * and the fill empty without them), the click's state */
    cr_post(CRE_LOOP, SQ_OP_SEL, 0, cu_sq_t());
#if CR_NLANE > 1
    cu_lane_view(cu_sq_t() == SQ_T_LANE1);
#endif
}
static void cu_rec(void) { cr_post(CRE_LOOP, SQ_OP_REC, 0, 0); }   /* REC tapped: step entry / live, on / off */
static void cu_sq_held_end(void);
static void cu_sq_grid(uint32_t on)
{
    if (!on)
        cu_sq_held_end();
    cu_sq.grid = (uint8_t)on;
    cu_sq.pk = 0;
    cu_trace("seq: grid %s\n", on ? "open" : "closed");
}
static void cu_seq_tap(void)                       /* SEQ tapped: the GRID on / off (its own layer: the click) */
{
    if (cu.lock == L_METRO) {
        cu_metro_toggle();
        return;
    }
    if (cu.lock) {                                 /* (another layer: closed, the GRID open) */
        cu_layer_close();
        cu_sq_grid(1);
        return;
    }
    if (cu.opt_open || cu.page != PG_NONE)
        return;
    cu_sq_grid(!cu_sq.grid);
}
static void cu_sq_track(uint32_t t)
{
    if (t >= SQ_TRACKS || t == cu_sq.sel)
        return;
    cu_sq_held_end();
    cu_sq.sel = (uint8_t)t;
    cr_post(CRE_LOOP, SQ_OP_SEL, 0, t);
#if CR_NLANE > 1
    cu_lane_view(t == SQ_T_LANE1);                 /* (T2: PRESETS, EDIT, SAVE on its sound; the keys play it) */
#endif
    cu_message(CU_SQ_TRK[t], CR_COL_WHITE);
    cu_trace("seq: track %u\n", (unsigned)t + 1u);
}

/* ------------------------------------------------------------ the GRID --- */
static const sq_step_t *cu_sq_st(uint32_t t, uint32_t k) { return &csq.p.t[t % SQ_TRACKS].s[k % SQ_STEPS]; }
static uint32_t cu_sq_len(uint32_t t) { return csq.p.t[t % SQ_TRACKS].len; }
static void cu_sq_page(uint32_t p)                 /* the page shown (a page key, SELECT): it follows the playhead when
                                                    * the step playing is on it */
{
    cu_sq.page = (uint8_t)(p & 3u);
    cu_sq.follow = (uint8_t)(cu_playing() && cr_snap.sq_k[cu_sq_t()] / 16u == cu_sq.page);
}
static void cu_sq_set(uint32_t t, uint32_t k, uint32_t f, uint32_t v)   /* a field of step k (SQS_*) */
{
    cr_post(CRE_LOOP, SQ_OP_STEPSET, k, (int32_t)(t << 12 | f << 8 | (v & 0xFFu)));
}
static void cu_sq_held_end(void)                   /* the step held let go (or forgotten: a track change, the GRID shut) */
{
    if (!cu_sq.hk)
        return;
    cu.key_note[cu_sq.hk - 1u] = 0xFFu;
    cu_sq.hk = 0;
    cr_post(CRE_LOOP, SQ_OP_HELD, 0, 0);
}
static void cu_sq_mute(uint32_t t)                 /* the track muted or back (the GRID's MUTE, the PATTERN menu's Mute) */
{
    uint32_t f = csq.p.t[t].flags ^ SQ_TF_MUTE;
    cr_post(CRE_LOOP, SQ_OP_TRACK, t, (int32_t)(SQT_FLAGS << 8 | f));
    cu_message(f & SQ_TF_MUTE ? "muted" : "unmuted", CR_COL_WHITE);
    cu_trace("seq: track %u %s\n", (unsigned)t + 1u, f & SQ_TF_MUTE ? "muted" : "unmuted");
}
/* the GRID's keys: 1 when key k was the GRID's (consumed); 0: it plays (a step held: every other key) */
static int cu_sq_grid_press(uint32_t k)
{
    int32_t w = cu_sq_white(k), b = cu_sq_black(k);
    uint32_t t = cu_sq_t();
    if (cu_sq.hk) {                                /* a step held: the keys play into it */
        cu_sq.hused = 1;
        return 0;
    }
    if (w >= 0) {                                  /* a step: held (a tap at its release) */
        uint32_t st = cu_sq.page * 16u + (uint32_t)w;
        if (st >= cu_sq_len(t)) {                  /* past the track's end: the track to this page's end first (the
                                                    * owner, 0.46-seq.6: pages after the end shown empty) */
            uint32_t len = (cu_sq.page + 1u) * 16u;
            cr_post(CRE_LOOP, SQ_OP_TRACK, t, (int32_t)(SQT_LEN << 8 | len));
            cu_slot_msg("", len - 1u, " steps", CR_COL_WHITE);
        }
        cu_sq.hk = (uint8_t)(k + 1u);
        cu_sq.hstep = (uint8_t)st;
        cu_sq.hused = 0;
        cr_post(CRE_LOOP, SQ_OP_HELD, 0, (int32_t)st + 1);
        return 1;
    }
    if (b < 0)
        return 1;
    if (b <= SQB_T4) {
        if (cu_shift()) {                          /* GLO held + a track key: its steps cleared (REC held: back) */
            cr_post(CRE_LOOP, SQ_OP_CLEAR, (uint32_t)b, 0);
            cu_message("track cleared", CR_COL_RED);
            cu_trace("seq: track %u cleared\n", (unsigned)b + 1u);
        } else
            cu_sq_track((uint32_t)b);
    } else if (b <= SQB_P4) {                      /* a page: shown now, its end at the hold */
        cu_sq_page((uint32_t)(b - SQB_P1));
        cu_sq.pk = (uint8_t)(k + 1u);
        cu_sq.pk_t = cu_now();
    } else if (b == SQB_MUTE) {
        cu_sq_mute(t);
    } else if (b == SQB_LANE && t == SQ_T_DRUM) {
        cu_sq.lane = (uint8_t)((cu_sq.lane + 1u) % SQ_NLANE);
        cu_message(CU_SQ_LANE[cu_sq.lane], CR_COL_WHITE);
    }
    return 1;
}
/* every key pressed goes here first (cr_ui.c cu_key_press): 1 when it was the sequencer's */
static int cu_sq_key_press(uint32_t k)
{
    int32_t w, b, d;
    uint32_t l = cu_layer();
    if (l == L_LOOP) {                             /* the PATTERN menu: white keys the patterns (GLO held: the open one
                                                    * copied there), black the tracks */
        w = cu_sq_white(k);
        b = cu_sq_black(k);
        cu_sq.cpy = 0;
        if (w >= 0 && cu_shift())
            cu_sq_copy((uint32_t)w, 0);
        else if (w >= 0)
            cu_loop_load((uint32_t)w, 0);
        else if (b >= 0 && b <= SQB_T4)
            cu_sq_track((uint32_t)b);
        cu.key_note[k] = 0xFFu;
        return 1;
    }
    if (l || (cu.page == PG_SAVE && ce.save_step))
        return 0;
    if (cu_sq.grid && !cu.opt_open && cu.page == PG_NONE && cu_sq_grid_press(k)) {
        cu.key_note[k] = 0xFFu;
        return 1;
    }
    if (cu_sq_t() == SQ_T_DRUM) {                  /* T4: the drum keys, and nothing else */
        d = cu_sq_drumkey(k);
        if (d >= 0) {
            cr_post(CRE_LOOP, SQ_OP_DRUM, (uint32_t)d, (int32_t)cu_key_vel(k));
            if (cu_sq.hk)
                cu_sq.hused = 1;
        }
        cu.key_note[k] = 0xFFu;
        return 1;
    }
    return 0;
}
static int cu_sq_key_release(uint32_t k)           /* (cr_ui.c cu_key_release): 1 when it was the sequencer's */
{
    if (cu_sq.pk == k + 1u) {
        cu_sq.pk = 0;
        cu.key_note[k] = 0;
        return 1;
    }
    if (cu_sq.hk != k + 1u)
        return 0;
    if (!cu_sq.hused) {                            /* a tap: the step toggles (step entry: the cursor goes there) */
        uint32_t t = cu_sq_t(), st = cu_sq.hstep;
        if (cr_snap.lcap == CRL_CAP_STEP)
            cr_post(CRE_LOOP, SQ_OP_CUR, 0, (int32_t)st);
        else
            cr_post(CRE_LOOP, SQ_OP_TAP, st, (int32_t)(t << 8 | cu_sq.lane));
    }
    cu_sq.hk = 0;
    cr_post(CRE_LOOP, SQ_OP_HELD, 0, 0);
    cu.key_note[k] = 0;
    return 1;
}

/* ------------------------------------------------------------ the knobs --- */
static int32_t cu_sq_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static void cu_sq_step_knob(uint32_t knob, int32_t s)   /* a step held: KNOB 1..4 (its page), ALGORITHM the voicing */
{
    uint32_t t = cu_sq_t(), k = cu_sq.hstep;
    const sq_step_t *e = cu_sq_st(t, k);
    uint32_t st0 = e->st0, st1 = e->st1, rat = st0 & 3u, cond = (st0 >> 2) % CRL_NCOND, voic = st1 & 31u;
    uint32_t ch = (st1 >> 5) & 7u;
    cu_sq.hused = 1;
    if (!e->vel)
        return;
    cu_hot_set(CU_SQ_HOT, knob);
    if (knob == 4u) {                              /* (ALGORITHM) the voicing: GLO held snaps Follow / 0 */
        int32_t v = cu_shift() ? (s > 0 ? 13 : 0) : cu_sq_clamp((int32_t)voic + s, 0, CRL_NVOIC - 1);
        cu_sq_set(t, k, SQS_ST1, (st1 & ~31u) | (uint32_t)v);
        return;
    }
    if (cu_sq.kpage) {
        if (knob == 0u)
            cu_sq_set(t, k, SQS_ST0, (st0 & ~3u) | (uint32_t)cu_sq_clamp((int32_t)rat + s, 0, CRL_NRATCH - 1));
        else if (knob == 1u)
            cu_sq_set(t, k, SQS_ST0, (st0 & 3u) | (uint32_t)cu_sq_clamp((int32_t)cond + s, 0, CRL_NCOND - 1) << 2);
        else if (knob == 2u && SQ_IS_CHORD(t))
            cu_sq_set(t, k, SQS_ST1, (st1 & ~31u) | (uint32_t)cu_sq_clamp((int32_t)voic + s, 0, CRL_NVOIC - 1));
        return;
    }
    switch (knob) {
    case 0:                                        /* the root, a semitone a detent (T4: nothing) */
        if (t == SQ_T_DRUM)
            break;
        if (SQ_IS_CHORD(t) && CRL_EV_PROG(e->qx))  /* (a progression's chord: its transpose, as the root byte holds it) */
            break;
        cu_sq_set(t, k, SQS_ROOT, (uint32_t)cu_sq_clamp((int32_t)e->root + s, 0, 127));
        break;
    case 1:                                        /* the length, a quarter step a detent (GLO: a step) */
        if (t != SQ_T_DRUM)
            cu_sq_set(t, k, SQS_LEN, (uint32_t)cu_sq_clamp((int32_t)e->len + s * (cu_shift() ? 4 : 1), 1, 255));
        break;
    case 2:
        cu_sq_set(t, k, SQS_VEL, (uint32_t)cu_sq_clamp((int32_t)e->vel + s * 4, 1, 127));
        break;
    default:                                       /* the chance: 100 % .. 10 % (CRL_CHANCE_PCT) */
        cu_sq_set(t, k, SQS_ST1, (st1 & 31u) | (uint32_t)cu_sq_clamp((int32_t)ch - s, 0, 7) << 5);
        break;
    }
}
static void cu_sq_menu_knob(uint32_t knob, int32_t s)   /* the PATTERN menu: KNOB 1..4 of its page */
{
    uint32_t t = cu_sq_t();
    const sq_track_t *tr = &csq.p.t[t];
    int32_t v;
    cu_hot_set(L_LOOP, knob);
    if (cu_sq.mpage == CU_SQ_MP_METRO) {
        if (knob == 0u) {                          /* the beat: Off, Click, Drums (the SEQ layer's preset and on / off) */
            v = cu_sq_clamp((int32_t)(cs.metro ? 1u + (cs.beat_preset == 1u) : 0u) + (s > 0 ? 1 : -1), 0, 2);
            if (v)
                cs.beat_preset = (uint8_t)(v - 1);
            cs.metro = (uint8_t)(v != 0);
            cu_beat_post(0);
            cu_trace("seq: beat %s\n", v == 2 ? "drums" : v ? "click" : "off");
        } else if (knob == 1u) {
            cs.loop_count_in = (uint8_t)(s > 0);
            cr_post(CRE_LOOP, SQ_OP_CONF, SQC_COUNTIN, cs.loop_count_in);
        } else if (knob == 2u) {
            cs.metro_vol = (uint8_t)cu_sq_clamp((int32_t)cs.metro_vol + s * 5, 0, 100);
            cr_post(CRE_LOOP, SQ_OP_CONF, SQC_VOL, cs.metro_vol);
        } else {
            cu_layer_pick(L_METRO, cu_sq_clamp((int32_t)cs.metro_sig + (s > 0 ? 1 : -1), 0, CRL_NSIG - 1));
        }
        return;
    }
    if (cu_sq.mpage == CU_SQ_MP_PAT) {
        if (knob == 0u)                            /* the swing of every track (each has its own on its page) */
            cr_post(CRE_LOOP, SQ_OP_CONF, SQC_SWING, cu_sq_clamp((int32_t)csq.p.swing + s, SQ_SWING_MIN, SQ_SWING_MAX));
        else if (knob == 1u)
            cr_post(CRE_LOOP, SQ_OP_CONF, SQC_TRANSPOSE, cu_sq_clamp((int32_t)csq.p.transpose + s, -12, 12));
        else if (knob == 2u) {
            cs.loop_level = (uint8_t)cu_sq_clamp((int32_t)cs.loop_level + s * 5, 0, 100);
            cr_post(CRE_LOOP, SQ_OP_CONF, SQC_LEVEL, cs.loop_level);
        }
        return;
    }
    switch (knob) {
    case 0:                                        /* the track's length (GLO: to the next page's end) */
        v = cu_shift() ? (s > 0 ? ((int32_t)tr->len / 16 + 1) * 16 : ((int32_t)tr->len - 1) / 16 * 16) : (int32_t)tr->len + s;
        cr_post(CRE_LOOP, SQ_OP_TRACK, t, (int32_t)(SQT_LEN << 8 | (uint32_t)cu_sq_clamp(v, 1, SQ_STEPS)));
        break;
    case 1:
        cr_post(CRE_LOOP, SQ_OP_TRACK, t,
                (int32_t)(SQT_SPEED << 8 | (uint32_t)cu_sq_clamp((int32_t)tr->speed + s, 0, SQ_NSPEED - 1)));
        break;
    case 2:                                        /* the track's swing (the owner, 0.46-seq.7: "individuel pour chaque
                                                    * piste"; the Pattern page's sets all four) */
        cr_post(CRE_LOOP, SQ_OP_TRACK, t,
                (int32_t)(SQT_SWING << 8 | (uint32_t)cu_sq_clamp((int32_t)tr->swing + s, SQ_SWING_MIN, SQ_SWING_MAX)));
        break;
    case 3:                                        /* mute: right on, left off (as the GRID's MUTE key) */
        if ((s > 0) != ((tr->flags & SQ_TF_MUTE) != 0u))
            cu_sq_mute(t);
        break;
    default:
        break;
    }
}
/* every knob turn goes here first (cr_ui.c cu_knob): 1 when it was the sequencer's */
static int cu_sq_knob(uint32_t role, int32_t s)
{
    uint32_t knob = role == EN_K1 ? 0u : role == EN_K2 ? 1u : role == EN_K3 ? 2u : role == EN_K4 ? 3u
                  : role == EN_ALGO ? 4u : 5u;
    if (cu_layer() == L_LOOP) {
        if (role == EN_SELECT)
            cu_sq.mpage = (uint8_t)cu_sq_clamp((int32_t)cu_sq.mpage + (s > 0 ? 1 : -1), 0, CU_SQ_NMPG - 1);
        else if (role == EN_PRESET) {              /* the pattern, a detent each */
            int32_t k = cu_sq_clamp((int32_t)cs.loop_slot + (s > 0 ? 1 : -1), 0, SQ_PATTERNS - 1);
            cu_loop_load((uint32_t)k, 0);
        } else if (role == EN_ALGO)
            cu_sq_track((uint32_t)cu_sq_clamp((int32_t)cu_sq.sel + (s > 0 ? 1 : -1), 0, SQ_TRACKS - 1));
        else if (knob < 4u)
            cu_sq_menu_knob(knob, s);
        return 1;
    }
    if (cu_layer() || cu.page != PG_NONE || cu.opt_open)
        return 0;
    if (!cu_sq.hk) {                               /* the GRID, no step held: SELECT turns the page shown (the owner,
                                                    * 0.46-seq.6: it changed the tempo there) */
        if (role != EN_SELECT || !cu_sq.grid)
            return 0;
        cu_sq_page((uint32_t)cu_sq_clamp((int32_t)cu_sq.page + (s > 0 ? 1 : -1), 0, 3));
        cu_trace("seq: page %u\n", (unsigned)cu_sq.page + 1u);
        return 1;
    }
    if (role == EN_SELECT) {
        cu_sq.kpage ^= 1u;
        cu_sq.hused = 1;
    } else if (knob < 5u)
        cu_sq_step_knob(knob, s);
    return role != EN_PRESET;                      /* (PRESETS keeps its job) */
}

/* ------------------------------------------------------------ the frame --- */
/* THE OPEN PATTERN SAVED BY ITSELF (0.46-seq.9, the owner: "J'ai l'impression qu'il ne garde plus en mémoire mes
 * loop au démarrage"; asked, "Auto à l'arrêt"; until then only SAVE held or leaving the pattern wrote it, the rule the
 * looper had since 2026-10-11). Changed and stopped (no count-in, no take), it is written once the settings' quiet
 * rule says so (cr_settings_quiet: nothing changed for 1.5 s, nothing sounded and no input for 4 s, no USB recording,
 * no restore), so the erase (~45 ms without audio) never falls on a sound or the next note. A flash error: tried
 * again 1.5 s later. The open pattern's number is an automatic setting meanwhile (cr_settings_auto) */
static void cu_sq_auto(void)
{
#if CR_HAVE_SETTINGS
    int rc;
    if (!cr_snap.ldirty || cu_playing() || cu_sq.pend || cr_snap.lcap == CRL_CAP_COUNTIN || cr_snap.lcap == CRL_CAP_OD) {
        cu_sq.auto_ms = 0;
        return;
    }
    if (!cu_sq.auto_ms)
        cu_sq.auto_ms = cu_now() | 1u;
    if (!cr_settings_quiet(cu_sq.auto_ms))
        return;
    rc = cu_sq_keep();
    if (rc > 0) {
        cu_message("saved", CR_COL_GREEN);
        cu_trace("seq: pattern %u saved by itself\n", (unsigned)cs.loop_slot + 1u);
    } else if (rc < 0) {
        cu_sq.auto_ms = cu_now() | 1u;
    }
#endif
}
static void cu_loop_frame(void)
{
    static const char *const DID[] = {"", "play", "stop", "count-in", "step entry", "steps recorded", "recording",
                                      "recording done", "undo"};
    uint32_t n = crl_did_n, t = cu_sq_t(), now = cu_now();
    if (n != cu_sq.did_seen) {
        uint32_t d = crl_did;
        cu_sq.did_seen = n;
        if (d == SQ_DID_NOTHING)
            cu_message("nothing to undo", CR_COL_RED);
        else if (d < sizeof DID / sizeof DID[0])
            cu_message(DID[d], d == SQ_DID_PLAY || d == SQ_DID_STOP ? CR_COL_WHITE : CR_COL_RED);
        if (d == SQ_DID_PLAY)
            cu_sq.follow = 1;
        cu_trace("seq: %s\n", d < sizeof DID / sizeof DID[0] ? DID[d] : "?");
    }
    if (cu_sq.pk && now - cu_sq.pk_t >= CU_SQ_HOLD_MS) {   /* a page key held: the track ends with that page */
        uint32_t len = (cu_sq.page + 1u) * 16u;
        cu_sq.pk = 0;
        cr_post(CRE_LOOP, SQ_OP_TRACK, t, (int32_t)(SQT_LEN << 8 | len));
        cu_slot_msg("", len - 1u, " steps", CR_COL_WHITE);
    }
    if (cu_playing() && cu_sq.follow && !cu_sq.hk)
        cu_sq.page = (uint8_t)((cr_snap.sq_k[t] / 16u) & 3u);
    if (cu_sq.q && !csq_stage_busy) {              /* the queued pattern: taken, or dropped by a stop */
        cu_sq.q = 0;
        if (cr_snap.sq_loads == cu_sq.qloads) {
            cs.loop_slot = cu_sq.qfrom;
            cu_trace("seq: queued pattern dropped\n");
        }
    }
    if (cu_sq.pend && !cu_playing())               /* stopped: the pattern left while playing, to flash */
        if (cu_loop_flush("at the stop") == 0)
            cu_message("saved", CR_COL_GREEN);
    cu_sq_auto();
    if (cu.gsave_pend && !cu_playing() && cr_snap.lcap != CRL_CAP_COUNTIN && cr_snap.lcap != CRL_CAP_OD)
        cu_gsave_now();
}

/* ------------------------------------------------------------ the screens --- */
static void cu_sq_name(const sq_step_t *e, uint32_t t, char *d, uint32_t n)   /* "Dm7", "C2", "KICK HAT" */
{
    char r[4], q[5], sup[CR_SUP_MAX];
    uint32_t i;
    d[0] = 0;
    if (!e->vel) {
        cu_cpy(d, "-", n);
        return;
    }
    if (t == SQ_T_DRUM) {
        for (i = 0; i < SQ_NLANE; i++)
            if ((e->root >> i) & 1u) {
                if (d[0])
                    cu_cat(d, " ", n);
                cu_cat(d, CU_SQ_LANE[i], n);
            }
        return;
    }
    if (t == SQ_T_BASS) {
        char nn[5];
        cr_note_name(e->root, nn);
        cu_cpy(d, nn, n);
        return;
    }
    cu_ev_name(e->root, e->qx, r, q, sup);
    cu_cpy(d, r, n);
    cu_cat(d, q, n);
    cu_cat(d, sup, n);
}
/* the track's steps into the panel's step grid (CR_LM_STEPS): four rows of 16, a row a page */
static void cu_sq_steps(cr_screen_t *s, uint32_t t, uint32_t now)
{
    uint32_t len = cu_sq_len(t), k, lane = t == SQ_T_DRUM ? 1u << cu_sq.lane : 0u, ph = cr_snap.sq_k[t],
             pages = (len + 15u) / 16u ? (len + 15u) / 16u : 1u, past = cu_sq.page >= pages;
    s->lm_mid = CR_LM_STEPS;
    s->lm_beats = 16;
    s->lm_bars = (uint8_t)(past ? cu_sq.page + 1u : pages);   /* a page after the track's end: rows down to it, its
                                                                * steps empty (what is kept there dim) */
    s->lm_steps = (uint8_t)(!past && len % 16u ? len : 0u);
    for (k = len; past && k < (cu_sq.page + 1u) * 16u && k < SQ_STEPS; k++)
        if (cu_sq_st(t, k)->vel)
            s->lm_lane[1] |= (uint64_t)1 << k;
    for (k = 0; k < len && k < SQ_STEPS; k++) {
        const sq_step_t *e = cu_sq_st(t, k);
        uint32_t v, ch, cond;
        if (!e->vel)
            continue;
        if (!lane || (e->root & lane))
            s->lm_lane[0] |= (uint64_t)1 << k;
        else
            s->lm_lane[1] |= (uint64_t)1 << k;     /* (T4: other lanes there, dim) */
        if (t != SQ_T_DRUM && e->len > 4u) {       /* a note longer than its step: the steps it sounds into, dim */
            uint32_t j, e2 = k + (e->len + 3u) / 4u;
            for (j = k + 1u; j < e2 && j < len; j++)
                s->lm_lane[1] |= (uint64_t)1 << j;
        }
        if ((e->st0 & 3u) & 1u)
            s->lm_lane[3] |= (uint64_t)1 << k;
        if ((e->st0 & 3u) & 2u)
            s->lm_lane[4] |= (uint64_t)1 << k;
        v = ((uint32_t)e->vel * 12u + 50u) / 100u;
        ch = (e->st1 >> 5) & 7u;
        cond = (e->st0 >> 2) % CRL_NCOND;
        s->lm_cell[k] = (uint8_t)((v < 1u ? 1u : v > 15u ? 15u : v) | ch << 4 | (cond ? CR_LMC_COND : 0u));
    }
    s->lm_lane[2] = (uint64_t)0xFFFFu << (cu_sq.page * 16u);   /* the page shown: the bar under its cells */
    if (cu_sq.hk)
        s->lm_pos = cu_sq.hstep, s->lm_ed = 1;
    else if (cr_snap.lcap == CRL_CAP_STEP)
        s->lm_pos = (uint16_t)(cr_snap.sq_cur | (cu_blink(now) ? 0u : CR_LM_CUR_OFF));
    else
        s->lm_pos = CR_LM_CUR_OFF;
    if (cu_playing() && ph < SQ_STEPS)
        s->lm_pos |= CR_LM_PLAY(ph);
}
static void cu_sq_strip(cr_screen_t *s, uint32_t n)   /* the strip: the tracks (5) or the patterns (16) */
{
    uint32_t t, k;
    s->lm_nslot = (uint8_t)n;
    if (n == SQ_TRACKS) {
        for (t = 0; t < SQ_TRACKS; t++)
            for (k = 0; k < SQ_STEPS; k++)
                if (cu_sq_st(t, k)->vel) {
                    s->lm_used |= (uint16_t)(1u << t);
                    break;
                }
        s->lm_slot = (uint8_t)cu_sq_t();
        return;
    }
    s->lm_used = (uint16_t)((cs.loop_used & ~(1u << cs.loop_slot)) |
                            (cu_sq_has_steps(&csq.p) && !cu_sq.q ? 1u << cs.loop_slot : 0u));
    s->lm_slot = (uint8_t)(cu_sq.q ? cu_sq.qfrom : cs.loop_slot);
    s->lm_jump = (uint8_t)(cu_sq.q ? cu_sq.q : 0u);
    s->lm_dirty = (uint8_t)(cr_snap.ldirty ? cs.loop_slot + 1u : 0u);
}
static void cu_sq_cells(cr_screen_t *s, const char *const lb[4], uint32_t hot)
{
    uint32_t k;
    for (k = 0; k < 4u; k++)
        if (lb[k][0]) {
            s->cell[0][k].flags = CR_CF_ON;
            cu_cpy(s->cell[0][k].label, lb[k], sizeof s->cell[0][k].label);
        }
    cu_hot_row(s, hot);
}
static void cu_sq_step_cells(cr_screen_t *s, uint32_t t, const sq_step_t *e)
{
    static const char *const LB[2][4] = {{"Note", "Length", "Velocity", "Chance"}, {"Ratchet", "Condition", "Voicing", ""}};
    cr_cell_t *c = s->cell[0];
    uint32_t ch = (e->st1 >> 5) & 7u;
    cu_sq_cells(s, LB[cu_sq.kpage], CU_SQ_HOT);
    if (!e->vel) {
        c[0].flags = c[1].flags = c[2].flags = c[3].flags = (uint16_t)(c[0].flags | CR_CF_DIM);
        return;
    }
    if (cu_sq.kpage) {
        cu_cpy(c[0].value, CU_LE_RAT[e->st0 & 3u], sizeof c[0].value);
        cu_cpy(c[1].value, CU_LE_COND[(e->st0 >> 2) % CRL_NCOND], sizeof c[1].value);
        cu_voic_txt(c[2].value, SQ_IS_CHORD(t) ? (int32_t)(e->st1 & 31u) : -1, sizeof c[2].value);
        return;
    }
    if (t == SQ_T_DRUM)
        cu_cpy(c[0].value, "-", sizeof c[0].value);
    else
        cu_sq_name(e, t, c[0].value, sizeof c[0].value);
    if (t == SQ_T_DRUM)
        cu_cpy(c[1].value, "-", sizeof c[1].value);
    else if (e->len % 4u) {                        /* quarter steps: "1/2", "2 3/4" */
        if (e->len >= 4u)
            cu_int(c[1].value, e->len / 4u, 0, sizeof c[1].value), cu_cat(c[1].value, " ", sizeof c[1].value);
        cu_cat(c[1].value, CU_LE_FRAC[e->len & 3u], sizeof c[1].value);
    } else
        cu_int(c[1].value, e->len / 4u, 0, sizeof c[1].value);
    cu_int(c[2].value, e->vel, 0, sizeof c[2].value);
    c[2].glyph = CR_G_BAR;
    c[2].pct = (uint8_t)(e->vel * 2u);
    cu_int(c[3].value, CRL_CHANCE_PCT(ch), 0, sizeof c[3].value);
    cu_cat(c[3].value, "%", sizeof c[3].value);
    c[3].glyph = CR_G_BAR;
    c[3].pct = (uint8_t)(CRL_CHANCE_PCT(ch) * 255u / 100u);
}
static void cu_sq_value(cr_screen_t *s, const char *a, uint32_t k, uint32_t n)   /* "step 5/16" */
{
    char b[6];
    cu_cpy(s->value, a, sizeof s->value);
    cu_int(b, (int32_t)k, 0, sizeof b);
    cu_cat(s->value, b, sizeof s->value);
    cu_cat(s->value, "/", sizeof s->value);
    cu_int(b, (int32_t)n, 0, sizeof b);
    cu_cat(s->value, b, sizeof s->value);
}
static void cu_sq_grid_screen(cr_screen_t *s, uint32_t now)   /* the GRID (no layer): the selected track's steps */
{
    uint32_t t = cu_sq_t();
    cu_picker(s, CU_SQ_TRK, SQ_TRACKS, t, CR_COL_WHITE, "", "");
    s->kind = CR_K_LOOPMENU;
    s->orient = 1;
    cu_sq_strip(s, SQ_TRACKS);
    cu_sq_steps(s, t, now);
    if (cu_sq.hk) {
        const sq_step_t *e = cu_sq_st(t, cu_sq.hstep);
        cu_sq_name(e, t, s->sub, sizeof s->sub);
        cu_sq_value(s, "step ", cu_sq.hstep + 1u, cu_sq_len(t));
        cu_sq_step_cells(s, t, e);
        cu_cpy(s->foot, cu_sq.kpage ? "2/2 \267 SELECT: page \267 the keys play into it"
                                    : "1/2 \267 SELECT: page \267 the keys play into it", sizeof s->foot);
        return;
    }
    if (cr_snap.lcap == CRL_CAP_STEP) {
        cu_sq_name(cu_sq_st(t, cr_snap.sq_cur), t, s->sub, sizeof s->sub);
        cu_sq_value(s, "step ", cr_snap.sq_cur + 1u, cu_sq_len(t));
        cu_cpy(s->foot, "OCT-: back \267 OCT+: rest \267 REC: done", sizeof s->foot);
        return;
    }
    if (t == SQ_T_DRUM)
        cu_cpy(s->sub, CU_SQ_LANE[cu_sq.lane], sizeof s->sub);
    if (cu_sq.page * 16u >= cu_sq_len(t)) {         /* after the track's end (a tap there brings the end to it) */
        cu_cpy(s->value, "page ", sizeof s->value);
        cu_int(s->value + 5, (int32_t)cu_sq.page + 1, 0, sizeof s->value - 5u);
        cu_cat(s->value, " \267 past the end", sizeof s->value);
    } else
        cu_sq_value(s, "page ", cu_sq.page + 1u, (cu_sq_len(t) + 15u) / 16u);
    if (csq.p.t[t].flags & SQ_TF_MUTE)
        cu_cat(s->value, " \267 muted", sizeof s->value);
    cu_cpy(s->foot, t == SQ_T_DRUM ? "tap: lane on / off \267 F#5: lane \267 hold: set it"
                                   : "tap: step on / off \267 hold: play into it, knobs", sizeof s->foot);
}
static void cu_sq_menu(cr_screen_t *s, uint32_t now)   /* the PATTERN menu (L_LOOP) */
{
    static const char *const LB[CU_SQ_NMPG][4] = {{"Length", "Speed", "Swing", "Mute"}, {"Swing all", "Transpose", "Level", ""},
                                                  {"Beat", "Count-in", "Click", "Meter"}};
    static const char *const BEAT[3] = {"Off", "Click", "Drums"};
    uint32_t t = cu_sq_t(), k;
    const sq_track_t *tr = &csq.p.t[t];
    cr_cell_t *c = s->cell[0];
    const char *pg[CU_SQ_NMPG] = {CU_SQ_TRK[t], "Pattern", "Metronome"};
    cu_picker(s, pg, CU_SQ_NMPG, cu_sq.mpage % CU_SQ_NMPG, CR_COL_WHITE, "", "");
    s->kind = CR_K_LOOPMENU;
    s->orient = 1;
    cu_sq_strip(s, SQ_PATTERNS);
    cu_sq_steps(s, t, now);
    s->lm_lane[2] = 0;
    cu_cpy(s->sub, CU_SQ_TRK[t], sizeof s->sub);
    cu_sq_cells(s, LB[cu_sq.mpage % CU_SQ_NMPG], L_LOOP);
    if (cu_sq.mpage == CU_SQ_MP_METRO) {
        cu_cpy(c[0].value, BEAT[cs.metro ? 1u + (cs.beat_preset == 1u) : 0u], sizeof c[0].value);
        cu_cpy(c[1].value, cs.loop_count_in ? "On" : "Off", sizeof c[1].value);
        cu_int(c[2].value, cs.metro_vol, 0, sizeof c[2].value);
        cu_cpy(c[3].value, CU_SIG[cs.metro_sig % CRL_NSIG], sizeof c[3].value);
    } else if (cu_sq.mpage == CU_SQ_MP_PAT) {
        for (k = 0; k < SQ_TRACKS && csq.p.t[k].swing == csq.p.swing; k++)
            ;
        if (k < SQ_TRACKS)                         /* (a track's own since: "mixed") */
            cu_cpy(c[0].value, "mixed", sizeof c[0].value);
        else {
            cu_int(c[0].value, csq.p.swing, 0, sizeof c[0].value);
            cu_cat(c[0].value, "%", sizeof c[0].value);
        }
        cu_int(c[1].value, csq.p.transpose, csq.p.transpose != 0, sizeof c[1].value);
        cu_int(c[2].value, cs.loop_level, 0, sizeof c[2].value);
        cu_cat(c[2].value, "%", sizeof c[2].value);
    } else {
        cu_int(c[0].value, tr->len, 0, sizeof c[0].value);
        cu_cpy(c[1].value, CU_SQ_SPEED[tr->speed % SQ_NSPEED], sizeof c[1].value);
        cu_int(c[2].value, tr->swing, 0, sizeof c[2].value);
        cu_cat(c[2].value, "%", sizeof c[2].value);
        cu_cpy(c[3].value, tr->flags & SQ_TF_MUTE ? "On" : "Off", sizeof c[3].value);
    }
    cu_cpy(s->foot, cu_sq.cpy ? "OCT+: copy over it \267 OCT-: no" : "keys: pattern, track \267 GLO + key: copy",
           sizeof s->foot);
}
static void cu_sq_header(cr_screen_t *s)           /* the top line: "P3 \267 T4" and the transport */
{
    const cr_snap_t *sn = &cr_snap;
    char b[8];
    cu_cpy(s->mid, "P", sizeof s->mid);
    cu_int(b, (int32_t)cs.loop_slot + 1, 0, sizeof b);
    cu_cat(s->mid, b, sizeof s->mid);
    if (cu_sq_t()) {
        cu_cat(s->mid, " \267 T", sizeof s->mid);
        cu_int(b, (int32_t)cu_sq_t() + 1, 0, sizeof b);
        cu_cat(s->mid, b, sizeof s->mid);
    }
    s->mid_col = CR_COL_RED;
    s->right[0] = 0;
    if (cu_sq.q) {
        cu_cpy(s->right, "next: P", sizeof s->right);
        cu_int(b, (int32_t)cu_sq.q, 0, sizeof b);
        cu_cat(s->right, b, sizeof s->right);
    } else if (sn->lcap == CRL_CAP_STEP)
        cu_cpy(s->right, "Rec \267 Step", sizeof s->right);
    else if (sn->lcap == CRL_CAP_COUNTIN)
        cu_cpy(s->right, "Rec", sizeof s->right);
    else if (sn->lstate == CRL_PLAYING) {
        cu_cpy(s->right, sn->lcap == CRL_CAP_OD ? "Rec " : "Play ", sizeof s->right);
        cu_int(b, (int32_t)sn->lbar, 0, sizeof b);
        cu_cat(s->right, b, sizeof s->right);
        cu_cat(s->right, ".", sizeof s->right);
        cu_int(b, (int32_t)sn->lbeat, 0, sizeof b);
        cu_cat(s->right, b, sizeof s->right);
    }
    s->right_col = (uint8_t)(sn->lcap != CRL_CAP_NONE ? CR_COL_RED : CR_COL_WHITE);
}

/* the View with T4 selected (cr_ui.c cu_view_screen): the kit seen from the stool (cr_draw.c cr_p_kit), each piece lit
 * as its sound is heard, from the steps, the drum keys or the beat, fading over 160 ms (at once with Motion off). The
 * hits made while another screen showed light nothing */
static struct { uint8_t n[5]; uint32_t t[5], seen; } cu_kit;
static void cu_sq_kit(cr_screen_t *s, uint32_t now)
{
    s->kind = CR_K_KIT;
#if CR_DRUMS
    {
        uint32_t i, fresh = now - cu_kit.seen < 200u;
        cu_kit.seen = now;
        for (i = 0; i < 5u; i++) {
            uint32_t dt;
            if (crd_shitn[i] != cu_kit.n[i]) {
                cu_kit.n[i] = crd_shitn[i];
                if (fresh) cu_kit.t[i] = now | 1u;
            }
            dt = now - cu_kit.t[i];
            if (cu_kit.t[i] && dt < 160u)
                s->kit[i] = (uint8_t)(cr_motion == CR_MOTION_OFF ? 255u : 255u * (160u - dt) / 160u);
        }
    }
#else
    (void)now;
#endif
}

/* ------------------------------------------------------------ the LEDs --- */
/* the keys' LEDs in the GRID and the PATTERN menu (cr_ui.c cr_leds): 1 when they were set here */
static int cu_sq_leds(uint8_t *nl, uint8_t *nd, uint8_t *own, uint32_t blink)
{
    uint32_t k, t = cu_sq_t(), l = cu_layer();
    if (l == L_LOOP) {                             /* the patterns: lit = steps, blinking = open; the tracks */
        for (k = 0; k < 16u; k++) {
            cu_led(nd, CU_LK(CU_SQ_WK[k]), 1);
            if (k == cs.loop_slot ? blink : (cs.loop_used >> k) & 1u)
                cu_led(own, CU_LK(CU_SQ_WK[k]), 1);
        }
        for (k = 0; k < SQ_TRACKS; k++)
            cu_led(k == t ? nl : nd, CU_LK(CU_SQ_BK[k]), 1);
        return 1;
    }
    if (l || !cu_sq.grid || cu.opt_open || cu.page != PG_NONE || cu_sq.hk)
        return 0;
    for (k = 0; k < 16u; k++) {                    /* the page's steps: lit = filled, the playhead blinking */
        uint32_t st = cu_sq.page * 16u + k;
        const sq_step_t *e = cu_sq_st(t, st);
        int on = st < cu_sq_len(t) && e->vel && (t != SQ_T_DRUM || ((e->root >> cu_sq.lane) & 1u));
        if (cu_playing() && cr_snap.sq_k[t] == st)
            on = (int)blink;
        if (st < cu_sq_len(t))
            cu_led(nd, CU_LK(CU_SQ_WK[k]), 1);
        if (on)
            cu_led(own, CU_LK(CU_SQ_WK[k]), 1);
    }
    for (k = 0; k < SQB_N; k++) {                  /* the track, the page, MUTE */
        int on = k <= SQB_T4 ? k == t : k <= SQB_P4 ? k - SQB_P1 == cu_sq.page
               : k == SQB_MUTE ? (csq.p.t[t].flags & SQ_TF_MUTE) != 0 : t == SQ_T_DRUM;
        cu_led(on ? nl : nd, CU_LK(CU_SQ_BK[k]), 1);
    }
    return 1;
}

/* ------------------------------------------------------------ the drums' fill --- */
/* SEQ held, the Beat page, OCT+: T4 from Grids' map at its settings (cr_drum.c crd_beat_at): 32 steps, KICK, SNARE +
 * CLAP, HAT (OPEN when accented), accents loud. REC held takes it back */
static void cu_sq_fill(void)
{
#if CR_DRUMS
    uint32_t st, a;
    if (csq_stage_busy) {
        cu_message("busy: one moment", CR_COL_RED);
        return;
    }
    memset(&csq_tstage, 0, sizeof csq_tstage);
    csq_tstage.len = 32;
    csq_tstage.speed = SQ_SPEED_16;    /* (the map's sixteenths) */
    csq_tstage.swing = csq.p.t[SQ_T_DRUM].swing;   /* (T4's swing kept) */
    for (st = 0; st < 32u; st++) {
        uint32_t lanes = 0, acc = 0, h;
        if ((a = crd_beat_at(0, st)) != 0)
            lanes |= 1u << SQ_KICK, acc |= a == 2u;
        if ((a = crd_beat_at(1, st)) != 0)
            lanes |= 1u << SQ_SNARE | 1u << SQ_CLAP, acc |= a == 2u;
        if ((h = crd_beat_at(2, st)) != 0)
            lanes |= h == 2u ? 1u << SQ_OPEN : 1u << SQ_HAT;
        if (!lanes)
            continue;
        csq_tstage.s[st].root = (uint8_t)lanes;
        csq_tstage.s[st].vel = (uint8_t)(acc ? 110u : 80u);
        csq_tstage.s[st].len = 4;
    }
    csq_stage_busy = 1;
    cr_post(CRE_LOOP, SQ_OP_FILL, SQ_T_DRUM, 0);
    cu_message("T4 filled", CR_COL_GREEN);
    cu_trace("seq: T4 filled from the map\n");
#endif
}

static void cu_sq_init(void)
{
    cu_sq.follow = 1;
}
