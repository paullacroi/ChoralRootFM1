/* SPDX-License-Identifier: GPL-3.0-only */
/* A MEASUREMENT, not part of the firmware: FM-106's Juno-106 voice (github.com/PatttF/fm-106 a17aeb5,
 * firmware/src/fm106_engine.h fm106_render_voice_ex, fm106_audio_render, fm106_load_preset, fm106_note_on), cut
 * down to what a ChoralRoot part would run for a dedicated JU-106 engine: a voice's DCO, VCF, ADSR and VCA (the
 * sequencer's accent and velocity left out: ChoralRoot has its own), the part's LFO with its delay, and the part's
 * post stage (the 4-position HPF on the voices' sum, the VCA level, the stereo BBD chorus). ChoralRoot allocates the
 * voices itself, so none of FM-106's voice modes are here. The DSP is FM-106's own headers (fm106/, unchanged).
 * tools/measure/ju106/README.md says what is measured and how. */
#pragma once
#include <stdint.h>
#include "fm106/fm106_tables.h"
#include "fm106/fm106_osc.h"
#include "fm106/fm106_vcf.h"
#include "fm106/fm106_adsr.h"
#include "fm106/fm106_chorus.h"

#ifndef JM_NV
#define JM_NV 8u                    /* voices of the part (regress.c's CPU jobs hold 8 notes) */
#endif

typedef struct {
    uint8_t note, gate, gliding;
    uint32_t base_inc, curr_inc;
    fm106_dco_t dco;
    fm106_vcf_t vcf;
    fm106_adsr_t adsr;
    float dc_post_osc, dc_post_vcf;
    int32_t vca_slew, vcf_slew;
} jm_voice_t;

typedef struct {
    jm_voice_t v[JM_NV];
    uint8_t dco_lfo_depth, dco_pwm_depth, dco_pwm_mode, dco_pulse_on, dco_saw_on, dco_sub_on, dco_sub_level,
            dco_noise_level, dco_range;
    uint8_t vcf_cutoff, vcf_resonance, vcf_env_mod, vcf_env_polarity, vcf_lfo_mod, vcf_kbd_track;
    uint8_t vca_mode, vca_level, env_a, env_d, env_s, env_r, lfo_rate, lfo_delay;
    uint8_t bender_dco, bender_vcf, hold_pedal, keys;
    int16_t pitch_bend_val;
    uint32_t lfo_ph, lfo_delay_timer;
    fm106_hpf_t hpf;
    fm106_chorus_t chorus;
    int16_t lfo_buf[256];
} jm_part_t;

static inline uint32_t jm_calc_inc(uint32_t note, uint8_t range)
{
    int32_t n = (int32_t)note;
    if (range == 0) n -= 12;
    else if (range == 2) n += 12;
    if (n < 0) n = 0;
    if (n > 127) n = 127;
    uint32_t semi = (uint32_t)n % 12u, oct = (uint32_t)n / 12u, inc = FM106_INC_C9[semi];
    if (oct < 10u) inc >>= (10u - oct);
    else if (oct > 10u) inc <<= (oct - 10u);
    return inc;
}

static void jm_init(jm_part_t *e)
{
    uint32_t i;
    fm106_hpf_init(&e->hpf);
    fm106_chorus_init(&e->chorus);
    e->lfo_ph = e->lfo_delay_timer = 0;
    e->pitch_bend_val = 0;
    e->hold_pedal = e->keys = 0;
    for (i = 0; i < JM_NV; i++) {
        jm_voice_t *v = &e->v[i];
        v->note = 255u, v->gate = 0, v->gliding = 0, v->base_inc = v->curr_inc = 0;
        fm106_dco_init(&v->dco, i);
        fm106_vcf_init(&v->vcf);
        fm106_adsr_init(&v->adsr);
        v->dc_post_osc = v->dc_post_vcf = 0.0f;
        v->vca_slew = v->vcf_slew = 0;
    }
}

