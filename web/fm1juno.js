// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// Juno-106 patches as VA sounds (docs/SOUNDS.md "Juno-106 .syx import", GitHub issue 81): a Roland Juno-106 SysEx
// file (one patch or a bank; FM-106's named patches too) read, each patch converted to a VA patch (engine 13, eng_va.c)
// with the notes of what does not carry over, and made a sound as readSoundFile returns it (VA's record template).
// The Juno side is PatttF's FM-106 (https://github.com/PatttF/fm-106, GPL-3.0): its decoding of the two switch bytes
// (fm106_sysex.h), its curves (the tables below, copied by tools/juno/gen_juno_tables.py) and its engine's laws
// (fm106_engine.h, fm106_osc.h, fm106_vcf.h, fm106_chorus.h), each named where it is used.
// Pure: no DOM, no MIDI.
import { SOUND_TEMPLATES, ENGINE_NAMES, PATCH_SIZE, JU06_ENGINE, recordValid, nameValid } from "./fm1sounds.js";

/* <juno-tables: tools/juno/gen_juno_tables.py, from FM-106's firmware/src/fm106_tables.h; do not edit> */
const JN_VCF_G1 = [
  13, 14, 16, 17, 18, 20, 21, 23, 25, 27, 29, 31, 34, 36, 39, 43,
  46, 50, 54, 58, 62, 67, 73, 79, 85, 92, 99, 107, 115, 125, 134, 145,
  156, 169, 182, 196, 212, 229, 247, 266, 287, 310, 335, 361, 389, 420, 453, 489,
  527, 569, 614, 662, 712, 768, 828, 893, 963, 1037, 1117, 1204, 1294, 1394, 1501, 1615,
  1761, 1895, 2036, 2190, 2348, 2522, 2709, 2907, 3119, 3347, 3586, 3845, 4111, 4400, 4710, 5035,
  5384, 5749, 6133, 6546, 6968, 7422, 7905, 8411, 8953, 9513, 10100, 10727, 11373, 12060, 12791, 13564,
  14357, 15235, 16143, 17143, 18172, 19333, 20569, 21968, 23503, 25231, 26423, 26423, 26423, 26423, 26423, 26423,
  26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423, 26423,
  26423];
const JN_ATK = [
  16383, 8192, 4096, 2731, 2048, 1638, 1365, 1170, 1024, 910, 819, 745, 683, 630, 585, 546,
  512, 482, 455, 431, 410, 390, 372, 356, 341, 328, 315, 303, 293, 282, 273, 264,
  256, 248, 241, 234, 228, 221, 216, 210, 205, 200, 195, 191, 186, 182, 178, 174,
  171, 167, 164, 161, 158, 155, 152, 149, 146, 144, 141, 139, 137, 134, 132, 130,
  128, 125, 122, 119, 116, 114, 111, 108, 105, 103, 100, 97, 94, 91, 89, 86,
  83, 80, 78, 75, 72, 69, 66, 64, 63, 61, 60, 58, 57, 55, 54, 52,
  51, 49, 48, 46, 45, 43, 42, 40, 39, 37, 36, 34, 33, 33, 32, 32,
  31, 31, 30, 30, 29, 29, 28, 28, 27, 27, 26, 25, 24, 23, 22, 21];
const JN_DEC_REL = [
  4096, 12288, 20480, 28672, 36864, 40960, 43008, 45056, 47104, 49152, 51200, 53248, 55296, 57344, 59392, 61440,
  61568, 61696, 61824, 61952, 62080, 62208, 62336, 62464, 62592, 62720, 62848, 62976, 63104, 63232, 63360, 63488,
  63616, 63744, 63872, 64000, 64128, 64256, 64384, 64512, 64640, 64768, 64896, 65024, 65036, 65048, 65060, 65072,
  65084, 65096, 65108, 65120, 65132, 65144, 65156, 65168, 65180, 65192, 65204, 65216, 65228, 65240, 65252, 65264,
  65276, 65288, 65292, 65296, 65300, 65304, 65308, 65312, 65316, 65320, 65324, 65328, 65332, 65336, 65340, 65344,
  65348, 65352, 65356, 65360, 65364, 65368, 65372, 65376, 65380, 65384, 65388, 65392, 65396, 65400, 65404, 65408,
  65412, 65416, 65420, 65424, 65428, 65432, 65436, 65440, 65444, 65448, 65452, 65456, 65460, 65464, 65468, 65472,
  65476, 65480, 65484, 65488, 65492, 65496, 65500, 65504, 65508, 65512, 65516, 65520, 65521, 65522, 65523, 65524];
const JN_SUB = [
  50, 79, 107, 135, 164, 192, 220, 249, 277, 305, 333, 362, 390, 484, 733, 981,
  1229, 1478, 1726, 1974, 2223, 2471, 2719, 2967, 3216, 3464, 3738, 4028, 4318, 4608, 4899, 5189,
  5479, 5769, 6060, 6350, 6640, 6930, 7221, 7516, 7811, 8106, 8402, 8697, 8993, 9288, 9584, 9879,
  10175, 10470, 10765, 11062, 11362, 11662, 11962, 12262, 12562, 12862, 13162, 13462, 13762, 14062, 14363, 14663,
  14949, 15221, 15493, 15765, 16037, 16309, 16581, 16853, 17125, 17397, 17669, 17941, 18213, 18503, 18798, 19093,
  19388, 19683, 19978, 20273, 20567, 20862, 21157, 21452, 21747, 22041, 22332, 22623, 22914, 23204, 23495, 23786,
  24077, 24367, 24658, 24949, 25240, 25530, 25836, 26163, 26490, 26817, 27145, 27472, 27799, 28127, 28454, 28781,
  29108, 29436, 29763, 30021, 30250, 30479, 30708, 30937, 31165, 31394, 31623, 31852, 32081, 32309, 32538, 32767];
const JN_NOISE = [
  0, 35, 41, 50, 63, 83, 119, 190, 324, 523, 759, 1012, 1273, 1539, 1807, 2076,
  2347, 2619, 2891, 3163, 3436, 3709, 3982, 4255, 4528, 4802, 5076, 5349, 5623, 5897, 6171, 6444,
  6718, 6992, 7266, 7540, 7814, 8088, 8362, 8636, 8910, 9185, 9459, 9733, 10007, 10281, 10555, 10829,
  11104, 11378, 11652, 11926, 12200, 12474, 12749, 13023, 13297, 13571, 13846, 14120, 14394, 14668, 14942, 15217,
  15491, 15765, 16039, 16314, 16588, 16862, 17136, 17411, 17685, 17959, 18233, 18508, 18782, 19056, 19330, 19605,
  19879, 20153, 20428, 20702, 20976, 21250, 21525, 21799, 22073, 22347, 22622, 22896, 23170, 23445, 23719, 23993,
  24267, 24542, 24816, 25090, 25365, 25639, 25913, 26187, 26462, 26736, 27010, 27285, 27559, 27833, 28107, 28382,
  28656, 28930, 29205, 29479, 29753, 30028, 30302, 30576, 30850, 31125, 31399, 31673, 31948, 32222, 32496, 32767];
