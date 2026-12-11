/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca) */
/* Host test of JU-06 played as a Juno-106 (docs/VA.md "JU-06"; GitHub issue 81, 2026-12-02), on the firmware as the
 * emulator builds it:
 * - its editor is the panel (design/layouts/designs/ju06-panel.json, compiled by tools/gen_layout.py; cr_pages.c
 *   cp_deep): 9 pages of copies of the VA's descriptors, field for field; the blob and its size the VA's; the VA keeps
 *   its own screens;
 * - the screens DCO, VCF (under the filter's curve), ENV (under the envelope), LFO, MOD (then EXPR), their titles;
 * - every cell turned through KNOB 1..4: its VA parameter moves, the sound is edited, the cell hot with its label;
 * - one envelope: the panel's ENV (ENV 2) sets ENV 1 (the VCA's) too, and its macros, unless ENV 1 is the VCA's gate;
 *   the VCA row sets ENV 1 alone; RANGE (OSC 1's COARSE, OPT snaps octaves) moves the pulse and the sub, not the noise;
 *   LFO 1's RATE and DELAY set LFO 3's (the mod wheel's vibrato: INIT JU-06's MOD 4 MODW -> DEP3, MOD 5 LFO3 -> PITCH);
 *   none of this on the VA;
 * - its presets (ju06_presets.h: INIT JU-06 and the Juno-106's factory patches): each one's patch whole (its masks and
 *   values read to the end of the data, every value in its range), its macros and ENV 1 the patch's, its name 1..12
 *   characters and its own, its sends the chorus alone; va_track_loaded loads its patch on its macros;
 * - the chorus a JU-06 sound carries: saved, the part's CHORUS amount in its record (FX off too); loaded, the part's
 *   CHORUS send, its reverb and delay left; a JU-06 preset sets it too (its chorus), INIT JU-06 not; a VA sound leaves
 *   the sends (the 0.18 rule). */
#include <os/lock.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../tools/emu/emu_hooks.h"

emu_hal_t emu_hal;
const int8_t emu_keymap[6][EMU_NCOL] = {
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    { 5, 11,  4, 10,  3,  9,  2,  8, -1, -1, -1},
    {34, 35, 36, 37, 38, 40, 39, 13,  7,  6, 12},
    {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
    { 0,  1, 15, 14, 17, 16, 19, 18, 20, 21, 22},
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
};
#include "../tools/emu/emu_firmware.h"

static int fails, checks;
#define OK(c, ...)                                                      \
    do {                                                                \
        checks++;                                                       \
        if (!(c)) {                                                     \
            fails++;                                                    \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);               \
        } else {                                                        \
            printf("ok   ");                                            \
        }                                                               \
        printf(__VA_ARGS__);                                            \
        printf("\n");                                                   \
    } while (0)

static int same_str(const char *a, const char *b) { return a == b || (a && b && !strcmp(a, b)); }
static int same_desc(const param_desc_t *a, const param_desc_t *b)
{
    int32_t i;
    if (!same_str(a->label, b->label) || a->fmt != b->fmt || a->min != b->min || a->max != b->max || a->def != b->def ||
        !same_str(a->unit, b->unit) || !a->names != !b->names)
        return 0;
    for (i = 0; a->names && i <= a->max - a->min; i++)
        if (!same_str(a->names[i], b->names[i]))
            return 0;
    return 1;
}
/* the editor on group g, screen k, lane ln */
static void at(uint32_t g, uint32_t k, uint32_t ln)
{
    cx.grp[0] = (uint8_t)g;
    cx.scr[0][g] = (uint8_t)k;
    cx.lane[0][g] = (uint8_t)ln;
    cx.hot_r = 0;
}
static uint32_t fx_ix(uint32_t send)
{
    uint32_t i;
    for (i = 0; i < CU_NFX && CU_FX[i].send != send; i++)
        ;
    return i;
}

