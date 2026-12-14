/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca) */
/* Host test of the backup protocol's pattern objects (the step sequencer's firmware, CR_SEQ; firmware/src/cr_backup.c,
 * cr_ui_seq.c; docs/SEQUENCER.md "Data"): the emulator's firmware built with CR_SEQ 1, requests fed to crb_handle as
 * the main loop would (the wire as tests/cr_backup_test.c's). Checks: LIST names 64..71 (two patterns an object) and no
 * loop slot (40..49); GET of each, its CRC as listed; a PUT of size 0 deletes, a PUT puts back, the patterns read back
 * as they were and the used bits follow; refused with nothing written: a loop id (not listed: rc 1), a loop record or a
 * malformed object in a pattern id (rc 2: the lengths, the magic, a byte too many), a size over two packs (rc 1);
 * a power cut during a pattern write (cut before its header; the newest copy damaged): the patterns before it;
 * busy while the sequencer plays or a pattern load is on its way (rc 3). */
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

static uint8_t rx[4096];
static uint32_t rx_n, rx_count;
#define CRB_SEND(p, n) (memcpy(rx, (p), (n)), rx_n = (n), rx_count++)
static unsigned t_stub_ver, t_stub_went, t_uboot_went;
static const char *t_upd_screen;
#define CRB_STUB_VER() t_stub_ver
#define CRB_STUB_GO(w) (t_stub_went = (w))
#define CRB_UPDATE_SCREEN(t) (t_upd_screen = (t))
#define CRB_UBOOT_GO() (t_uboot_went++)
#define CR_SEQ 1
#include "../tools/emu/emu_firmware.h"

static int fails, checks;
#define CHECK(c, ...)                                                   \
    do {                                                                \
        checks++;                                                       \
        if (!(c)) {                                                     \
            fails++;                                                    \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);               \
            printf(__VA_ARGS__);                                        \
            printf("\n");                                               \
        }                                                               \
    } while (0)

/* ------------------------------------------------------------------- the wire --- */
static uint8_t tx[1024];
static uint32_t txn;
static void t_begin(uint32_t cmd) { tx[0] = 0x7D; tx[1] = 0x46; tx[2] = 0x4C; tx[3] = (uint8_t)cmd; txn = 4; }
static void t_b(uint32_t v) { tx[txn++] = (uint8_t)(v & 127u); }
static void t_u32(uint32_t v) { for (int i = 0; i < 5; i++) t_b(v >> (7 * i)); }
static void t_pack(const uint8_t *p, uint32_t n)
{
    while (n) {
        uint32_t k = n > 7u ? 7u : n, m = 0, i;
        for (i = 0; i < k; i++) m |= (uint32_t)(p[i] >> 7) << i;
        t_b(m);
        for (i = 0; i < k; i++) t_b(p[i]);
        p += k; n -= k;
    }
}
static const uint8_t *t_send(uint32_t *n)
{
    uint32_t before = rx_count;
    crb_handle(tx, txn);
    if (rx_count == before || rx_n < 6 || rx[4] != tx[3]) { *n = 0; return 0; }
    *n = rx_n - 6;
    return rx + 5;
}
static uint32_t r32(const uint8_t *p) { return p[0] | p[1] << 7 | p[2] << 14 | (uint32_t)p[3] << 21 | (uint32_t)p[4] << 28; }
static uint32_t unpack(const uint8_t *a, uint32_t na, uint8_t *out)
{
    uint32_t n = 0;
    while (na) {
        uint32_t m = *a++, k;
        na--;
        k = na > 7 ? 7 : na;
        for (uint32_t j = 0; j < k; j++, na--) out[n++] = (uint8_t)(*a++ | ((m >> j) & 1u) << 7);
    }
    return n;
}