const JN_VCA = [
  1295, 1319, 1343, 1368, 1393, 1418, 1444, 1471, 1497, 1525, 1553, 1581, 1610, 1640, 1670, 1700,
  1731, 1763, 1795, 1828, 1861, 1895, 1930, 1965, 2001, 2038, 2075, 2113, 2152, 2191, 2231, 2272,
  2314, 2356, 2399, 2443, 2488, 2533, 2580, 2627, 2675, 2724, 2774, 2825, 2876, 2929, 2982, 3037,
  3093, 3149, 3207, 3265, 3325, 3386, 3448, 3511, 3575, 3641, 3707, 3775, 3844, 3914, 3986, 4059,
  4133, 4209, 4286, 4364, 4444, 4526, 4608, 4693, 4778, 4866, 4955, 5046, 5138, 5232, 5328, 5425,
  5524, 5625, 5728, 5833, 5940, 6049, 6159, 6272, 6387, 6504, 6622, 6744, 6867, 6993, 7121, 7251,
  7384, 7519, 7656, 7796, 7939, 8084, 8232, 8383, 8536, 8692, 8851, 9013, 9178, 9346, 9517, 9691,
  9868, 10049, 10233, 10420, 10611, 10805, 11003, 11204, 11409, 11618, 11830, 12047, 12267, 12491, 12720, 12953];
const JN_VCA_HW = [
  0, 6, 12, 32, 52, 122, 193, 287, 382, 497, 613, 730, 846, 969, 1091, 1217,
  1342, 1469, 1596, 1715, 1833, 1968, 2104, 2221, 2336, 2462, 2590, 2730, 2871, 2978, 3081, 3242,
  3410, 3520, 3621, 3747, 3876, 4034, 4197, 4305, 4405, 4553, 4710, 4829, 4940, 5056, 5172, 5319,
  5472, 5606, 5735, 5841, 5942, 6074, 6214, 6330, 6439, 6581, 6733, 6890, 7049, 7149, 7232, 7353,
  7487, 7620, 7754, 7888, 8022, 8155, 8289, 8418, 8544, 8671, 8797, 8924, 9050, 9177, 9303, 9440,
  9582, 9724, 9866, 10008, 10150, 10292, 10434, 10565, 10691, 10817, 10943, 11069, 11195, 11321, 11446, 11580,
  11718, 11856, 11994, 12132, 12270, 12408, 12546, 12669, 12781, 12894, 13006, 13118, 13230, 13342, 13455, 13583,
  13724, 13865, 14007, 14148, 14289, 14430, 14571, 14706, 14837, 14967, 15097, 15228, 15358, 15488, 15619, 15742,
  15857, 15973, 16089, 16204, 16320, 16436, 16552, 16682, 16830, 16978, 17126, 17274, 17422, 17570, 17718, 17859,
  17990, 18121, 18253, 18384, 18515, 18647, 18778, 18912, 19052, 19191, 19330, 19469, 19608, 19747, 19886, 20028,
  20176, 20323, 20470, 20618, 20765, 20912, 21060, 21188, 21281, 21373, 21466, 21559, 21651, 21744, 21836, 21940,
  22069, 22197, 22326, 22454, 22583, 22711, 22840, 22970, 23104, 23239, 23374, 23508, 23643, 23777, 23912, 24057,
  24234, 24411, 24589, 24766, 24943, 25120, 25297, 25460, 25571, 25682, 25794, 25905, 26016, 26128, 26239, 26344,
  26420, 26496, 26573, 26649, 26725, 26802, 26878, 26967, 27125, 27284, 27442, 27600, 27758, 27916, 28074, 28238,
  28447, 28655, 28863, 29071, 29279, 29487, 29695, 29888, 29931, 29974, 30017, 30060, 30103, 30146, 30190, 30241,
  30418, 30596, 30773, 30951, 31128, 31305, 31483, 31659, 31797, 31936, 32074, 32213, 32351, 32490, 32628, 32767];
/* </juno-tables> */

// ---- the SysEx (fm106_sysex.h): F0 41 3c bb pp <16 sliders> <sw1> <sw2> [<16 name bytes> [<19 FM-106 bytes>]] F7.
// c 0: a patch (APR program dump / store), 1: the panel's manual mode, 2: one parameter (IPR, skipped); bb the MIDI
// channel (a Juno-106) or FM-106's bank << 4; pp the patch number. The sliders, in the Juno-106's order:
export const JUNO_SLIDERS = ["LFO RATE", "LFO DELAY", "DCO LFO", "DCO PWM", "DCO NOISE", "VCF FREQ", "VCF RES", "VCF ENV",
  "VCF LFO", "VCF KYBD", "VCA LEVEL", "ENV A", "ENV D", "ENV S", "ENV R", "DCO SUB"];
const JN_HEAD = 5, JN_MIN = JN_HEAD + 18 + 1, JN_NAMED = JN_MIN + 16;
const JN_WHAT = "a Juno-106 .syx holds patch messages F0 41 30 (or 31) 0n pp, 16 sliders, 2 switch bytes, F7";

// is this file a Juno-106 SysEx (its first message a Roland patch)? (the caller tells a DX7 or Casio .syx apart)
export const isJunoSyx = (b) => b instanceof Uint8Array && b.length >= JN_MIN && b[0] === 0xF0 && b[1] === 0x41 &&
  (b[2] === 0x30 || b[2] === 0x31 || b[2] === 0x32);