int main(void)
{
#if FELUCCA_JU06
    static cr_screen_t s;
    track_t *t = &trk[CR_PART_CHORD];
    const eng_deep_t *b = ENGINES[ENGI_JU06]->deep, *d;
    const cr_layc_t *L = &CR_LAYC[1];
    uint32_t g, k, ln, c, ns, turned = 0, inert = 0, bad = 0, copies = 0;
    uint32_t bp, bc;
    uint8_t b0[ENG_BLOB_MAX], b1[ENG_BLOB_MAX];
    ce_scr_t sc;
    int16_t v[P_COUNT];
    int32_t a0;

    emu_flash_open();
    memset(emu_flash, 0xFF, sizeof emu_flash);
    cr_bank_boot();
    cr_settings_boot();
    cr_ui_init();
    cu_pool_load(0, ENGI_JU06, 0);                   /* INIT JU-06 */
    cu_edit_open(0);
    d = cp_deep(t);

    /* the served pages */
    OK(L->engine == ENGI_JU06 && b == &VA_DEEP && d == &cp_lay_deep[1] && ce_deep(t) == d && d->npages == 9u &&
       d->pages == &CR_LAYC_PAGES[L->page0] && d->screens == &CR_LAYC_SCREENS[L->screen0] && d->nscreens == 5u &&
       d->get == cp_lay_get && d->set == cp_lay_set && d->blob_size == VA_BLOB && d->blob_get == b->blob_get &&
       d->blob_set == b->blob_set && d->blob_preset == b->blob_preset && !memcmp(d->section, L->section, 8),
       "JU-06: the editor's pages are its panel's (9, 5 screens), its blob the VA's (%u bytes)", (unsigned)d->blob_size);
    for (k = 0, bad = 0; k < d->npages; k++)
        for (c = 0; c < 4u; c++)
            if (cp_lay_src(t, k, c, &bp, &bc)) {
                copies++;
                if (!same_desc(&d->pages[k].col[c], &b->pages[bp].col[bc]) || d->desc(t, k, c) != b->desc(t, bp, bc))
                    bad++;
            }
    OK(!bad && copies == 33u, "JU-06: each of the panel's 33 columns a copy of its VA descriptor, field for field (HPF, CHORUS, "
       "JUNO among them; the times by JUNO's desc); the knob steps by the VA's own");
    cu_pool_load(0, ENGI_VA, 0);
    OK(cp_deep(t) == &VA_DEEP, "the VA keeps its own pages and screens");
    cu_pool_load(0, ENGI_JU06, 0);

    /* the screens */
    {
        static const struct { uint32_t g; const char *title; uint32_t wide, lanes; } W[] = {
            {CE_OSC, "DCO", CR_W_NONE, 2}, {CE_FILT, "VCF", CR_W_FILTER, 2}, {CE_ENV, "ENV", CR_W_ENV, 2},
            {CE_LFO, "LFO", CR_W_NONE, 1}, {CE_MOD, "MOD", CR_W_NONE, 2}};
        for (k = 0, bad = 0; k < NELEM(W); k++) {
            at(W[k].g, 0, 0);
            ce_screen(&s, cu_now());
            ce_scr(t, W[k].g, 0, &sc);
            if (strcmp(s.page, W[k].title) || s.wide != W[k].wide || s.kind != CR_K_EDIT8 || sc.n != W[k].lanes ||
                ce_scr(t, W[k].g, 0, &sc) != (W[k].g == CE_MOD ? 2u : 1u)) {
                bad++;
                printf("  screen %s: \"%s\" wide %u kind %u lanes %u\n", CE_SEC_NAME[W[k].g], s.page, s.wide, s.kind, sc.n);
            }
        }
        OK(!bad, "the screens DCO, VCF under the filter's curve, ENV under the envelope, LFO, MOD then EXPR");
    }

    /* every cell turned */
    b->blob_get(t, b0);
    for (g = 0, bad = 0; g <= CE_MOD; g++) {
        ns = ce_scr(t, g, 0, &sc) - (g == CE_MOD);
        for (k = 0; k < ns; k++) {
            const eng_screen_t *h;
            ce_scr(t, g, k, &sc);
            h = ce_plan(d, sc.hs);
            for (ln = 0; ln < sc.n; ln++)
                for (c = 0; c < 4u; c++) {
                    uint32_t pg = sc.pg[ln];
                    at(g, k, ln);
                    psnd[0].edited = 0;
                    if (!cp_lay_src(t, pg, c, &bp, &bc)) {
                        b->blob_get(t, b1);
                        ce_knob(c, 3, 0);
                        {
                            uint8_t b2[ENG_BLOB_MAX];
                            b->blob_get(t, b2);
                            if (memcmp(b1, b2, b->blob_size) || cx.hot_r || psnd[0].edited) bad++;
                        }
                        inert++;
                    } else {
                        int32_t v0 = b->get(t, bp, bc), v1, dir = v0 >= b->pages[bp].col[bc].max ? -1 : 1;
                        ce_knob(c, dir, 0);
                        v1 = b->get(t, bp, bc);
                        ce_screen(&s, cu_now());
                        if (v1 == v0 || !psnd[0].edited || cx.hot_r != ln + 1u || cx.hot_c != c || s.kind != CR_K_EDIT8 ||
                            !h->label[ln][c] || strcmp(s.cell[ln][c].label, h->label[ln][c]) || strcmp(s.page, h->title)) {
                            bad++;
                            printf("  cell %s %u.%u K%u (VA page %u col %u): %d -> %d, edited %u, hot %u.%u, \"%s\"\n",
                                   CE_SEC_NAME[g], (unsigned)k + 1u, (unsigned)ln + 1u, (unsigned)c + 1u, (unsigned)bp,
                                   (unsigned)bc, (int)v0, (int)v1, psnd[0].edited, cx.hot_r, cx.hot_c, s.cell[ln][c].label);
                        }
                        turned++;
                    }
                }
        }
    }
    OK(turned == 33u && inert == 9u * 4u - 33u && !bad, "every cell of the panel turned through KNOB 1..4 (%u): its VA "
       "parameter moves, the sound edited, the cell hot with the panel's label; the empty slots (%u) inert", turned, inert);
    b->blob_get(t, b1);
    OK(memcmp(b0, b1, b->blob_size) != 0, "the patch blob carries the edits");

    /* one envelope */
    cu_pool_load(0, ENGI_JU06, 0);
    at(CE_ENV, 0, 0);
    ce_knob(0, 5, 0);                                /* ATTACK */
    ce_knob(1, -3, 0);                               /* DECAY */
    ce_knob(3, 4, 0);                                /* RELEASE */
    OK(b->get(t, 12, 0) > 20 && b->get(t, 10, 0) == b->get(t, 12, 0) && b->get(t, 12, 1) < 12 &&
       b->get(t, 10, 1) == b->get(t, 12, 1) && b->get(t, 12, 3) > 73 && b->get(t, 10, 3) == b->get(t, 12, 3) &&
       t->p[P_E6] == b->get(t, 10, 0) && t->p[P_E7] == b->get(t, 10, 3),
       "ENV (the Juno's): ATTACK, DECAY, RELEASE set ENV 2 and ENV 1 alike (A %d, D %d, R %d), the macros ATK REL with them",
       (int)b->get(t, 10, 0), (int)b->get(t, 10, 1), (int)b->get(t, 10, 3));
    a0 = b->get(t, 12, 3);
    at(CE_ENV, 0, 1);
    ce_knob(3, -10, 0);                              /* VCA REL */
    OK(b->get(t, 10, 3) < a0 && b->get(t, 12, 3) == a0, "the VCA row sets ENV 1 alone (REL %d, ENV 2's %d)",
       (int)b->get(t, 10, 3), (int)a0);
    a0 = b->get(t, 12, 0);
    b->set(t, 10, 0, 6);                             /* the VCA's GATE (web/fm1juno.js) */
    b->set(t, 10, 1, 0);
    b->set(t, 10, 2, 127);
    b->set(t, 10, 3, 16);
    at(CE_ENV, 0, 0);
    ce_knob(0, 7, 0);
    ce_knob(2, -20, 0);
    OK(b->get(t, 12, 0) > a0 && b->get(t, 12, 2) < 127 && b->get(t, 10, 0) == 6 && b->get(t, 10, 2) == 127 &&
       b->get(t, 10, 3) == 16, "with the VCA on the gate (ATK 6, DEC 0, SUS 127, REL 16), ENV sets ENV 2 alone");

    /* RANGE */
    cu_pool_load(0, ENGI_JU06, 0);
    b->set(t, 4, 2, -12);                            /* OSC 3 an octave down (the sub) */
    b->set(t, 7, 0, 2);                              /* OSC 4 NOISE */
    at(CE_OSC, 0, 1);
    ce_knob(3, 1, 1);                                /* RANGE, OPT held: an octave */
    OK(b->get(t, 0, 2) == 12 && b->get(t, 2, 2) == 12 && b->get(t, 4, 2) == 0 && b->get(t, 6, 2) == 0,
       "RANGE (OPT: an octave up, 4'): OSC 1 +12, the pulse +12, the sub to 0, the noise left (%d %d %d %d)",
       (int)b->get(t, 0, 2), (int)b->get(t, 2, 2), (int)b->get(t, 4, 2), (int)b->get(t, 6, 2));
    ce_knob(3, -2, 1);
    OK(b->get(t, 0, 2) == -12 && b->get(t, 2, 2) == -12 && b->get(t, 4, 2) == -24, "RANGE two octaves down (16'): the "
       "sub at -24");

    /* the mod wheel's vibrato (web/fm1juno.js): MOD 4 MODW -> DEP3, MOD 5 LFO3 -> PITCH; LFO 3 at LFO 1's RATE, DELAY */
    cu_pool_load(0, ENGI_JU06, 0);
    OK(b->get(t, 27, 0) == VS_MODW && b->get(t, 27, 1) == VD_DEP1 + 2 && b->get(t, 27, 2) == 6300 &&
       b->get(t, 28, 0) == VS_LFO1 + 2 && b->get(t, 28, 1) == VD_PITCH && b->get(t, 28, 2) == 560 &&
       b->get(t, 20, 2) == 0 && b->get(t, 20, 0) == b->get(t, 18, 0),
       "INIT JU-06: MOD 4 MODW -> DEP3 63, MOD 5 LFO3 -> PITCH 5.6, LFO 3 at DEPTH 0 and LFO 1's RATE");
    at(CE_LFO, 0, 0);
    ce_knob(0, -9, 0);                               /* RATE */
    ce_knob(1, 12, 0);                               /* DELAY */
    OK(b->get(t, 18, 0) < 96 && b->get(t, 20, 0) == b->get(t, 18, 0) && b->get(t, 18, 3) > 0 &&
       b->get(t, 20, 3) == b->get(t, 18, 3) && b->get(t, 20, 2) == 0,
       "the panel's LFO RATE and DELAY set LFO 3's too (RATE %d, FADE %d), its DEPTH left at 0", (int)b->get(t, 20, 0),
       (int)b->get(t, 20, 3));

    /* none of this on the VA */
    cu_pool_load(0, ENGI_VA, 0);
    a0 = VA_DEEP.get(t, 10, 0);
    bp = (uint32_t)VA_DEEP.get(t, 20, 0);
    VA_DEEP.set(t, 12, 0, a0 + 9);
    VA_DEEP.set(t, 0, 2, 12);
    VA_DEEP.set(t, 18, 0, VA_DEEP.get(t, 18, 0) + 9);
    OK(VA_DEEP.get(t, 10, 0) == a0 && VA_DEEP.get(t, 2, 2) == 0 && VA_DEEP.get(t, 20, 0) == (int32_t)bp,
       "the VA: ENV 2, OSC 1's COARSE and LFO 1's RATE move nothing else");

    /* the presets */
    {
        uint32_t k, j, c, bad = 0;
        const uint8_t *e, *dd = JU06_PDATA;
        for (e = JUP_INIT; *e != 0xFFu; e += 2)
            if (e[0] >= VA_NP || (int8_t)e[1] < va_range(e[0]).min || (int8_t)e[1] > va_range(e[0]).max)
                bad++;
        for (c = 0; c < JU06_NCOL; c++)
            if (JU06_COLS[c] >= VA_NP || (c && JU06_COLS[c] <= JU06_COLS[c - 1]))
                bad++;
        OK(!bad && ENG_JU06.npresets == JU06_NPRESETS && JU06_NPRESETS == 118u && JU06_MASK * 8u >= JU06_NCOL,
           "JU-06's presets: %u, INIT JU-06's pairs and the %u columns in range", (unsigned)JU06_NPRESETS, (unsigned)JU06_NCOL);
        for (k = 0; k < JU06_NPRESETS; k++) {
            const preset_t *pr = &JU06_PRESETS[k];
            int8_t p[VA_NP], q[VA_NP];
            uint8_t vb[VA_BLOB];
            const uint8_t *m = dd;
            dd += JU06_MASK;
            for (c = 0; c < JU06_NCOL; c++)
                if ((m[c >> 3] >> (c & 7u)) & 1u) {
                    va_rng_t r = va_range(JU06_COLS[c]);
                    bad += (int8_t)*dd < r.min || (int8_t)*dd > r.max;
                    dd++;
                }
            for (c = JU06_NCOL; c < JU06_MASK * 8u; c++)
                bad += (m[c >> 3] >> (c & 7u)) & 1u;
            va_preset_patch_of(ENGI_JU06, k, p);
            va_pack(p, vb);
            bad += !va_blob_ok(vb) || !va_unpack(vb, q) || memcmp(p, q, VA_NP);
            for (j = 0; j < 8u; j++)
                bad += pr->e[j] != p[VA_MACRO[j]];
            bad += pr->env[0] != p[VA_ENV(0, VE_ATK)] || pr->env[1] != p[VA_ENV(0, VE_DEC)] ||
                   pr->env[2] != p[VA_ENV(0, VE_SUS)] || pr->env[3] != p[VA_ENV(0, VE_REL)];
            bad += !pr->name[0] || strlen(pr->name) > 12u || pr->fx[0] || pr->fx[2] || pr->fx[3] || pr->fx[1] > 128u ||
                   !pr->fx[1] != !k || pr->mono || pr->pat;
            for (j = 0; j < k; j++)
                bad += !strcmp(JU06_PRESETS[j].name, pr->name);
        }
        OK(!bad && dd == JU06_PDATA + sizeof JU06_PDATA, "JU-06's presets: each patch whole and in range (the data read to its "
           "end), its macros and ENV 1 the patch's, its name its own (1..12), its sends its chorus (INIT none)");
        t->eng_req = (uint8_t)ENGI_JU06;
        t->preset = 77;
        for (k = 0; k < 8u; k++)
            t->p[P_E0 + k] = JU06_PRESETS[77].e[k];
        va_track_loaded(t);
        {
            int8_t p[VA_NP];
            va_preset_patch_of(ENGI_JU06, 77, p);
            OK(!memcmp(va_patch[0], p, VA_NP), "va_track_loaded: preset 77 (%s) on its macros: its patch", JU06_PRESETS[77].name);
        }
    }

    /* the chorus a JU-06 sound carries */
    {
        uint32_t ich = fx_ix(P_CHOR), irev = fx_ix(P_REV), idly = fx_ix(P_DLY), pos;
        cu_pool_load(0, ENGI_JU06, 0);
        cs.fx_amt[ich] = 80;
        cs.fx_on = 0;                                /* (FX off: the track's sends 0, the amounts kept) */
        cu_fx_apply();
        OK(cu_store(t, 0, 126, "JU CHORUS", 0) == 0 && up_rec(126)->engine == ENGI_JU06, "a JU-06 sound saved with FX off");
        up_values(up_rec(126), v);
        OK(v[P_CHOR] == 80, "its record carries the part's CHORUS amount (%d), not the track's 0", (int)v[P_CHOR]);
        cs.fx_on = 1;
        cs.fx_amt[ich] = 10;
        cs.fx_amt[irev] = 33;
        cs.fx_amt[idly] = 21;
        cu_fx_apply();
        pos = pool_pos_slot(ENGI_JU06, 126);
        cu_pool_load(0, ENGI_JU06, pos);
        OK(pos == 118u && psnd[0].slot == 126 && cs.fx_amt[ich] == 80 && cs.fx_amt[irev] == 33 && cs.fx_amt[idly] == 21 &&
           t->p[P_CHOR] == 80, "loaded: the part's CHORUS send its (80), the reverb and the delay left (33, 21)");
        cu_pool_load(0, ENGI_JU06, 0);
        OK(cs.fx_amt[ich] == 80, "INIT JU-06 (a factory sound) leaves the sends");
        cs.fx_amt[ich] = 10;
        cu_pool_load(0, ENGI_JU06, 5);
        OK(!strcmp(psnd[0].name, "MOVING STRGS") && cs.fx_amt[ich] == 0 && cs.fx_amt[irev] == 33 && cs.fx_amt[idly] == 21 &&
           t->p[P_CHOR] == 0 && b->get(t, 23, 1) == 2, "a JU-06 preset (MOVING STRGS, chorus II): the Juno's chorus II in its patch "
           "(0.46-ju06.5), the part's CHORUS send 0, the reverb and the delay left");
        cu_pool_load(1, ENGI_JU06, 1);
        OK(!strcmp(psnd[1].name, "BRASS") && trk[CR_PART_BASS].p[P_CHOR] == 0 && b->get(&trk[CR_PART_BASS], 23, 1) == 1,
           "on the bass part (BRASS, chorus I): its patch's chorus I, its track's CHORUS 0");
        cu_pool_load(0, ENGI_VA, 1);
        cs.fx_amt[ich] = 80;
        cu_fx_apply();
        OK(cb_store(t, 0, 125, "VA CHORUS", 0) == 0, "a VA sound saved with CHORUS 80");
        cs.fx_amt[ich] = 10;
        cu_fx_apply();
        cu_pool_load(0, ENGI_VA, pool_pos_slot(ENGI_VA, 125));
        OK(psnd[0].slot == 125 && cs.fx_amt[ich] == 10, "a VA sound leaves the part's sends (the 0.18 rule)");
    }
    printf("cr_ju06: %d checks, %d failed\n", checks, fails);
    return fails != 0;
#else
    printf("cr_ju06: no JU-06 in this build\n");
    return 0;
#endif
}