typedef struct { uint8_t id; uint32_t size, crc; uint8_t *bytes; } obj_t;
static obj_t man[48];
static uint32_t nman;
static int t_list(void)
{
    uint32_t n, i;
    const uint8_t *a;
    t_begin(65);
    a = t_send(&n);
    if (!a || n < 3 || a[0] != 1 || a[1]) return -1;
    nman = a[2];
    if (n != 3 + nman * 11) return -2;
    for (i = 0; i < nman; i++) {
        const uint8_t *p = a + 3 + i * 11;
        free(man[i].bytes);
        man[i].id = p[0];
        man[i].size = r32(p + 1);
        man[i].crc = r32(p + 6);
        man[i].bytes = 0;
    }
    return 0;
}
static int t_get(uint32_t id, uint32_t off, uint32_t count, uint8_t *out)
{
    uint32_t n;
    const uint8_t *a;
    t_begin(66); t_b(id); t_u32(off); t_b(count & 127); t_b(count >> 7);
    a = t_send(&n);
    if (!a || n < 9 || a[0] != id || r32(a + 2) != off) return -1;
    if (a[1]) return a[1];
    if ((a[7] | a[8] << 7) != (int)count || unpack(a + 9, n - 9, out) != count) return -2;
    return 0;
}
static int t_capture(void)
{
    uint32_t i, off;
    if (t_list()) return -1;
    for (i = 0; i < nman; i++) {
        man[i].bytes = malloc(man[i].size + 1);
        for (off = 0; off < man[i].size; off += 256) {
            uint32_t k = man[i].size - off < 256 ? man[i].size - off : 256;
            if (t_get(man[i].id, off, k, man[i].bytes + off)) return -2;
        }
        if (st_crc32(man[i].bytes, man[i].size) != man[i].crc) return -3;
    }
    return 0;
}
static obj_t *find(uint32_t id)
{
    for (uint32_t i = 0; i < nman; i++) if (man[i].id == id) return &man[i];
    return 0;
}
static int t_put_op(uint32_t op, uint32_t id)
{
    uint32_t n;
    const uint8_t *a;
    t_begin(67); t_b(op); t_b(id);
    a = t_send(&n);
    return a && n == 3 && a[0] == op && a[1] == id ? a[2] : -1;
}
static int t_put_begin(uint32_t id, uint32_t size, uint32_t crc)
{
    uint32_t n;
    const uint8_t *a;
    t_begin(67); t_b(0); t_b(id); t_u32(size); t_u32(crc);
    a = t_send(&n);
    return a && n == 3 && a[0] == 0 && a[1] == id ? a[2] : -1;
}
static int t_put_data(uint32_t id, uint32_t off, const uint8_t *p, uint32_t k)
{
    uint32_t n;
    const uint8_t *a;
    t_begin(67); t_b(1); t_b(id); t_u32(off); t_pack(p, k);
    a = t_send(&n);
    return a && n == 3 && a[0] == 1 && a[1] == id ? a[2] : -1;
}
static int t_put(uint32_t id, const uint8_t *p, uint32_t size)
{
    int rc = t_put_begin(id, size, st_crc32(p, size));
    for (uint32_t off = 0; !rc && off < size; off += 256)
        rc = t_put_data(id, off, p + off, size - off < 256 ? size - off : 256);
    return rc ? rc : t_put_op(2, id);
}

/* ------------------------------------------------------------------ the content --- */
static sq_pat_t pat[3];                              /* patterns 1, 2 and 6 */
static uint8_t pk[3][SQ_PACK_MAX];
static uint32_t pkn[3];
static void make_pats(void)
{
    uint32_t k;
    for (k = 0; k < 3u; k++) cr_seq_pat_init(&pat[k]);
    for (k = 0; k < 16u; k += 4u) {                  /* pattern 1: C major on T1 every beat, a bass on T3 */
        pat[0].t[0].s[k] = (sq_step_t){60, 0, 100, 4, 0, 0};
        pat[0].t[SQ_T_BASS].s[k + 2u] = (sq_step_t){36, 0, 90, 2, 0, 0};
    }
    for (k = 0; k < 16u; k++)                        /* pattern 2: T4, KICK on the beats and HAT between, ratchets */
        pat[1].t[SQ_T_DRUM].s[k] = (sq_step_t){(uint8_t)(k % 4u ? 1u << 3 : 1u), 0, 100, 0, (uint8_t)(k == 15u ? 2u : 0u), 0};
    pat[1].swing = 60;
    pat[2].t[1].len = 12;                            /* pattern 6: T2 12 steps at x2, transposed */
    pat[2].t[1].speed = 5;
    pat[2].t[1].s[11] = (sq_step_t){64, 1, 80, 8, 0, 3};
    pat[2].transpose = -3;
    for (k = 0; k < 3u; k++) pkn[k] = cr_seq_pack(&pat[k], pk[k]);
}
static uint32_t make_obj(uint8_t *o, const uint8_t *a, uint32_t la, const uint8_t *b, uint32_t lb)
{
    o[0] = (uint8_t)la; o[1] = (uint8_t)(la >> 8); o[2] = (uint8_t)lb; o[3] = (uint8_t)(lb >> 8);
    if (la) memcpy(o + 4, a, la);
    if (lb) memcpy(o + 4 + la, b, lb);
    return 4u + la + lb;
}
static int same_pat(uint32_t i, uint32_t k)          /* pattern i as read from flash == pat[k] (their packs) */
{
    static sq_pat_t p;
    static uint8_t b[SQ_PACK_MAX];
    return cu_sq_read(i, &p) == 0 && cr_seq_pack(&p, b) == pkn[k] && !memcmp(b, pk[k], pkn[k]);
}
static uint32_t flash_crc(void)                      /* the pattern objects' sectors */
{
    return st_crc_run(0, emu_flash + crl_fl_sector(0, 0), (uint32_t)CU_SQ_OBJS * 2u * ST_SECTOR);
}