const jnText = (bytes) => Array.from(bytes, (c) => (c >= 32 && c <= 126 ? String.fromCharCode(c) : " ")).join("");
// a .syx file's bytes -> {patches: [{message, program, name, sliders, sw1, sw2, manual, extra}], notes}: the messages
// that are not patches are skipped and counted in notes; a file with no patch, or not SysEx, throws
export function parseJunoSyx(bytes) {
  if (!(bytes instanceof Uint8Array)) bytes = Uint8Array.from(bytes || []);
  if (!bytes.length) throw new Error("The file is empty");
  if (bytes[0] !== 0xF0) throw new Error(`Not a SysEx file (${JN_WHAT})`);
  const patches = [], skipped = { param: 0, other: 0, short: 0 };
  let n = 0;
  for (let i = 0; i < bytes.length;) {
    if (bytes[i] !== 0xF0) throw new Error(`Not a SysEx file: byte ${i} is outside a message`);
    let e = i + 1;
    while (e < bytes.length && bytes[e] !== 0xF7) {
      if (bytes[e] & 0x80) throw new Error(`SysEx message ${n + 1} is cut short (byte ${e})`);
      e++;
    }
    if (e >= bytes.length) throw new Error(`SysEx message ${n + 1} has no end (F7)`);
    const f = bytes.subarray(i, e + 1);
    n++; i = e + 1;
    if (f[1] !== 0x41 || (f[2] !== 0x30 && f[2] !== 0x31)) { skipped[f[1] === 0x41 && f[2] === 0x32 ? "param" : "other"]++; continue; }
    if (f.length < JN_MIN) { skipped.short++; continue; }
    const name = f.length >= JN_NAMED ? jnText(f.subarray(JN_HEAD + 18, JN_HEAD + 34).filter((c) => c !== 0)).trim() : "";
    patches.push({ message: n, program: f[4], name, sliders: Uint8Array.from(f.subarray(JN_HEAD, JN_HEAD + 16)),
      sw1: f[JN_HEAD + 16], sw2: f[JN_HEAD + 17], manual: f[2] === 0x31, extra: f.length > JN_NAMED });
  }
  if (!patches.length) throw new Error(`No Juno-106 patch in the file (${JN_WHAT})`);
  const notes = [];
  if (skipped.param) notes.push(`${skipped.param} parameter message${skipped.param > 1 ? "s" : ""} (F0 41 32) skipped: only whole patches are read`);
  if (skipped.other) notes.push(`${skipped.other} message${skipped.other > 1 ? "s" : ""} of another kind skipped`);
  if (skipped.short) notes.push(`${skipped.short} patch message${skipped.short > 1 ? "s" : ""} cut short, skipped`);
  return { patches, notes };
}
// FM-106's own patch lists (its Librarian.html: FACTORY_PRESETS, a soundset's patches, presets/Lixor_Bank.json): a list
// of {name, sliders: 16 values, sw1, sw2}, or {patches: that list}, or its JSON text -> parseJunoSyx's result (program:
// the patch's place in the list, 0..; no notes). A list that is not this, or a value out of 0..127, throws
export function parseJunoJson(src) {
  let v = src;
  if (typeof v === "string") { try { v = JSON.parse(v); } catch (e) { throw new Error(`Not JSON: ${e.message}`); } }
  const list = Array.isArray(v) ? v : v && Array.isArray(v.patches) ? v.patches : null;
  if (!list || !list.length) throw new Error("No Juno-106 patch list (FM-106's JSON: [{name, sliders, sw1, sw2}, ...])");
  const b7 = (x) => Number.isInteger(x) && x >= 0 && x <= 127;
  const patches = list.map((p, k) => {
    if (!p || !Array.isArray(p.sliders) || p.sliders.length !== 16 || !p.sliders.every(b7) || !b7(p.sw1) || !b7(p.sw2))
      throw new Error(`Patch ${k + 1} is not a Juno-106 patch (16 sliders and two switch bytes, 0..127)`);
    return { message: k + 1, program: k, name: String(p.name || "").trim(), sliders: Uint8Array.from(p.sliders),
      sw1: p.sw1, sw2: p.sw2, manual: false, extra: false };
  });
  return { patches, notes: [] };
}

// the Juno-106's starting panel the firmware's INIT JU-06 is the conversion of (ju06_presets.h JUP_INIT; web/test_juno.mjs
// compares it with sound_templates --ju06-init): the saw at 8', VCF FREQ 127, VCA 64, ENV 0 / 0 / 127 / 30, LFO RATE 64,
// no modulation, the chorus off, HPF 1 (flat)
export const JUNO_INIT = Object.freeze({ name: "INIT JU-06", program: 0, manual: false, extra: false,
  sliders: Uint8Array.from([64, 0, 0, 0, 0, 127, 0, 0, 0, 0, 64, 0, 0, 127, 30, 0]), sw1: 2 | 16 | 32, sw2: 2 << 3 });
// a patch's controls by name (fm106_decode_sw1 / sw2: FM-106's reading of the switch bytes, a Juno-106's own with
// both chorus bits set read as I+II)
export function junoDecode(p) {
  const s = p.sliders, sw1 = p.sw1, sw2 = p.sw2;
  return {
    lfoRate: s[0], lfoDelay: s[1], dcoLfo: s[2], pwm: s[3], noise: s[4], cutoff: s[5], res: s[6], env: s[7],
    vcfLfo: s[8], kbd: s[9], vca: s[10], A: s[11], D: s[12], S: s[13], R: s[14], sub: s[15],
    range: sw1 & 4 ? 2 : sw1 & 2 ? 1 : 0,                     // 16', 8', 4'
    pulse: !!(sw1 & 8), saw: !!(sw1 & 16),
    chorus: (sw1 & 96) === 96 ? "I+II" : sw1 & 32 ? "off" : sw1 & 64 ? "I" : "II",
    pwmManual: !!(sw2 & 1), envNeg: !!(sw2 & 2), gate: !!(sw2 & 4), hpf: (3 - ((sw2 >> 3) & 3)) & 3,
  };
}

// ---- the Juno's laws, from FM-106
const JN_FS = 44100, JN_TICK = 4.2335;                    // the voice CPU's envelope tick, ms (fm106_adsr.h, 236.2 Hz)
const jnClamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
// the cutoff slider -> Hz: the DAC's stage gain g1 = g / (1 + g), g = tan(pi f / FS) (gen_fm106_data.py), undone
const JN_HZ = JN_VCF_G1.map((g) => { const g1 = g / 32767; return Math.atan(g1 / (1 - g1)) * JN_FS / Math.PI; });
// s: 0 .. 128 (fractional: the envelope's and the LFO's reach), 128 = the DAC's top; log-linear between sliders
export function junoCutoffHz(s) {
  s = jnClamp(s, 0, 128);
  const i = Math.min(127, Math.floor(s)), a = Math.log2(JN_HZ[i]), b = Math.log2(JN_HZ[i + 1]);
  return 2 ** (a + (b - a) * (s - i));
}
const jnOct = (s) => Math.log2(junoCutoffHz(s));
// the resonance slider's feedback k (FM-106's ResK_J106, gen_fm106_data.py); 4 is a ladder's self-oscillation
function jnResK(res) {
  const r = res / 127;
  let k = 4.6265 * r + 4.3866 * r * r - 8.9869 * r ** 3 + 3.3902 * r ** 4;
  if (r > 0.7) k += Math.min(((r - 0.7) / 0.3) ** 2 * 1.2, 0.35);
  return k * (1 + Math.max(0, (r - 0.898) * (0.17 / 0.102)));
}
// times, ms: the attack a linear rise of whole ticks (FM106_ENV_ATK per tick to 0x3FFF); decay and release
// exponential (FM106_ENV_DEC_REL a multiplier per tick, Q16): their time constant
const jnAtkMs = (a) => Math.ceil(16383 / JN_ATK[a]) * JN_TICK;
const jnTauMs = (d) => -JN_TICK / Math.log(JN_DEC_REL[d] / 65536);
const JN_LFO_HZ = (r) => r * 12000 * JN_FS / 2 ** 32;     // fm106_engine.h: 0.12 Hz (1) .. 15.6 Hz (127); 0 holds
const JN_LFO_SLOWEST = 0.1;                               // (RATE 0: see junoToVa)
// the levels (fm106_osc.h's calibrated mix): saw 0.6, pulse 0.5, sub 0.75 x its taper, noise (5.3 kHz RC filtered)
// 2.776 x its taper: its RMS at full taper is 0.65, a VA white noise's (full-scale uniform) 0.577
const JN_W_SAW = 0.6, JN_W_PULSE = 0.5, JN_W_SUB = 0.75, JN_W_NOISE = 0.65 / 0.577;
// the pulse width: FM-106's 50 % .. 95 % (fm106_osc.h: slider 0 .. 105, 18407003 / 2^32 = 0.4286 % a step) -> the
// VA's SQR SHAPE (50 % .. ~5 %, eng_va.c VA_PULSE_PW: 258 x 0xE666 / 2^32 = 0.3543 % a step); 95 % and 5 % are the
// same timbre
const JN_PW_MAX = 105, JN_PW_SHAPE = (18407003 / 2 ** 32) / (258 * 0xE666 / 2 ** 32);
// the chorus (fm106_chorus.h): its wet path's delay swings as a triangle (I+II: smoothed to a sine-like curve), so a
// copy of the sound drifts by 4 x depth x rate (I+II: 1.5 times that, peak) either way: in cents, and its rate. A JU-06
// sound carries FM-106's chorus itself (eng_va.c va_post: value 107's CHORUS bits)
const JN_CHORUS = {
  I: { hz: 0.514, cents: 1200 * Math.log2(1 + 4 * 1.845e-3 * 0.514), wave: 3 },      // SQR: the triangle's slope
  II: { hz: 0.863, cents: 1200 * Math.log2(1 + 4 * 1.705e-3 * 0.863), wave: 3 },
  "I+II": { hz: 9.75, cents: 1200 * Math.log2(1 + 6 * 0.204e-3 * 9.75), wave: 0 },  // SIN
};

