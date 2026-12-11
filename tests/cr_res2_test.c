/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca) */
/* Host test of the FM-1's second resource region refused (HISTORY 3y296; firmware/src/cr_res.h CR_RES2,
 * docs/BOOT-SAFETY.md "The second resource region"), on the firmware as the emulator builds it, compiled with CR_RES2 1
 * and the tables the device keeps there named here (CR_RES2_IN: the host has no XIP window). With cr_res2_ok 1 every
 * reader gets the tables as the emulator does; with 0 (cr_shim.c cr_res2_boot refused the region: a cut install the
 * stub did not catch, the Transporter's rescue, a region of another build) none reads them:
 *   - the factory presets of FM6, VA, CZ-1 and PROPHET: their names "NO PRESET" (the pool, PRESETS, the reset
 *     question), a load gives the engine's defaults (VA: the init patch, FM6: the init voice), the counts and the
 *     pool's places as before; QUAD and GRAIN (in the image) as before
 *   - FM6's factory voices F1..F24: the init voice
 *   - the kerning of M and CRB: none (S's, the fallback font's, as before)
 *   - the classic layouts (cr_layout.h CR_LAYC_RES: their sources, screens, value names): none served, P5 and JU-06
 *     edited on their own pages (JU-06 the VA's)
 * The power-on runs through it, and a sound saved before still loads as it was.
 * The third region (cr_res.h CR_RES3, 2026-12-08: JU-06's factory presets, CR_RES3_IN the same way; since 0.46-ju06.5
 * GRAIN's and WHEEL's lists too, choralroot.c RES_PRESET_SMK; QUAD's stay in the image) refused alone (cr_res3_ok 0):
 * JU-06's, GRAIN's and WHEEL's presets read NO PRESET (JU-06's load the init patch), the counts kept; the second
 * region's readers and QUAD's as before. Both refused: every list above and these. */
#include <os/lock.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define CR_RES2 1
static int t_res2_in(const void *p);
#define CR_RES2_IN(p) t_res2_in((const void *)(p))
#define CR_RES3 1
static int t_res3_in(const void *p);
#define CR_RES3_IN(p) t_res3_in((const void *)(p))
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

/* what the device's .res2 holds (firmware/app.ld; the sections RES2_PRESET, RES2_FM6, AF_RES2) */
static int t_res2_in(const void *p)
{
    return p == (const void *)VA_PRESETS || p == (const void *)FM6_PRESETS || p == (const void *)CZ_PRESETS ||
           p == (const void *)P5_TEST_PRESETS || p == (const void *)FM6_FACTORY || p == (const void *)FM6_ROM ||
           p == (const void *)AF_M_KB || p == (const void *)AF_M_KD || p == (const void *)AF_CRB_KB ||
           p == (const void *)AF_CRB_KD || p == (const void *)CR_LAYC_SCREENS || p == (const void *)CR_LAYC_SRC;
}

/* what the FM-1's .res3 holds (RES3_JU06: ju06_presets.h) */
static int t_res3_in(const void *p)
{
#if FELUCCA_JU06
    return p == (const void *)JU06_PRESETS || p == (const void *)JU06_PDATA || p == (const void *)JUP_INIT ||
           p == (const void *)JU06_NAMES || p == (const void *)JU06_COLS || p == (const void *)GRAIN_PRESETS ||
           p == (const void *)WHEEL_PRESETS;
#else
    (void)p;
    return 0;
#endif
}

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

static uint32_t kern_pairs(const aafont_t *f)        /* the font's pairs that kern() finds (a sum of |delta|) */
{
    uint32_t a, b, n = 0;
    for (a = 32; a < 127u; a++)
        for (b = 32; b < 127u; b++) {
            int32_t d = kern(f, a, b);
            n += (uint32_t)(d < 0 ? -d : d);
        }
    return n;
}

