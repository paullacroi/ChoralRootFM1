/* SPDX-License-Identifier: GPL-3.0-only */
/* A MEASUREMENT (tools/measure/ju106/README.md): FM-106's Juno-106 voice as the object a dedicated ChoralRoot engine
 * would add, compiled for the FM-1 by tools/build.py measure_ju106 and never linked into the app. Every entry a part
 * would call is kept (external), so the object holds the whole path: patch, note on / off, the part's block (LFO, 8
 * voices, HPF, VCA level) and its Juno chorus. jm_one: one part's state (8 voices and the chorus' line), in .bss. */
#include "ju106_voice.h"

jm_part_t jm_one;

void jm_m_init(void) { jm_init(&jm_one); }
void jm_m_patch(const uint8_t *p) { jm_patch(&jm_one, p); }
void jm_m_on(uint32_t vi, uint32_t note) { jm_note_on(&jm_one, vi, note); }
void jm_m_off(uint32_t vi) { jm_note_off(&jm_one, vi); }
void jm_m_block(int32_t *sum, uint32_t n) { jm_block(&jm_one, sum, n); }
void jm_m_chorus(const int32_t *in, int32_t *out, uint32_t n) { jm_chorus(&jm_one, in, out, n); }