// ---- the VA's patch (eng_va.c: JV_NP values; the blob 'V', version, value - min, 2 bytes)
const JV_NP = 108, JV_BLOB = PATCH_SIZE.va;
const JV_O = (k, f) => k * 6 + f;                           // OSC k: WAVE LEVEL COARSE FINE SHAPE KTRK
const JV_E = (k, f) => 32 + k * 5 + f;                      // ENV k: ATK HOLD DEC SUS REL
const JV_L = (k, f) => 53 + k * 5 + f;                      // LFO k: RATE WAVE DEPTH FADE SYNC
const JV_M = (k, f) => 73 + k * 3 + f;                      // MOD k: SRC DST AMT
const JV_CUT = 27, JV_RES = 28, JV_DRIVE = 29, JV_FKTRK = 30, JV_FENV = 31, JV_VEL = 52, JV_OMIX = 97, JV_DTN = 98;
const JV_OMODE = 99, JV_FENVF = 103, JV_MFINE0 = 106, JV_MFINE1 = 107;
// value 107's bits above slot 8's tenths (eng_va.c VA_JHPF / VA_JCHO / VA_JUNO, version 6): HPF 1..2 (0 flat, 1 236 Hz,
// 2 754 Hz, 3 the bass boost), CHORUS 3..4 (off, I, II, I+II), JUNO 5 (DEC and REL x 3, RES able to self-oscillate)
const JV_HPF = (hpf) => ((hpf + 3) & 3) << 1, JV_CHO = { off: 0, I: 1 << 3, II: 2 << 3, "I+II": 3 << 3 }, JV_JUNO = 1 << 5;
const JW_SAW = 0, JW_SQR = 1, JW_SIN = 3, JL_TRI = 1, JM_NOISE = 2;
const JS_ENV2 = 2, JS_LFO1 = 5, JS_LFO2 = 6, JS_LFO3 = 7, JS_MODW = 12;
const JD_PITCH = 1, JD_PIT = (k) => 2 + k, JD_SHP = (k) => 10 + k, JD_CUT = 14, JD_DEP = (k) => 26 + k;
// the mod wheel's vibrato at its top: FM-106's DCO LFO slider at 127 (DCO LFO / 2048 of the pitch, fm106_engine.h)
const JN_WHEEL_CT = 1200 * Math.log2(1 + 127 / 2048);
// each value's range (eng_va.c va_range) and the init patch (va_init_patch)
function jvRange(i) {
  if (i < 24) {
    const f = i % 6;
    return [[0, 5, 0], [0, 127, i < 6 ? 100 : 0], [-24, 24, 0], [-64, 63, 0], [0, 127, 0], [0, 1, 1]][f];
  }
  if (i < 26) return [0, 1, 0];
  if (i < 32) return [[0, 127, 0], [0, 127, 100], [0, 127, 0], [0, 127, 0], [0, 127, 64], [-64, 63, 0]][i - 26];
  if (i < 52) { const f = (i - 32) % 5; return [0, 127, [0, 0, 64, i >= 37 ? 0 : 127, 40][f]]; }
  if (i === 52) return [0, 127, 64];
  if (i < 73) return [[0, 127, 70], [0, 4, 0], [0, 127, 127], [0, 127, 0], [0, 1, 0]][(i - 53) % 5];
  if (i < 97) return [[0, 12, 0], [0, 29, 0], [-64, 63, 0]][(i - 73) % 3];
  if (i === 97) return [0, 127, 64];
  if (i < 103) return i === 98 ? [0, 127, 0] : [0, 2, 0];
  return [[0, 99, 0], [0, 127, 0], [0, 127, 0], [0, 127, 0], [0, 63, 0]][i - 103];
}
const jvInit = () => Array.from({ length: JV_NP }, (_, i) => jvRange(i)[2]);
// the values -> the 110-byte blob: version 6 with value 107's Juno bits, 5 when a matrix slot is in tenths, else 4
// (va_pack)
export function junoVaPack(p) {
  const b = new Uint8Array(JV_BLOB);
  b[0] = 0x56; b[1] = p[JV_MFINE1] > 1 ? 6 : p[JV_MFINE0] || p[JV_MFINE1] ? 5 : 4;
  for (let i = 0; i < JV_NP; i++) { const [lo, hi] = jvRange(i); b[2 + i] = jnClamp(Math.round(p[i]), lo, hi) - lo; }
  return b;
}
// .. and back: the blob's 108 values (va_unpack), and the init patch's (va_init_patch): tools/juno/make_ju06_presets.mjs
export const junoVaValues = (b) => Array.from({ length: JV_NP }, (_, i) => b[2 + i] + jvRange(i)[0]);
export const junoVaInit = () => jvInit();
// the VA's scales (tools/gen_tables.py): CUTOFF_HZ 30 Hz .. 16 kHz in 127 steps, the times 1 ms .. 10 s, the LFO
// 0.05 .. 40 Hz; the decay and release times are 99 % of the way (ENV_EXP: 4.6 time constants)
const JV_CUT_OCT = 127 / Math.log2(16000 / 30);
const jvCutOf = (hz) => JV_CUT_OCT * Math.log2(hz / 30);
const jvTimeOf = (ms) => jnClamp(Math.round(127 * Math.log10(Math.max(1, ms)) / 4), 0, 127);
// the resonance: the Juno's feedback k -> the VA's RES by the peak's height over the passband, (1 + k) / (4 - k) for the
// ladder, Q for the SVF: its damping kd = 4096 / Q = 4096 (4 - k) / (1 + k) (Q12). The VA's law: kd = 8192 - RES x 60
// (its top, 572, near the Juno's 75 %); with JUNO (eng_va.c va_render) the same to 96, then kd = 2552 u^2 / 961 - 120
// (u = 127 - RES): 0 between 120 and 121, so RES 121 .. 127 self-oscillates as the Juno's k >= 4 (its slider 119 on)
const jvResOf = (k, juno) => {
  const kd = 4096 * (4 - k) / (1 + k);
  if (!juno) return k >= 3.95 ? 127 : jnClamp(Math.round((8192 - kd) / 60), 0, 127);
  if (kd >= 2432) return jnClamp(Math.round((8192 - kd) / 60), 0, 96);
  const r = Math.round(127 - Math.sqrt(Math.max(0, (kd + 120) * 961 / 2552)));
  return k >= 4 ? jnClamp(r, 121, 127) : jnClamp(r, 97, 120);
};
const jvLfoOf = (hz) => jnClamp(Math.round(127 * Math.log(hz / 0.05) / Math.log(800)), 0, 127);
const JV_PITCH_CT = 18.75;                                // PITCH / PITn: 18.75 ct an AMT step at a full source
const jvPitchAmt = (cents) => cents / JV_PITCH_CT;
const jnSecs = (ms) => (ms >= 10000 ? `${Math.round(ms / 1000)} s` : `${(ms / 1000).toFixed(1)} s`);