/* fm106_load_preset's sound fields (p: FM-106's 66-byte preset, fm106_presets.h) */
static void jm_patch(jm_part_t *e, const uint8_t *p)
{
    uint32_t i;
    e->bender_dco = p[0], e->bender_vcf = p[1], e->lfo_rate = p[3], e->lfo_delay = p[4];
    e->dco_lfo_depth = p[5], e->dco_pwm_depth = p[6], e->dco_sub_level = p[7], e->dco_noise_level = p[8];
    e->hpf.mode = p[9] > 3 ? 1 : p[9];
    e->vcf_cutoff = p[10], e->vcf_resonance = p[11], e->vcf_env_mod = p[12], e->vcf_lfo_mod = p[13];
    e->vcf_kbd_track = p[14], e->vca_level = p[15];
    e->env_a = p[16], e->env_d = p[17], e->env_s = p[18], e->env_r = p[19];
    e->dco_pulse_on = p[23], e->dco_saw_on = p[24], e->dco_sub_on = p[25];
    if (p[27] && p[28]) e->chorus.mode = FM106_CHORUS_I_II;
    else if (p[28]) e->chorus.mode = FM106_CHORUS_II;
    else if (p[27]) e->chorus.mode = FM106_CHORUS_I;
    else e->chorus.mode = FM106_CHORUS_OFF;
    e->dco_range = p[29] > 2 ? 1 : p[29];
    e->dco_pwm_mode = p[33], e->vcf_env_polarity = p[34], e->vca_mode = p[35];
    for (i = 0; i < JM_NV; i++) {
        jm_voice_t *v = &e->v[i];
        fm106_adsr_params(&v->adsr, e->env_a, e->env_d, e->env_s, e->env_r);
        v->dco.saw_on = e->dco_saw_on, v->dco.pulse_on = e->dco_pulse_on, v->dco.sub_on = e->dco_sub_on;
        v->dco.sub_level = e->dco_sub_level, v->dco.noise_level = e->dco_noise_level;
        if (v->note != 255u) {
            v->base_inc = jm_calc_inc(v->note, e->dco_range);
            if (!v->gliding) v->curr_inc = v->base_inc;
        }
    }
}

/* fm106_note_on's POLY I voice start, on the voice ChoralRoot picked */
static void jm_note_on(jm_part_t *e, uint32_t vi, uint32_t note)
{
    jm_voice_t *v = &e->v[vi];
    int retrig = v->gate || v->adsr.stage != FM106_ENV_IDLE;
    e->lfo_delay_timer = 0;
    e->keys++;
    v->note = (uint8_t)note, v->gate = 1, v->gliding = 0;
    v->base_inc = v->curr_inc = jm_calc_inc(note, e->dco_range);
    if (!retrig) {
        fm106_dco_reset(&v->dco);
        v->vca_slew = 0;
    }
    if (!e->dco_saw_on && !e->dco_pulse_on && !e->dco_sub_on && e->dco_noise_level == 0 && e->vcf_resonance > 80)
        if (v->vcf.z[0] == 0.0f && v->vcf.z[1] == 0.0f) v->vcf.z[0] = 50.0f * (1.0f / 32768.0f);
    fm106_adsr_gate_on(&v->adsr);
}

static void jm_note_off(jm_part_t *e, uint32_t vi)
{
    jm_voice_t *v = &e->v[vi];
    if (!v->gate) return;
    v->gate = 0;
    if (e->keys) e->keys--;
    if (!e->hold_pedal) fm106_adsr_gate_off(&v->adsr);
}

/* the part's LFO for a block (fm106_audio_render's), with its delay and 250 ms fade in */
static void jm_lfo(jm_part_t *e, uint32_t n)
{
    uint32_t i, step = (uint32_t)e->lfo_rate * 12000u, ph = e->lfo_ph;
    uint32_t delay = (uint32_t)e->lfo_delay * 520u, ramp = 11025u;
    for (i = 0; i < n; i++) {
        ph += step;
        int32_t tri = (int32_t)(ph >> 16) - 32768;
        if (tri < 0) tri = -tri;
        int32_t raw = (int16_t)((tri - 16384) << 1);
        if (e->lfo_delay > 0) {
            int32_t amp = 0;
            if (e->keys) {
                uint32_t t = e->lfo_delay_timer;
                amp = t < delay ? 0 : t < delay + ramp ? (int32_t)(((t - delay) * 194783u) >> 16) : 32767;
                if (e->lfo_delay_timer < 0xFFFFFFFFu) e->lfo_delay_timer++;
            }
            e->lfo_buf[i] = (int16_t)((raw * amp) >> 15);
        } else {
            e->lfo_buf[i] = (int16_t)raw;
        }
    }
    e->lfo_ph = ph;
}

