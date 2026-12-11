/* SPDX-License-Identifier: GPL-3.0-only */
/* A MEASUREMENT (tools/measure/ju106/README.md): FM-106's Juno-106 voice (ju106_voice.h) on the host, counted as
 * tests/regress.c counts an engine's CPU: 8 notes held (48 52 55 59 60 64 67 71), blocks of 32 samples, 0.5 s to
 * settle, then 1 s counted, the kernel's instruction count (proc_pid_rusage ri_instructions) per 44.1 kHz sample.
 *   cc -O2 -o build/host/ju106_cpu tools/measure/ju106/ju106_cpu.c -lm && build/host/ju106_cpu
 * Prints, per patch: the part's block (LFO, 8 voices, HPF, VCA level) and its own Juno chorus, apart. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif
#include "ju106_voice.h"
#include "fm106/fm106_presets.h"

#define FS 44100u
#define CTL 32u

static uint64_t instr_now(void)
{
#ifdef __APPLE__
    struct rusage_info_v4 ri;
    if (!proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri))
        return ri.ri_instructions;
#endif
    return 0;
}

static jm_part_t part;

/* JU-06's INIT (web/fm1juno.js JUNO_INIT) in FM-106's preset layout: the saw at 8', VCF FREQ 127, VCA 64,
 * ENV 0 / 0 / 127 / 30, LFO RATE 64, no modulation, the chorus off, HPF 1 */
static uint8_t init_patch[66];

/* one pass: 0.5 s to settle, then 1 s counted (two counter reads, as regress.c: a read per block would count the
 * system call); with_chorus: the part's chorus after its block */
static double pass(const uint8_t *p, int with_chorus, double *rms)
{
    static const uint8_t NOTES[8] = {48, 52, 55, 59, 60, 64, 67, 71};
    static int32_t sum[CTL], st[2 * CTL];
    uint32_t nb = FS / CTL, k, i;
    uint64_t i0 = 0;
    double sq = 0;
    jm_init(&part);
    jm_patch(&part, p);
    for (i = 0; i < 8u; i++) jm_note_on(&part, i, NOTES[i]);
    for (k = 0; k < nb / 2u + nb; k++) {
        if (k == nb / 2u) i0 = instr_now();
        jm_block(&part, sum, CTL);
        if (with_chorus) jm_chorus(&part, sum, st, CTL);
        if (rms && k >= nb / 2u)
            for (i = 0; i < CTL; i++) sq += (double)sum[i] * sum[i];
    }
    double ipc = (double)(instr_now() - i0) / (nb * CTL);
    if (rms) *rms = sqrt(sq / (nb * CTL)) / 32768.0;
    return ipc;
}

static void run(const char *name, const uint8_t *p, double *blk, double *cho, double *rms)
{
    *blk = pass(p, 0, NULL);
    *cho = pass(p, 1, NULL) - *blk;
    pass(p, 0, rms);                /* the level, in a pass not counted */
    if (name)
        printf("%-18s block %6.0f  chorus %5.0f  instructions / sample   (rms %.3f FS)\n", name, *blk, *cho, *rms);
}

int main(void)
{
    double blk, cho, rms, sb = 0, sc = 0, mx = 0;
    uint32_t i, n = 0;
    /* the 11 the firmware leaves out (tools/juno/make_ju06_presets.mjs DROP), by their code */
    static const char DROP[] = "A32 A64 A65 A66 A67 A81 A83 A84 A86 B32 B63";
    init_patch[3] = 64, init_patch[9] = 1, init_patch[10] = 127, init_patch[15] = 64;
    init_patch[18] = 127, init_patch[19] = 30, init_patch[24] = 1, init_patch[29] = 1;
    printf("FM-106's voice, 8 notes, host instructions per sample (tests/regress.c's way; JU-06 today: "
           "tests/cpu_baseline.txt cpu/JU-06)\n");
    run("INIT JU-06", init_patch, &blk, &cho, &rms);
    run(FM106_PRESETS[31].name, FM106_PRESETS[31].p, &blk, &cho, &rms);   /* A48 SYNTH BASS I (JU-06 31) */
    run(FM106_PRESETS[52].name, FM106_PRESETS[52].p, &blk, &cho, &rms);   /* A75 PLUCK BELL (JU-06 48) */
    run(FM106_PRESETS[64].name, FM106_PRESETS[64].p, &blk, &cho, &rms);   /* B11 STRINGS (JU-06 56) */
    for (i = 0; i < FM106_NUM_FACTORY_PRESETS; i++) {
        char code[4] = {FM106_PRESETS[i].name[0], FM106_PRESETS[i].name[1], FM106_PRESETS[i].name[2], 0};
        if (strstr(DROP, code)) continue;
        run(NULL, FM106_PRESETS[i].p, &blk, &cho, &rms);
        sb += blk, sc += cho, n++;
        if (blk > mx) mx = blk;
    }
    printf("the %u factory presets: block mean %.0f, max %.0f; chorus mean %.0f\n", n, sb / n, mx, sc / n);
    return 0;
}