// a Juno-106 patch (parseJunoSyx's) -> {blob: the VA patch (110 bytes), values, macros: P_E0..P_E7 (CUT RES FENV DRIVE
// MIX DTN ATK REL), chorus: the part's CHORUS send the sound carries (0: the chorus is the sound's, or the VA sound's
// copy), notes: what is approximated or left out, one line each}. panel: a JU-06 sound, laid out for JU-06's panel on
// the device (design/layouts/designs/ju06-panel.json): OSC 1 saw, 2 pulse, 3 sub, 4 noise always (a level 0 when off,
// so the panel's sliders bring them in), LFO 1 the Juno's LFO always, MOD 1 / 2 / 3 its DCO, VCF and PWM routes always
// (AMT 0 when off), MOD 4 / 5 the mod wheel's vibrato (LFO 3); the Juno's HPF, chorus and ranges (version 6: value
// 107's bits, eng_va.c va_post, va_render). Else (a VA sound, that any firmware plays): the oscillators and slots in
// turn, the wheel's two last, the HPF approximated by the levels, the chorus a drifting copy of the main wave on a free
// oscillator, the VA's ranges
export function junoToVa(patch, { panel = false } = {}) {
  const j = junoDecode(patch), p = jvInit(), notes = [];
  for (let k = 0; k < 4; k++) p[JV_O(k, 1)] = 0;
  const coarse = [-12, 0, 12][j.range];
  const pure = !j.saw && !j.pulse && !j.sub && !j.noise;   // no oscillator: the filter alone (self-oscillating) or silence
  const sing = pure && j.res > 80;                         // (fm106_engine.h seeds such a voice's filter)
  // the LFO (one, triangle; FM-106's rate 0 holds still, a Juno-106's slider at 0 is its slowest: about 0.1 Hz)
  const lfoHz = j.lfoRate ? JN_LFO_HZ(j.lfoRate) : JN_LFO_SLOWEST;
  // the matrix: slot k gets src -> dst by amt; |amt| < 6 in tenths (version 5's fine amounts), else whole
  const put = (k, src, dst, amt, what) => {
    let a = amt;
    if (Math.abs(a) > 63.5) { notes.push(`${what}: deeper than the VA's matrix reaches, ${a > 0 ? 63 : -64} instead of ${Math.round(a)}`); a = jnClamp(a, -64, 63); }
    const tenths = Math.round(a * 10);
    p[JV_M(k, 0)] = src; p[JV_M(k, 1)] = dst;
    if (Math.abs(tenths) < 60) {
      p[JV_M(k, 2)] = tenths;
      if (tenths) { if (k < 7) p[JV_MFINE0] |= 1 << k; else p[JV_MFINE1] |= 1; }
    } else p[JV_M(k, 2)] = jnClamp(Math.round(a), -64, 63);
  };
  // .. in slot order (the panel's: after its three routes and the wheel's two); nothing for an amount of 0
  let slot = panel ? 5 : 0;
  const mod = (src, dst, amt, what) => {
    if (!Math.round(amt * 10)) return;
    if (slot >= 8) { notes.push(`${what}: no matrix slot left, left out`); return; }
    put(slot++, src, dst, amt, what);
  };
  // the Juno's LFO routes: the panel's MOD 1 (DCO LFO, to PITCH), MOD 2 (VCF LFO, to CUT), MOD 3 (PWM LFO, to SHP2),
  // there even at 0; a VA sound's in turn
  const JN_ROUTE = [JD_PITCH, JD_CUT, JD_SHP(1)];
  if (panel) JN_ROUTE.forEach((d, k) => put(k, JS_LFO1, d, 0, ""));
  const route = (k, amt, what) => (panel ? put(k, JS_LFO1, JN_ROUTE[k], amt, what) : mod(JS_LFO1, JN_ROUTE[k], amt, what));
  const setLfo = (k = 0, depth = 127) => {                 // (LFO k as the Juno's LFO)
    p[JV_L(k, 0)] = jvLfoOf(lfoHz); p[JV_L(k, 1)] = JL_TRI; p[JV_L(k, 2)] = depth;
    // DELAY: FM-106 waits delay x 520 samples, then fades the LFO in over 250 ms; the VA's FADE is one linear fade
    // from the note: its time is set so both are half-way at the same moment
    p[JV_L(k, 3)] = j.lfoDelay ? jvTimeOf(2 * (j.lfoDelay * 520 / JN_FS * 1000) + 250) : 0;
  };
  if (panel) setLfo();                                     // (the panel's LFO: the Juno's RATE and DELAY, used or not)
  // the mod wheel (CC 1): FM-106 takes it as its DCO LFO slider (fm106.c CC_ENTRIES: CC 1 "DCO LFO DEPTH"), a Juno's
  // lever as more of the LFO on the pitch. Here it opens LFO 3 (the Juno's LFO again, its DEPTH 0: MODW -> DEP3) and
  // LFO 3 moves the pitch (LFO3 -> PITCH), +-104 ct with the wheel at its top (FM-106's DCO LFO at 127), on top of the
  // patch's own DCO LFO. Slots k and k + 1: the panel's MOD 4 and MOD 5 (LFO 3 there follows the panel's RATE and
  // DELAY, eng_va.c va_ju06_with), a VA sound's last two
  const wheel = (k) => {
    setLfo(2, 0);
    put(k, JS_MODW, JD_DEP(2), 63, "");
    put(k + 1, JS_LFO3, JD_PITCH, jvPitchAmt(JN_WHEEL_CT), "");
  };
  if (panel) wheel(3);
  let lfoUsed = false;
  const useLfo = () => {
    if (lfoUsed) return;
    lfoUsed = true;
    setLfo();
    if (!j.lfoRate) notes.push("LFO RATE 0: FM-106 holds its LFO still there; played at a Juno-106's slowest, about 0.1 Hz");
  };

  // ---- the oscillators: OSC 1 saw, 2 pulse, 3 sub, 4 noise; an extra (the chorus's copy, the singing filter's sine)
  // takes a free one
  // (the HPF: JU-06's own on the panel; a VA sound's sub and level lowered instead)
  if (panel) p[JV_MFINE1] |= JV_HPF(j.hpf) | JV_CHO[j.chorus] | JV_JUNO;
  const vca = JN_VCA[j.vca] / 4096, hp = panel ? 1 : [1, 1, 0.85, 0.7][j.hpf], subHp = panel ? 1 : [1, 1, 0.5, 0.3][j.hpf];
  const src = [];                                          // {k: the OSC, w: its Juno amplitude, wave, shape, co: COARSE, pwm | noise}
  // PWM MAN: the width itself; PWM LFO: FM-106's width runs 0 .. the slider with the LFO (fm106_osc.h: slider x (1 +
  // lfo) / 2), so the middle and the matrix's swing (SHPn: 2 SHAPE an AMT step at a full source)
  const pwmShape = Math.min(j.pwm, JN_PW_MAX) * JN_PW_SHAPE;
  if (j.saw) src.push({ k: 0, w: JN_W_SAW, wave: JW_SAW, shape: 0, co: coarse });
  if (j.pulse) src.push({ k: 1, w: JN_W_PULSE, wave: JW_SQR, shape: j.pwmManual ? pwmShape : pwmShape / 2, co: coarse, pwm: !j.pwmManual && j.pwm > 0 });
  if (j.sub) src.push({ k: 2, w: JN_W_SUB * JN_SUB[j.sub] / 32767 * subHp, wave: JW_SQR, shape: 0, co: coarse - 12 });
  if (j.noise) src.push({ k: 3, w: JN_W_NOISE * JN_NOISE[j.noise] / 32767, noise: true });
  if (panel) {                                             // (the panel's four sliders: each oscillator its Juno source)
    p[JV_O(0, 0)] = JW_SAW; p[JV_O(0, 2)] = coarse;
    p[JV_O(1, 0)] = JW_SQR; p[JV_O(1, 2)] = coarse; p[JV_O(1, 4)] = Math.round(j.pwmManual ? pwmShape : pwmShape / 2);
    p[JV_O(2, 0)] = JW_SQR; p[JV_O(2, 2)] = coarse - 12;
    p[JV_OMODE + 3] = JM_NOISE; p[JV_O(3, 0)] = 0; p[JV_O(3, 5)] = 0;
    route(2, !j.pwmManual && j.pwm > 0 ? pwmShape / 4 : 0, "PWM");
  }
  const free = panel ? [] : [3, 2, 1, 0].filter((k) => !src.some((s) => s.k === k));
  // the chorus: the FM-1's chorus is the part's send, not the sound's (cr_ui.c, the 0.18 rule), so a VA sound cannot
  // carry it; its sound is a copy of the signal through a swinging delay, which is the signal a little detuned, the
  // detune swinging: a copy of the main wave on a free oscillator, its pitch swung by LFO 2 as fm106_chorus.h's delay
  // would move it
  const main = src.find((s) => s.k === 0) || src.find((s) => s.k === 1);
  let copy = null;
  const chorus = 0;
  if (!panel && j.chorus !== "off") {
    const c = JN_CHORUS[j.chorus];
    if (main && free.length) {
      copy = { ...main, k: free.shift() };
      main.w *= 0.7; copy.w = main.w;
      src.push(copy);
      notes.push(`Chorus ${j.chorus}: the FM-1's chorus is the part's send, not the sound's; approximated by a copy of the ${main.k ? "pulse" : "saw"} on OSC ${copy.k + 1} drifting +-${c.cents.toFixed(1)} ct at ${c.hz} Hz (the part's CHORUS send adds the stereo chorus)`);
    } else notes.push(`Chorus ${j.chorus}: the FM-1's chorus is the part's send, not the sound's: turn the part's CHORUS send up`);
  }
  const total = src.reduce((t, s) => t + s.w, 0) * vca * hp;
  const scale = total ? Math.min(0.5, 0.7 / total) : 0;   // saw + pulse at VCA 64 -> 0.55 (the VA's init: 0.62); at most 0.7
  // the resonance (below, the filter): the ladder's passband thins as it rises (its DC gain 1 / (1 + k)), the SVF's
  // stays and its peak grows (Q): the levels lowered by the fourth root of the SVF's Q (up to 4.3 dB) keep the patches'
  // loudness to one another nearest FM-106's (its renders of the JU-06 bank against the VA's: the spread least), the
  // pack's median beside the VA's factory presets' (tests/va_levels.c "va")
  const kRes = jnResK(j.res), vaRes = jvResOf(kRes, false);
  const resGain = Math.max(1, 4096 / (8192 - vaRes * 60)) ** -0.25;   // (on the VA's law, with JUNO too: its Q to 7)
  for (const s of src) {
    const lvl = jnClamp(Math.round(127 * Math.sqrt(s.w * vca * hp * scale * resGain)), 1, 127);   // (LEVEL: square law)
    p[JV_O(s.k, 1)] = lvl;
    if (s.noise) { p[JV_OMODE + s.k] = JM_NOISE; p[JV_O(s.k, 0)] = 0; p[JV_O(s.k, 5)] = 0; continue; }   // WHITE, no key tracking
    p[JV_O(s.k, 0)] = s.wave; p[JV_O(s.k, 2)] = s.co; p[JV_O(s.k, 4)] = Math.round(s.shape);
    if (s.pwm) { useLfo(); if (!panel) mod(JS_LFO1, JD_SHP(s.k), pwmShape / 4, "PWM"); }   // (a copy's too)
  }
  if (copy) {
    const c = JN_CHORUS[j.chorus];
    p[JV_L(1, 0)] = jvLfoOf(c.hz); p[JV_L(1, 1)] = c.wave; p[JV_L(1, 2)] = 127;
    mod(JS_LFO2, JD_PIT(copy.k), jvPitchAmt(c.cents), "Chorus");
  }
  if (j.hpf === 0 && !panel) notes.push("HPF 0 (bass boost): played flat");
  if (j.hpf >= 2 && !panel) notes.push(`HPF ${j.hpf} (${j.hpf === 2 ? 236 : 754} Hz): the VA has no high-pass beside its low-pass; the sub and the level are lowered instead`);
  if (pure && !sing) notes.push("No oscillator is on: silent, as on the Juno");

  // ---- the filter: FM-106's 24 dB ladder -> the VA's 12 dB SVF, LP. Cutoff by its frequency (the measured curve), 10
  // steps (0.7 octave) lower without resonance (a 12 dB slope is brighter above its cutoff: the renders of the JU-06 bank
  // through FM-106's engine and the VA match best in brightness and envelope there), the shift gone by RES 96 (the
  // peak stays on the Juno's pitch). RES by the peak's height (jvResOf): a VA sound's top (Q about 7) is reached near
  // the Juno's 75 % and does not self-oscillate; a JU-06 sound's (JUNO) goes on and self-oscillates as the Juno's
  const off = -10 * (1 - Math.min(1, j.res / 96));
  let floorF = 0.5;                                        // (ENV 2's floor correction, below: 0.5 none)
  const cutAt = (s) => jnClamp(jvCutOf(junoCutoffHz(s)) + off, 0, 127);
  // key tracking: FM-106 adds 0.75 x KYBD DAC steps a semitone (fm106_vcf.h, 3/8 of the pitch x 2 KYBD >> 8), 128 a
  // slider step: 0.0703 x KYBD slider steps an octave, the octaves of the curve around the cutoff (+- an octave of keys)
  const kspan = 0.0703125 * j.kbd, kslope = (jnOct(j.cutoff + 8) - jnOct(j.cutoff - 8)) / (Math.min(128, j.cutoff + 8) - Math.max(0, j.cutoff - 8));
  const track = kspan * kslope;                            // the filter's octaves an octave of keys
  // the envelope's reach: ENV x 2 x the 14-bit envelope >> 8, i.e. ENV x 0.992 slider steps at its top; the LFO's:
  // VCF LFO x 2 x 0x1FFF >> 9 DAC, i.e. VCF LFO x 0.25 slider steps either way
  const envTop = j.cutoff + (j.envNeg ? -1 : 1) * j.env * 254 / 256;
  const lfoReach = j.vcfLfo * 2 * 8191 / 512 / 128;
  const fenv = (f) => {                                     // FENV in hundredths: the whole number floored + VA_FENVF
    const t = jnClamp(Math.round(f * 100), -6400, 6399), w = Math.floor(t / 100);
    p[JV_FENV] = w; p[JV_FENVF] = t - w * 100;
  };
  if (sing) {
    // the filter sings alone (RES high, no oscillator): a sine at its frequency, keyed as the filter follows the keys,
    // its envelope and LFO moving the sine's pitch; the VA's filter open
    const k = 0, hz = junoCutoffHz(j.cutoff), st = 12 * Math.log2(hz / 261.6256);
    const co = jnClamp(Math.round(st), -24, 24);
    // (its level: at one pitch, every note of a chord sings the same sine and they add up in phase: 9 dB lower)
    p[JV_O(k, 0)] = JW_SIN; p[JV_O(k, 1)] = jnClamp(Math.round(127 * Math.sqrt(Math.min(0.2, 0.12 * vca) * (track >= 0.5 ? 1 : 0.35))), 1, 127);
    p[JV_O(k, 2)] = co; p[JV_O(k, 3)] = jnClamp(Math.round((st - co) * 100), -64, 63); p[JV_O(k, 5)] = track >= 0.5 ? 1 : 0;
    if (Math.abs(st) > 24.64) notes.push(`The filter sings at ${Math.round(hz)} Hz: past the VA's +-2 octaves around C4, the nearest instead`);
    p[JV_CUT] = 127; p[JV_RES] = 0; p[JV_FKTRK] = 0;
    if (j.env) mod(JS_ENV2, JD_PIT(k), jvPitchAmt(1200 * (jnOct(envTop) - jnOct(j.cutoff))), "VCF ENV on the singing filter");
    if (j.vcfLfo) { useLfo(); mod(JS_LFO1, JD_PIT(k), jvPitchAmt(600 * (jnOct(j.cutoff + lfoReach) - jnOct(j.cutoff - lfoReach))), "VCF LFO on the singing filter"); }
    notes.push(`No oscillator, RES ${j.res}: the Juno's filter sings on its own; here a sine at the cutoff (OSC 1, ${track >= 0.5 ? "following the keys" : "at one pitch"}), the filter's envelope and LFO moving its pitch`);
  } else {
    p[JV_CUT] = Math.round(cutAt(j.cutoff));
    p[JV_RES] = panel ? jvResOf(kRes, true) : vaRes;
    if (j.res >= 115 && !pure && !panel) notes.push(`RES ${j.res}: the Juno's filter self-oscillates; the VA's resonance rings but does not`);
    p[JV_FKTRK] = jnClamp(Math.round(127 * track), 0, 127);
    if (track > 1.1) notes.push(`VCF KYBD ${j.kbd}: the Juno's filter follows the keys at ${Math.round(track * 100)} %, the VA's at most 100 %`);
    if (j.env) fenv((cutAt(envTop) - p[JV_CUT]) / 2);       // (FENV: 2 cutoff steps a unit at ENV 2's top)
    // the VA's floor: its cutoff stops at 30 Hz where the Juno's goes on down (5.6 Hz at 0), so an envelope from a low
    // cutoff spans fewer octaves on the VA and, linear in octaves as both are, sits higher in the middle of its course.
    // ENV 2's times are moved so the VA's cutoff is half-way at the moment the Juno's crosses the same frequency: the
    // decay and release shorter (log2 1/f), the attack longer (2 f), f the share of the Juno's span there
    const bU = jvCutOf(junoCutoffHz(j.cutoff)) + off, tU = jvCutOf(junoCutoffHz(envTop)) + off, top = cutAt(envTop);
    if (j.env && !j.envNeg && bU < p[JV_CUT] - 0.5 && top > p[JV_CUT] + 1) floorF = (p[JV_CUT] + (top - p[JV_CUT]) / 2 - bU) / (tU - bU);
    if (j.vcfLfo) { useLfo(); route(1, (cutAt(j.cutoff + lfoReach) - cutAt(j.cutoff - lfoReach)) / 2, "VCF LFO"); }
  }
  // the DCO's LFO: FM-106 moves the pitch by DCO LFO / 2048 of itself at the LFO's top (fm106_engine.h)
  if (j.dcoLfo && !pure) { useLfo(); route(0, jvPitchAmt(1200 * Math.log2(1 + j.dcoLfo / 2048)), "DCO LFO"); }

  // ---- the envelope: one ADSR on the Juno, the VCA's (or a gate) and the filter's: ENV 1 and ENV 2 of the VA
  // (JUNO, a JU-06 sound: DEC and REL on a scale 3 times as long, 3 ms .. 30 s, eng_va.c va_env_c; the attack as it is)
  const tx = panel ? 3 : 1, most = panel ? "JU-06's longest" : "the VA's longest", most_s = panel ? "30 s" : "10 s";
  const dr = (ms) => jvTimeOf(Math.max(JN_TICK, ms) / tx);
  const atk = jvTimeOf(jnAtkMs(j.A)), dms = 4.6 * jnTauMs(j.D), rms = 4.6 * jnTauMs(j.R);
  const dec = dr(dms), rel = dr(rms);
  if (dms > 12500 * tx && j.S < 127) notes.push(`ENV D ${j.D} (${jnSecs(dms)}): ${most} decay is ${most_s}`);
  if (rms > 12500 * tx) notes.push(`ENV R ${j.R} (${jnSecs(rms)}): ${most} release is ${most_s}`);
  if (floorF > 0.5) {                                       // (ENV 2: the floor's correction, above)
    const dk = Math.log2(1 / floorF);
    [jvTimeOf(jnAtkMs(j.A) * 2 * floorF), 0, dr(dms * dk), j.S, dr(rms * dk)].forEach((v, f) => { p[JV_E(1, f)] = v; });
  } else [atk, 0, dec, j.S, rel].forEach((v, f) => { p[JV_E(1, f)] = v; });
  // (the VCA's 0.7 ms RC: REL 16, 3.2 ms, with JUNO 9.6 ms; eng_va.c va_ju06_with knows the gate by these values)
  if (j.gate) [jvTimeOf(1.5), 0, 0, 127, jvTimeOf(3.2)].forEach((v, f) => { p[JV_E(0, f)] = v; });
  else {
    const sus = Math.round(127 * JN_VCA_HW[Math.min(255, Math.floor(j.S * 16383 / 127) >> 6)] / 32767);   // the VCA's response
    [atk, 0, dec, sus, rel].forEach((v, f) => { p[JV_E(0, f)] = v; });
  }
  p[JV_VEL] = 0;                                            // (the Juno-106 has no velocity)
  if (!panel) {                                             // (a VA sound: the wheel in the last two slots free)
    if (slot <= 6) { wheel(slot); slot += 2; } else notes.push("The mod wheel's vibrato: no matrix slot left, left out");
  }
  if (patch.manual) notes.push("A manual-mode message (F0 41 31): the panel as it was sent");
  if (patch.extra) notes.push("FM-106's own settings (arpeggio, tape, reverb, voice assign) are not part of a VA sound: left out");
  const blob = junoVaPack(p);
  const macros = [p[JV_CUT], p[JV_RES], p[JV_FENV], p[JV_DRIVE], p[JV_OMIX], p[JV_DTN], p[JV_E(0, 0)], p[JV_E(0, 4)]];
  return { blob, values: p, macros, chorus, notes };
}