int main(void)
{
#if FELUCCA_JU06
    static const uint32_t MOVED[] = {ENGI_VA, ENGI_FM6, ENGI_CZ, ENGI_PROPHET, ENGI_JU06, ENGI_GRAIN, 7u};
    static const uint32_t IN3[] = {ENGI_GRAIN, 7u};   /* (the third region's besides JU-06's) */
    static const uint32_t KEPT[] = {ENGI_QUAD};
#else
    static const uint32_t MOVED[] = {ENGI_VA, ENGI_FM6, ENGI_CZ, ENGI_PROPHET};
    static const uint32_t KEPT[] = {ENGI_QUAD, ENGI_GRAIN};
#endif
    track_t *t = &trk[CR_PART_CHORD];
    uint8_t pk[FM6_PACKED], pk0[FM6_PACKED];
    uint32_t i, k, e, bad, s_kern, m_kern, crb_kern, n0[NELEM(MOVED)];
    char nm[13];
    int16_t saved[P_COUNT];

    emu_flash_open();
    memset(emu_flash, 0xFF, sizeof emu_flash);

    /* ---- the region this build's: as the emulator ---- */
    cr_res2_ok = 1;
    cr_res3_ok = 1;
    cr_bank_boot();
    cr_settings_boot();
    cr_ui_init();
    s_kern = kern_pairs(&AF_S);
    m_kern = kern_pairs(&AF_M);
    crb_kern = kern_pairs(&AF_CRB);
    OK(s_kern && m_kern && crb_kern, "region in place: S, M and CRB kern (|delta| sums %u, %u, %u)", (unsigned)s_kern,
       (unsigned)m_kern, (unsigned)crb_kern);
    cu_pool_load(0, ENGI_VA, pool_pos_factory(ENGI_VA, 0));
    OK(!strcmp(psnd[0].name, VA_PRESETS[0].name) && t->p[P_E0] == VA_PRESETS[0].e[0],
       "region in place: VA's first factory preset loads as %s", VA_PRESETS[0].name);
    OK(cb_store(t, 0, 0, "MY PAD", 0) == 0 && up_used(0), "a sound of it saved into U001");
    memcpy(saved, t->p, sizeof saved);
    for (i = 0; i < NELEM(MOVED); i++)
        n0[i] = pool_count(MOVED[i]);
    fm6_slot_get(0, pk);
    fm6_factory(0, pk0);
    OK(!memcmp(pk, pk0, FM6_PACKED) && memcmp(pk, FM6_INIT, FM6_PACKED), "region in place: FM6's F1 is its factory voice");
    t->eng_req = ENGI_PROPHET;
    OK(cp_deep(t) == &cp_lay_deep[0] && cp_deep(t)->npages == 17u, "region in place: P5's editor its rows (cr_pages.c cp_deep)");
#if FELUCCA_JU06
    t->eng_req = ENGI_JU06;
    OK(cp_deep(t) == &cp_lay_deep[1] && cp_deep(t)->npages == 9u, "region in place: JU-06's editor its panel");
#endif
    t->eng_req = ENGI_VA;
#if FELUCCA_JU06
    {
        uint32_t nj = pool_count(ENGI_JU06), bad3 = 0;
        int8_t ip[VA_NP];
        cu_pool_load(0, ENGI_JU06, pool_pos_factory(ENGI_JU06, 1));
        OK(!strcmp(psnd[0].name, "BRASS") && !strcmp(cu_preset_name(ENGI_JU06, 1), "BRASS") && t->p[P_CHOR] == 0 &&
           ENGINES[ENGI_JU06]->deep->get(t, 23, 1) == 1,
           "region 3 in place: JU-06's first factory preset loads as BRASS, the chorus I (the Juno's, in its patch; the send 0)");

        /* ---- the third refused alone: JU-06's presets go, the second region's stay ---- */
        cr_res3_ok = 0;
        OK(pool_count(ENGI_JU06) == nj && ENGINES[ENGI_JU06]->npresets == JU06_NPRESETS,
           "region 3 refused: JU-06's pool count as before (%u), %u presets", (unsigned)nj, (unsigned)JU06_NPRESETS);
        for (k = 0; k < JU06_NPRESETS; k++) {
            bad3 += strcmp(cu_preset_name(ENGI_JU06, k), "NO PRESET") != 0;
            if (k >= pool_f0(ENGI_JU06)) {
                pool_name(ENGI_JU06, pool_pos_factory(ENGI_JU06, k), nm);
                bad3 += strcmp(nm, "NO PRESET") != 0;
            }
        }
        OK(!bad3, "region 3 refused: JU-06's %u presets read NO PRESET (cu_preset_name, the pool)",
           (unsigned)JU06_NPRESETS);
        for (i = 0; i < NELEM(IN3); i++) {
            e = IN3[i];
            for (k = 0, bad3 = 0; k < ENGINES[e]->npresets; k++)
                bad3 += strcmp(cu_preset_name(e, k), "NO PRESET") != 0;
            OK(!bad3 && ENGINES[e]->npresets, "region 3 refused: %s's %u presets read NO PRESET", ENGINES[e]->name,
               (unsigned)ENGINES[e]->npresets);
        }
        OK(!strcmp(cu_preset_name(ENGI_QUAD, 0), QUAD_PRESETS[0].name), "region 3 refused: FM TONE's presets as before (%s)",
           QUAD_PRESETS[0].name);
        t->p[P_CHOR] = 0;
        cu_pool_load(0, ENGI_JU06, pool_pos_factory(ENGI_JU06, 1));
        va_init_patch(ip);
        for (k = 0; k < 8u; k++)
            ip[VA_MACRO[k]] = va_clampv(VA_MACRO[k], t->p[P_E0 + k]);
        OK(!strcmp(psnd[0].name, "NO PRESET") && t->preset == 1 && !memcmp(va_patch[CR_PART_CHORD], ip, VA_NP) &&
               t->p[P_CHOR] == 0,
           "region 3 refused: a JU-06 factory load plays the init patch under NO PRESET, no chorus, the place kept");
        cu_pool_load(0, ENGI_VA, pool_pos_factory(ENGI_VA, 2));
        OK(!strcmp(psnd[0].name, VA_PRESETS[2].name), "region 3 refused: VA's presets as before (%s)", VA_PRESETS[2].name);
        cu_pool_load(0, ENGI_CZ, pool_pos_factory(ENGI_CZ, 1));
        OK(!strcmp(psnd[0].name, CZ_PRESETS[1].name) && kern_pairs(&AF_M) == m_kern,
           "region 3 refused: CZ-1's presets and M's kerning as before");
        cr_res3_ok = 1;
        cu_pool_load(0, ENGI_JU06, pool_pos_factory(ENGI_JU06, JU06_NPRESETS - 1u));
        OK(!strcmp(psnd[0].name, "OWGAN"), "region 3 in place again: JU-06's last factory preset OWGAN");
        for (i = 0; i < NELEM(IN3); i++) {
            e = IN3[i];
            OK(!strcmp(cu_preset_name(e, pool_f0(e)), ENGINES[e]->presets[pool_f0(e)].name),
               "region 3 in place again: %s's presets (%s)", ENGINES[e]->name, ENGINES[e]->presets[pool_f0(e)].name);
        }
        t->eng_req = ENGI_VA;
        cu_pool_load(0, ENGI_VA, pool_pos_factory(ENGI_VA, 0));
    }
#endif

    /* ---- refused: the power-on, then every reader ---- */
    cr_res2_ok = 0;
    cr_res3_ok = 0;
    cb_booted = 0;                                   /* (a power cycle: the table, the stores, the trims' names) */
    memset(upn, 0, sizeof upn);
    sp_scanned = 0;
    cr_bank_boot();
    cr_settings_boot();
    cr_ui_init();
    cb_init();
    for (k = 0, bad = 0; k < NELEM(CB_TRIM); k++)
        bad += (CB_TRIM[k].engine == ENGI_VA || CB_TRIM[k].engine == ENGI_FM6 || CB_TRIM[k].engine == ENGI_CZ ||
                CB_TRIM[k].engine == ENGI_PROPHET) && cb_trim_k[k] != 0xFFu;
    OK(up_used(0) && !bad, "refused: the power-on runs; U001 is there; the loud presets' trims of the lists in the "
                           "region resolve to none");
    OK(kern_pairs(&AF_S) == s_kern && !kern_pairs(&AF_M) && !kern_pairs(&AF_CRB),
       "refused: no kerning on M and CRB, S's as before");
    for (i = 0; i < NELEM(MOVED); i++) {
        const engine_t *en;
        e = MOVED[i];
        en = ENGINES[e];
        OK(pool_count(e) == n0[i], "%s: the pool's count as before (%u)", en->name, (unsigned)n0[i]);
        for (k = 0, bad = 0; k < en->npresets; k++)
            bad += strcmp(cu_preset_name(e, k), "NO PRESET") != 0;
        for (k = pool_f0(e); k < en->npresets; k++) {
            pool_name(e, pool_pos_factory(e, k), nm);
            bad += strcmp(nm, "NO PRESET") != 0;
        }
        OK(!bad, "%s: each of its %u factory presets is named NO PRESET (cu_preset_name, the pool)", en->name,
           (unsigned)en->npresets);
        for (k = pool_f0(e), bad = 0; k < en->npresets; k++) {
            uint32_t j;
            cu_pool_load(0, e, pool_pos_factory(e, k));
            bad += t->eng_req != e || t->preset != k || strcmp(psnd[0].name, "NO PRESET") != 0;
            for (j = 0; j < 8u; j++)
                bad += t->p[P_E0 + j] != en->edit[j].def;
            bad += t->p[P_SUS] != 127 || t->p[P_ATK] || t->p[P_REL];
        }
        OK(!bad, "%s: a factory load gives the engine's defaults under NO PRESET, the place kept", en->name);
    }
    cu_pool_load(0, ENGI_VA, pool_pos_factory(ENGI_VA, 0));
    {
        int8_t p[VA_NP];
        va_init_patch(p);
        for (k = 0; k < 8u; k++)
            p[VA_MACRO[k]] = va_clampv(VA_MACRO[k], t->p[P_E0 + k]);
        OK(!memcmp(va_patch[CR_PART_CHORD], p, VA_NP), "refused: VA's factory load plays the init patch under the macros");
    }
    for (k = 0, bad = 0; k < FM6_NFAC; k++) {
        fm6_slot_get(k, pk);
        bad += memcmp(pk, FM6_INIT, FM6_PACKED) != 0;
    }
    OK(!bad, "refused: FM6's F1..F%u read as the init voice", (unsigned)FM6_NFAC);
    cu_pool_load(0, ENGI_FM6, pool_pos_factory(ENGI_FM6, 3));
    fm6_poll();
    {
        uint8_t v[FP_SIZE + 1u];
        fm6_unpack(FM6_INIT, v);
        OK(!memcmp(fm6_patch[CR_PART_CHORD], v, FP_SIZE) && fm6_slot[CR_PART_CHORD] == 0,
           "refused: an FM6 factory load plays the init voice (PTCH F1)");
    }
    for (i = 0; i < NELEM(KEPT); i++) {
        e = KEPT[i];
        OK(strcmp(cu_preset_name(e, pool_f0(e)), "NO PRESET") && !strcmp(cu_preset_name(e, pool_f0(e)),
                                                                          ENGINES[e]->presets[pool_f0(e)].name),
           "%s (in the image): its presets as before (%s)", ENGINES[e]->name, ENGINES[e]->presets[pool_f0(e)].name);
    }
    cu_pool_load(0, ENGI_VA, pool_pos_slot(ENGI_VA, 0));
    OK(!strcmp(psnd[0].name, "MY PAD") && !memcmp(&t->p[P_E0], &saved[P_E0], 8 * sizeof saved[0]),
       "refused: U001 saved before loads as it was (MY PAD)");
    t->eng_req = ENGI_PROPHET;
    OK(cp_deep(t) == ENGINES[ENGI_PROPHET]->deep, "refused: P5 edited on its own pages (no layout served)");
#if FELUCCA_JU06
    t->eng_req = ENGI_JU06;
    OK(cp_deep(t) == &VA_DEEP, "refused: JU-06 edited on the VA's pages");
#endif
    cu_pool_load(0, ENGI_VA, pool_pos_slot(ENGI_VA, 0));

    /* ---- this build's again: the tables back ---- */
    cr_res2_ok = 1;
    cr_res3_ok = 1;
    cu_pool_load(0, ENGI_CZ, pool_pos_factory(ENGI_CZ, 1));
    OK(!strcmp(psnd[0].name, CZ_PRESETS[1].name) && kern_pairs(&AF_M) == m_kern,
       "in place again: CZ-1's first factory preset %s, M kerns", CZ_PRESETS[1].name);

    printf("%s: %d of %d checks\n", fails ? "SECOND REGION TEST FAILED" : "second region test passed", checks - fails,
           checks);
    return fails != 0;
}