static inline int jm_voice_idle(jm_voice_t *v)
{
    return v->adsr.stage == FM106_ENV_IDLE && !v->gate && v->vca_slew <= 10;
}

/* fm106_render_voice_ex without the sequencer's accent and velocity: a voice into sum[] (n a multiple of 4) */
static void jm_render_voice(jm_part_t *e, uint32_t vi, int32_t *sum, uint32_t n)
{
    jm_voice_t *v = &e->v[vi];
    if (jm_voice_idle(v)) {
        v->vca_slew = 0;
        return;
    }
    uint16_t vcfCutoff = (uint16_t)((uint32_t)e->vcf_cutoff << 7);
    uint8_t lfoToVcf = (uint8_t)(e->vcf_lfo_mod << 1), vcfEnvMod = (uint8_t)(e->vcf_env_mod << 1);
    uint8_t vcfKeyTrack = (uint8_t)(e->vcf_kbd_track << 1), envPol = (e->vcf_env_polarity == 0) ? 1u : 0u;
    uint16_t pitch88 = (uint16_t)((uint32_t)v->note << 8);
    uint8_t vcf_res = e->vcf_resonance, pw_depth = e->dco_pwm_depth, pw_mode = e->dco_pwm_mode;
    uint8_t dco_lfo = e->dco_lfo_depth, vca_mode = e->vca_mode, hold_pedal = e->hold_pedal;
    const float vca_norm = 1.0f / 32768.0f;
    int32_t dco_bend_mod = 0;
    if (e->pitch_bend_val != 0 && e->bender_dco > 0)
        dco_bend_mod = ((int32_t)e->pitch_bend_val * (int32_t)e->bender_dco) >> 13;
    uint16_t vcfBendAmt = 0;
    uint8_t bendPol = 0;
    if (e->pitch_bend_val != 0 && e->bender_vcf > 0) {
        int32_t raw_b = e->pitch_bend_val;
        bendPol = (raw_b < 0) ? 1u : 0u;
        uint32_t abs_b = raw_b < 0 ? (uint32_t)(-raw_b) : (uint32_t)raw_b;
        vcfBendAmt = (uint16_t)((abs_b * (uint32_t)e->bender_vcf) >> 9);
    }
    uint32_t base_inc = v->base_inc;
    uint8_t gliding = v->gliding;
    float glide_inc = gliding ? (float)(v->curr_inc ? v->curr_inc : base_inc) : 0.0f;
    float target_inc = (float)base_inc;
    uint32_t static_inc = base_inc;
    if (dco_bend_mod != 0)
        static_inc = (uint32_t)((int32_t)static_inc + ((dco_bend_mod * (int32_t)(static_inc >> 8)) >> 7));
    uint32_t static_blep_inc = (static_inc < 2u) ? 0u : static_inc;
    float static_inv_inc = static_blep_inc ? (1.0f / (float)static_blep_inc) : 0.0f;
    uint16_t dac_slewed = (uint16_t)v->vcf_slew;

    for (uint32_t i = 0; i < n; i++) {
        int32_t lfo_s = (int32_t)e->lfo_buf[i];
        uint32_t eff_inc, blep_inc;
        float inv_inc;
        if (gliding || dco_lfo > 0) {
            if (gliding) {
                glide_inc += (target_inc - glide_inc) * 0.00055f;
                eff_inc = (uint32_t)glide_inc;
            } else {
                eff_inc = base_inc;
            }
            if (dco_lfo > 0) {
                int32_t pitch_mod = (lfo_s * (int32_t)dco_lfo) >> 15;
                eff_inc = (uint32_t)((int32_t)eff_inc + ((pitch_mod * (int32_t)(eff_inc >> 8)) >> 3));
            }
            if (dco_bend_mod != 0)
                eff_inc = (uint32_t)((int32_t)eff_inc + ((dco_bend_mod * (int32_t)(eff_inc >> 8)) >> 7));
            blep_inc = (eff_inc < 2u) ? 0u : eff_inc;
            inv_inc = blep_inc ? (1.0f / (float)blep_inc) : 0.0f;
        } else {
            eff_inc = static_inc, blep_inc = static_blep_inc, inv_inc = static_inv_inc;
        }
        uint16_t vcfLfoSignal = 0;
        uint8_t lfoPol = 0;
        if (lfoToVcf > 0) {
            uint16_t lfoVal = (uint16_t)(((lfo_s < 0 ? -lfo_s : lfo_s) * 0x1FFFu) >> 15);
            vcfLfoSignal = (uint16_t)(((uint32_t)lfoToVcf * lfoVal) >> 9);
            lfoPol = (lfo_s < 0) ? 1u : 0u;
        }
        int32_t env_q15 = fm106_adsr_process(&v->adsr);
        uint32_t vca_idx = (uint32_t)env_q15 >> 7;
        if (vca_idx > 255u) vca_idx = 255u;
        int32_t vca_hw = FM106_VCA_HW[vca_idx];
        int32_t vca_target = (vca_mode == 1)
            ? ((v->gate || (hold_pedal && v->adsr.stage != FM106_ENV_IDLE)) ? 32767 : 0) : vca_hw;
        v->vca_slew += ((vca_target - v->vca_slew) * 1064) >> 15;
        int32_t vca_gain = v->vca_slew;
        int32_t dco_s = fm106_dco_process_fast(&v->dco, eff_inc, blep_inc, inv_inc, pw_depth, pw_mode, lfo_s, env_q15);
        dco_s = fm106_dc_block(dco_s, &v->dc_post_osc);
        if ((i & 3u) == 0u) {
            uint16_t env14_interp = (uint16_t)(env_q15 >> 1);
            uint16_t dac = fm106_calc_vcf_freq(vcfCutoff, vcfLfoSignal, vcfBendAmt, vcfEnvMod, vcfKeyTrack,
                                               lfoPol, bendPol, envPol, env14_interp, pitch88);
            if (v->vcf_slew == 0) v->vcf_slew = (int32_t)dac;
            else v->vcf_slew += (int32_t)(((int32_t)dac - v->vcf_slew) * 5227) >> 15;
            dac_slewed = (uint16_t)v->vcf_slew;
        }
        int32_t vcf_s = fm106_vcf_process(&v->vcf, dco_s, dac_slewed, vcf_res);
        vcf_s = fm106_dc_block(vcf_s, &v->dc_post_vcf);
        sum[i] += (int32_t)((float)vcf_s * ((float)vca_gain * vca_norm));
    }
    if (gliding) {
        float diff = target_inc - glide_inc;
        if (diff < 0.0f) diff = -diff;
        if (diff <= target_inc * 0.0005f + 1.0f) v->curr_inc = base_inc, v->gliding = 0;
        else v->curr_inc = (uint32_t)glide_inc;
    }
}

/* the part's voices into sum[] (cleared first), then the HPF and the VCA level in place: what a ChoralRoot part's
 * block would hand the mix (mono) */
static void jm_block(jm_part_t *e, int32_t *sum, uint32_t n)
{
    uint32_t i, vi;
    jm_lfo(e, n);
    for (i = 0; i < n; i++) sum[i] = 0;
    for (vi = 0; vi < JM_NV; vi++) jm_render_voice(e, vi, sum, n);
    float vca_scale = (float)FM106_VCA_LAW[e->vca_level > 127u ? 127u : e->vca_level] * (1.0f / 4096.0f);
    for (i = 0; i < n; i++)
        sum[i] = (int32_t)((float)fm106_hpf_process(&e->hpf, (sum[i] * 3) >> 6) * vca_scale);
}

/* the part's Juno chorus (fm106_chorus_process), mono in, stereo out: ChoralRoot has one chorus for every part (its
 * send bus), so a Juno chorus would be a part's own, measured apart */
static void jm_chorus(jm_part_t *e, const int32_t *in, int32_t *out, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) fm106_chorus_process(&e->chorus, in[i], &out[2u * i], &out[2u * i + 1u]);
}