int main(void)
{
    static uint8_t obj[4u + 2u * SQ_PACK_MAX + 16u], back[sizeof obj];
    uint32_t i, n, c0;
    obj_t *o;

    emu_flash_open();
    memset(emu_flash, 0xFF, sizeof emu_flash);
    cr_bank_boot();
    cr_settings_boot();
    cr_ui_init();
    usb.config = 1;
    CHECK(crl_fl_sector(1, 0) > crl_fl_sector(0, 0) && crl_fl_sector(CU_SQ_OBJS - 1u, 1) <
          crl_fl_sector(0, 0) + (uint32_t)CU_SQ_OBJS * 2u * ST_SECTOR, "setup: the pattern objects' sectors in one span");

    make_pats();
    n = make_obj(obj, pk[0], pkn[0], pk[1], pkn[1]);
    CHECK(crl_fl_save(0, obj, n) == 0, "setup: object 0 (patterns 1, 2)");
    n = make_obj(obj, 0, 0, pk[2], pkn[2]);
    CHECK(crl_fl_save(2, obj, n) == 0, "setup: object 2 (pattern 6 only)");
    cu_loop_scan();
    CHECK(cs.loop_used == (1u | 1u << 1 | 1u << 5), "setup: patterns 1, 2, 6 hold steps (used %04X)", (unsigned)cs.loop_used);

    /* ---- LIST and GET ---- */
    CHECK(t_capture() == 0, "LIST + GET of every object, each CRC as listed");
    {
        int pats = 1, loops = 0;
        for (i = 0; i < 8u; i++) pats &= man[nman - 8u + i].id == 64u + i;
        for (i = 0; i < nman; i++) loops += man[i].id >= 40u && man[i].id <= 49u;
        CHECK(nman == 33u && pats && !loops, "LIST: 33 objects, 64..71 last (the pattern objects), no loop slot 40..49");
    }
    CHECK(find(64) && find(64)->size == 4u + pkn[0] + pkn[1] && find(65)->size == 0 && find(66)->size == 4u + pkn[2] &&
          find(71)->size == 0, "LIST: the sizes (object 0 both patterns, 1 none, 2 pattern 6, 7 none)");
    o = find(64);
    CHECK(o && o->bytes[0] == (uint8_t)pkn[0] && !memcmp(o->bytes + 4, pk[0], pkn[0]) &&
          !memcmp(o->bytes + 4 + pkn[0], pk[1], pkn[1]), "GET 64: la, lb and the two packs as stored");
    memcpy(back, o->bytes, o->size);
    n = o->size;

    /* ---- PUT: delete, put back, another object ---- */
    CHECK(t_put(64, 0, 0) == 0 && !(cs.loop_used & 3u) && (cs.loop_used >> 5 & 1u), "PUT 64 of size 0: patterns 1, 2 gone");
    CHECK(t_put(64, back, n) == 0 && (cs.loop_used & 3u) == 3u && same_pat(0, 0) && same_pat(1, 1),
          "PUT 64 back: patterns 1 and 2 read back as they were");
    {
        uint32_t m = make_obj(obj, pk[1], pkn[1], pk[0], pkn[0]);   /* object 3: patterns 7 (the drums) and 8 */
        CHECK(t_put(67, obj, m) == 0 && (cs.loop_used >> 6 & 3u) == 3u && same_pat(6, 1) && same_pat(7, 0),
              "PUT 67: patterns 7 and 8 written, read back");
        m = make_obj(obj, 0, 0, 0, 0);
        CHECK(t_put(67, obj, m) == 0 && !(cs.loop_used >> 6 & 3u), "PUT 67 of two empty patterns: not used");
    }

    /* ---- refused, nothing written ---- */
    c0 = flash_crc();
    CHECK(t_put_begin(40, 64, 0) == 1 && t_put_begin(49, 0, 0) == 1, "a loop slot's id (40, 49): begin rc 1 (not listed)");
    CHECK(t_put_begin(64, 4u + 2u * SQ_PACK_MAX + 1u, 0) == 1 && t_put_begin(64, 3, 0) == 1,
          "a size over two packs, or under the lengths: begin rc 1");
    {
        uint8_t loop[64];
        memset(loop, 0, sizeof loop);
        memcpy(loop, "CRL1", 4);                     /* a looper's record header */
        loop[4] = 1; loop[6] = 1; loop[8] = 0x80; loop[12] = 1; loop[14] = 96;
        CHECK(t_put(64, loop, sizeof loop) == 2, "a loop record in a pattern object: rc 2");
    }
    n = make_obj(obj, pk[0], pkn[0], 0, 0);
    obj[0]++;                                         /* la one more than the pack: the lengths do not add up */
    CHECK(t_put(65, obj, n) == 2, "la + lb + 4 not the size: rc 2");
    n = make_obj(obj, pk[0], pkn[0], 0, 0);
    obj[4 + 3] = '2';                                 /* "CRS2" */
    CHECK(t_put(65, obj, n) == 2, "a pack of another magic: rc 2");
    {
        uint8_t big[SQ_PACK_MAX + 1u];
        memcpy(big, pk[0], pkn[0]);
        big[pkn[0]] = 0;
        n = make_obj(obj, big, pkn[0] + 1u, 0, 0);    /* a byte after a valid pack */
        CHECK(t_put(65, obj, n) == 2, "a byte after the pack: rc 2");
    }
    CHECK(flash_crc() == c0 && (cs.loop_used & 3u) == 3u, "the refusals wrote nothing");

    /* ---- a power cut during a pattern write (crl_fl_save: the other copy, its header last) ---- */
    {
        static uint8_t tmp[4u + 2u * SQ_PACK_MAX + 16u];
        st_hdr_t h;
        int cur = crl_fl_current(0, &h, tmp);
        uint32_t other = crl_fl_sector(0, cur == 0 ? 1u : 0u);
        memset(emu_flash + other, 0xFF, ST_SECTOR);    /* cut before the header: erased, half a body, no header */
        memset(emu_flash + other + ST_PAYLOAD_OFF, 0x5A, 100);
        cu_loop_scan();
        CHECK(cur >= 0 && (cs.loop_used & 3u) == 3u && same_pat(0, 0) && same_pat(1, 1),
              "a write cut before its header: patterns 1 and 2 as before (the other copy)");
        n = make_obj(obj, pk[2], pkn[2], 0, 0);
        CHECK(crl_fl_save(0, obj, n) == 0 && same_pat(0, 2), "a later write of the same object: it takes");
        cur = crl_fl_current(0, &h, tmp);
        emu_flash[crl_fl_sector(0, (uint32_t)cur) + ST_PAYLOAD_OFF + 9u] ^= 0x40;   /* the newest copy's body damaged */
        cu_loop_scan();
        CHECK(same_pat(0, 0) && same_pat(1, 1), "the newest copy's body damaged: the copy before it (patterns 1 and 2)");
    }

    /* ---- busy ---- */
    c0 = flash_crc();
    n = make_obj(obj, pk[2], pkn[2], 0, 0);
    cr_snap.lstate = CRL_PLAYING;
    CHECK(t_put_begin(65, n, st_crc32(obj, n)) == 3, "busy: a begin while the sequencer plays: rc 3");
    cr_snap.lstate = CRL_STOPPED;
    CHECK(t_put_begin(65, n, st_crc32(obj, n)) == 0 && t_put_data(65, 0, obj, n) == 0, "busy: the begin once it stopped");
    csq_stage_busy = 1;
    CHECK(t_put_op(2, 65) == 3 && flash_crc() == c0, "busy: a commit while a pattern load is on its way: rc 3, nothing written");
    csq_stage_busy = 0;
    CHECK(t_put_op(2, 65) == 0 && (cs.loop_used >> 2 & 1u) && same_pat(2, 2), "busy: the same commit after it: pattern 3 holds it");

    printf("cr_seq_backup: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