// ---- the sound
// a name of at most 12 characters: a longer one loses the vowels of its longest words first (not a word's first
// letter: "Palmer String" -> "Palmer Strng"), then the last letters of its longest words, a number, a roman numeral,
// a first word in capitals (a bank's place "A36", a category "BAS") and a lone sign kept ("A36 Strings III" ->
// "A36 Strn III"); then, if still too long, is cut; empty -> JUNO n
const JN_KEEP = (w, i) => w.length < 2 || /^\d+$/.test(w) || /^(I{1,3}|IV|VI{0,3}|IX|X)$/.test(w) || (i === 0 && /^[A-Z][A-Z0-9]{1,3}$/.test(w));
export function junoName(name, n = 1) {
  let s = String(name || "").replace(/[^\x20-\x7e]/g, " ").replace(/\s+/g, " ").trim();
  if (!s) return `JUNO ${String(n).padStart(2, "0")}`;
  while (s.length > 12) {
    const words = s.split(" ");
    let best = -1;
    words.forEach((w, i) => { if (/[aeiou]/.test(w.slice(1)) && (best < 0 || w.length >= words[best].length)) best = i; });
    if (best < 0) break;
    const w = words[best], at = w.length - 1 - [...w].reverse().findIndex((c, i) => i < w.length - 1 && /[aeiou]/.test(c));
    words[best] = w.slice(0, at) + w.slice(at + 1);
    s = words.join(" ");
  }
  while (s.length > 12) {
    const words = s.split(" ");
    let best = -1;
    words.forEach((w, i) => { if (!JN_KEEP(w, i) && (best < 0 || w.length >= words[best].length)) best = i; });
    if (best < 0) break;
    words[best] = words[best].slice(0, -1);
    s = words.join(" ");
  }
  return s.length > 12 ? s.slice(0, 12).trimEnd() : s;
}
const JN_P_CHOR = 34;                                     // (core.h P_CHOR: a record's value 34)
const jnUnB64 = (s) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0));
// a patch of parseJunoSyx's result (index 1..N) -> a VA sound as readSoundFile returns it, plus notes and the Juno
// patch itself (juno: {name, program, sliders, sw1, sw2}: kept in the sound file, so nothing of the patch is lost):
// the template's record (tests/sound_templates.c) with the name and the macros (P_E0..P_E7, the record's last 8
// values), added to its engine's pool. engine: JU-06 (17, the default: the VA's voice under its own name and pool on a
// firmware that has it; placed on one without, the device manager writes it as a VA sound, fm1sounds.js importSound), or
// the VA (13)
export function soundFromJuno(parsed, index = 1, { engine = JU06_ENGINE } = {}) {
  const list = parsed && parsed.patches;
  if (!list) throw new Error("Not a parsed Juno-106 .syx");
  if (!Number.isInteger(index) || index < 1 || index > list.length) throw new Error(`Patch ${index} is not in the file (1..${list.length})`);
  if (engine !== JU06_ENGINE && engine !== 13) throw new Error("A Juno-106 patch becomes a JU-06 or a VA sound");
  const patch = list[index - 1], conv = junoToVa(patch, { panel: engine === JU06_ENGINE });
  const record = jnUnB64(engine === 13 ? SOUND_TEMPLATES.va : SOUND_TEMPLATES.ju06);
  const name = junoName(patch.name, index), np = record[3];
  record.fill(0, 4, 16);
  for (let i = 0; i < name.length; i++) record[4 + i] = name.charCodeAt(i);
  conv.macros.forEach((v, k) => { record[16 + np - 8 + k] = v + 64; });
  if (engine === JU06_ENGINE) record[16 + JN_P_CHOR] = conv.chorus + 64;   // (its chorus: the part's CHORUS send, cu_sends_load)
  record[175] = 0xA6; record[191] = 0;                    // the binding mark, bound to nothing: an added preset of its pool
  if (record[2] !== engine || !recordValid(record) || !nameValid(name)) throw new Error(`The ${ENGINE_NAMES[engine]} template record is not valid`);
  return { record, name, engine, engineName: ENGINE_NAMES[engine], kind: "va", patch: conv.blob, notes: conv.notes,
    juno: { name: patch.name, program: patch.program, sliders: Array.from(patch.sliders), sw1: patch.sw1, sw2: patch.sw2 } };
}
