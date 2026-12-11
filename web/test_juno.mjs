// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// fm1juno.js (docs/SOUNDS.md "Juno-106 .syx import", GitHub issue 81) with Juno-106 SysEx built here from made-up
// patches: the frames (a Juno-106's, FM-106's named and extended ones, manual mode, parameter messages, errors), the
// switch bytes, each control's place in the VA patch, the notes, the sound and its record, the manager's library items;
// FM-106's JSON patch lists; the JU-06 packs (web/packs/ju-06-*.json) up to date with the converter; every blob checked by the firmware's own
// va_blob_ok (build/host/sound_templates --va-check, built by tests/run_cr_tests.sh; skipped when missing); JU-06's
// factory presets (firmware/src/ju06_presets.h) as tools/juno/make_ju06_presets.mjs writes them, and as the firmware
// loads them (--ju06-presets).
//   node web/test_juno.mjs
import { existsSync, readFileSync } from "node:fs";
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import { isJunoSyx, parseJunoSyx, parseJunoJson, junoDecode, junoToVa, junoVaPack, junoCutoffHz, junoName, soundFromJuno, JUNO_SLIDERS, JUNO_INIT } from "./fm1juno.js";
import { readSoundFile, recordValid, placeSound, parseSoundObjects, POOL_IDS, parseSyx, PATCH_SIZE } from "./fm1sounds.js";
import { libraryItemsFromFile, importNotes, readPack } from "./fm1manager.js";
import { ju06Presets, ju06Header, LEFT_OUT } from "../tools/juno/make_ju06_presets.mjs";

let fails = 0;
const ok = (c, what) => { console.log(`${what.padEnd(78)} ${c ? "ok" : "FAIL"}`); if (!c) fails++; };
const throws = (f, re) => { try { f(); return false; } catch (e) { return re.test(e.message) ? true : (console.log(`  (message: ${e.message})`), false); } };
const cat = (...parts) => Uint8Array.from(parts.flatMap((p) => [...p]));

/* ------------------------------------------------------------------ the frames --- */
// a patch: the 16 sliders (JUNO_SLIDERS' order) by name over a quiet default, and the two switch bytes
const S = Object.fromEntries(JUNO_SLIDERS.map((n, i) => [n, i]));
function sliders(set = {}) {
  const s = new Array(16).fill(0);
  s[S["VCF FREQ"]] = 64; s[S["VCA LEVEL"]] = 64; s[S["ENV S"]] = 127; s[S["ENV R"]] = 40;
  for (const [k, v] of Object.entries(set)) s[S[k]] = v;
  return s;
}
// sw1: range (0 16', 1 8', 2 4'), pulse, saw, chorus (off, I, II, I+II); sw2: PWM manual, VCF env negative, VCA gate, HPF
const sw1 = ({ range = 1, pulse = false, saw = true, chorus = "off" } = {}) =>
  (range === 2 ? 4 : range === 1 ? 2 : 1) | (pulse ? 8 : 0) | (saw ? 16 : 0) | { off: 32, I: 64, II: 0, "I+II": 96 }[chorus];
const sw2 = ({ manual = false, neg = false, gate = false, hpf = 1 } = {}) => (manual ? 1 : 0) | (neg ? 2 : 0) | (gate ? 4 : 0) | ((3 - hpf) << 3);
// F0 41 30 0n pp <16> sw1 sw2 [name 16] [extra] F7
const frame = (s, a, b, { cmd = 0x30, ch = 0, pp = 0, name = null, extra = null } = {}) => Uint8Array.from([0xF0, 0x41, cmd, ch, pp, ...s, a, b,
  ...(name === null ? [] : [...name.padEnd(16).slice(0, 16)].map((c) => c.charCodeAt(0))), ...(extra || []), 0xF7]);
const one = (set, w1, w2, opts) => parseJunoSyx(frame(sliders(set), sw1(w1), sw2(w2), opts)).patches[0];
const va = (set, w1, w2, opts) => junoToVa(one(set, w1, w2, opts));
// the VA patch's places (eng_va.c)
const O = (k, f) => k * 6 + ["WAVE", "LEVEL", "COARSE", "FINE", "SHAPE", "KTRK"].indexOf(f);
const E = (k, f) => 32 + k * 5 + ["ATK", "HOLD", "DEC", "SUS", "REL"].indexOf(f);
const L = (k, f) => 53 + k * 5 + ["RATE", "WAVE", "DEPTH", "FADE", "SYNC"].indexOf(f);
const CUT = 27, RES = 28, FKTRK = 30, FENV = 31, VEL = 52, OMODE = 99, FENVF = 103, MFINE0 = 106;
const mods = (v) => Array.from({ length: 8 }, (_, k) => ({ src: v[73 + 3 * k], dst: v[74 + 3 * k], amt: v[75 + 3 * k], fine: k < 7 ? (v[MFINE0] >> k) & 1 : v[107] & 1 }))
  .filter((m) => m.src);
const has = (v, src, dst) => mods(v).find((m) => m.src === src && m.dst === dst);
const amtOf = (m) => (m ? (m.fine ? m.amt / 10 : m.amt) : 0);
// the mod wheel's two slots (MODW -> DEP3, LFO3 -> PITCH) and the others
const WHEEL = (m) => (m.src === 12 && m.dst === 28) || (m.src === 7 && m.dst === 1);
const own = (v) => mods(v).filter((m) => !WHEEL(m));
// the wheel at slots k, k + 1 of v, LFO 3 the Juno's LFO (LFO 1's when it is set) at DEPTH 0
const wheelAt = (v, k) => {
  const m = Array.from({ length: 2 }, (_, i) => ({ src: v[73 + 3 * (k + i)], dst: v[74 + 3 * (k + i)], amt: v[75 + 3 * (k + i)], fine: (v[MFINE0] >> (k + i)) & 1 }));
  return m[0].src === 12 && m[0].dst === 28 && m[0].amt === 63 && !m[0].fine && m[1].src === 7 && m[1].dst === 1 && m[1].fine &&
    Math.abs(amtOf(m[1]) * 18.75 - 1200 * Math.log2(1 + 127 / 2048)) < 1 && v[L(2, "DEPTH")] === 0 && v[L(2, "WAVE")] === 1;
};

{
  const a = frame(sliders(), sw1(), sw2()), b = frame(sliders({ "LFO RATE": 9 }), sw1(), sw2(), { pp: 5, ch: 0x30, name: "Named Patch" });
  const c = frame(sliders(), sw1(), sw2(), { name: "Extended", extra: new Array(19).fill(1) });
  const d = frame(sliders(), sw1(), sw2(), { cmd: 0x31, ch: 3 });
  const p = parseJunoSyx(cat(a, Uint8Array.from([0xF0, 0x41, 0x32, 0x00, 0x05, 0x40, 0xF7]), b, c, d));
  ok(a.length === 24 && b.length === 40 && p.patches.length === 4, "frames: a Juno-106 patch is 24 bytes, FM-106's named one 40; four patches read");
  ok(p.patches[0].name === "" && p.patches[1].name === "Named Patch" && p.patches[1].program === 5 && p.patches[1].sliders[0] === 9,
     "frames: the name (16 bytes after the switches), the patch number, the sliders");
  ok(p.patches[2].extra && !p.patches[1].extra && p.patches[3].manual && !p.patches[0].manual, "frames: FM-106's extra bytes and manual mode (F0 41 31) seen");
  ok(p.notes.length === 1 && /1 parameter message \(F0 41 32\) skipped/.test(p.notes[0]), `frames: a parameter message is skipped with a note (${p.notes[0]})`);
  ok(/arpeggio, tape, reverb/.test(junoToVa(p.patches[2]).notes.join()) && /manual-mode/.test(junoToVa(p.patches[3]).notes.join()),
     "frames: FM-106's extra settings and a manual-mode message are noted");
  const short = Uint8Array.from([0xF0, 0x41, 0x30, 0, 0, 1, 2, 3, 0xF7]);
  ok(parseJunoSyx(cat(short, a)).patches.length === 1 && /cut short/.test(parseJunoSyx(cat(short, a)).notes[0]), "frames: a patch message cut short is skipped with a note");
  ok(throws(() => parseJunoSyx(new Uint8Array(0)), /empty/) && throws(() => parseJunoSyx(Uint8Array.from([1, 2, 3])), /Not a SysEx/) &&
     throws(() => parseJunoSyx(a.subarray(0, 20)), /no end/) && throws(() => parseJunoSyx(Uint8Array.from([0xF0, 0x41, 0x30, 0x80, 0xF7])), /cut short/) &&
     throws(() => parseJunoSyx(Uint8Array.from([0xF0, 0x43, 0, 0, 1, 0x1B, 0xF7])), /No Juno-106 patch/), "frames: empty, not SysEx, no F7, a status byte inside, no patch: refused");
  // FM-106's JSON (Librarian.html's FACTORY_PRESETS, presets/Lixor_Bank.json): {name, sliders, sw1, sw2} each
  const list = [{ name: "A11 Brass", sliders: sliders({ "VCF FREQ": 90 }), sw1: sw1({ pulse: true }), sw2: sw2() }, { name: " Pad ", sliders: sliders(), sw1: sw1(), sw2: sw2({ gate: true }) }];
  const j = parseJunoJson(JSON.stringify(list)), j2 = parseJunoJson({ patches: list });
  ok(j.patches.length === 2 && !j.notes.length && j.patches[0].name === "A11 Brass" && j.patches[1].name === "Pad" && j.patches[1].program === 1 &&
     j.patches[0].sliders instanceof Uint8Array && j.patches[0].sliders[S["VCF FREQ"]] === 90 && j.patches[0].sw1 === list[0].sw1 &&
     !j.patches[0].manual && !j.patches[0].extra && j2.patches[1].sw2 === list[1].sw2 && soundFromJuno(j, 1).name === "A11 Brass",
     "JSON: FM-106's patch list (text, a list or {patches}) read as parseJunoSyx's, made a sound");
  ok(throws(() => parseJunoJson("{"), /Not JSON/) && throws(() => parseJunoJson([]), /No Juno-106 patch list/) &&
     throws(() => parseJunoJson([{ ...list[0], sliders: list[0].sliders.slice(1) }]), /Patch 1/) &&
     throws(() => parseJunoJson([list[0], { ...list[1], sw1: 128 }]), /Patch 2/), "JSON: not JSON, no list, 15 sliders, a value of 128: refused");
  const dx7 = Uint8Array.from([0xF0, 0x43, 0x00, 0x00, 0x01, 0x1B, ...new Array(155).fill(0), 0, 0xF7]);
  ok(isJunoSyx(a) && isJunoSyx(b) && isJunoSyx(d) && !isJunoSyx(dx7) && !isJunoSyx(Uint8Array.from([0xF0, 0x41, 0x10, 0xF7])) && !isJunoSyx([0xF0]),
     "isJunoSyx: Roland patch messages yes; a DX7 voice, another Roland message, not bytes: no");
}

/* ------------------------------------------------------------------ the switches --- */
{
  const d = (w1, w2) => junoDecode(one({}, w1, w2));
  ok(d({ range: 0 }).range === 0 && d({ range: 1 }).range === 1 && d({ range: 2 }).range === 2, "sw1: the range 16' 8' 4'");
  ok(d({ pulse: true, saw: false }).pulse && !d({ pulse: true, saw: false }).saw && d({}).saw && !d({}).pulse, "sw1: pulse and saw");
  ok(["off", "I", "II", "I+II"].every((c) => d({ chorus: c }).chorus === c), "sw1: the chorus off, I, II and I+II (FM-106's reading of both bits)");
  const w = d({}, { manual: true, neg: true, gate: true, hpf: 3 });
  ok(w.pwmManual && w.envNeg && w.gate && w.hpf === 3 && [0, 1, 2].every((h) => d({}, { hpf: h }).hpf === h) && !d({}, {}).gate,
     "sw2: PWM manual, the envelope's polarity, VCA gate, HPF 0..3 (stored inverted)");
}

/* ------------------------------------------------------------------ the mapping --- */
{
  const hz = Array.from({ length: 129 }, (_, s) => junoCutoffHz(s));
  ok(hz.every((h, i) => !i || h >= hz[i - 1]) && hz[0] < 20 && hz[64] > 500 && hz[64] < 1200 && hz[127] > 15000,
     `the cutoff's curve rises: ${hz[0].toFixed(1)} Hz at 0, ${hz[64].toFixed(0)} at 64, ${hz[127].toFixed(0)} at 127`);
  ok(Math.abs(junoCutoffHz(64.5) - Math.sqrt(hz[64] * hz[65])) < 0.01, "the cutoff between two sliders: log-linear");
  // the oscillators
  const saw = va({}, { saw: true });
  ok(saw.values[O(0, "WAVE")] === 0 && saw.values[O(0, "LEVEL")] > 60 && [1, 2, 3].every((k) => saw.values[O(k, "LEVEL")] === 0) && saw.values[O(0, "COARSE")] === 0,
     `a saw at 8': OSC 1 SAW at LEVEL ${saw.values[O(0, "LEVEL")]}, the others silent`);
  const all = va({ "DCO SUB": 127, "DCO NOISE": 127 }, { range: 0, pulse: true, saw: true });
  ok(all.values[O(0, "COARSE")] === -12 && all.values[O(1, "COARSE")] === -12 && all.values[O(1, "WAVE")] === 1 && all.values[O(2, "COARSE")] === -24 &&
     all.values[O(2, "WAVE")] === 1 && all.values[OMODE + 3] === 2 && all.values[O(3, "KTRK")] === 0 && all.values[O(3, "WAVE")] === 0,
     "16': saw and pulse at -12, the sub a square at -24, the noise OSC 4 NOISE WHITE without key tracking");
  const lv = (r) => [0, 1, 2, 3].reduce((t, k) => t + (r.values[O(k, "LEVEL")] / 127) ** 2, 0);
  ok(lv(all) <= 0.701 && lv(saw) < lv(va({ "DCO SUB": 64 }, { pulse: true })) && lv(va({ "VCA LEVEL": 20 })) < lv(saw),
     `levels: at most 0.7 in all (${lv(all).toFixed(2)}); more oscillators louder; VCA LEVEL lowers them`);
  const pw = (n, manual) => va({ "DCO PWM": n }, { pulse: true, saw: false }, { manual }).values;
  ok(pw(0, true)[O(1, "SHAPE")] === 0 && pw(105, true)[O(1, "SHAPE")] === 127 && pw(127, true)[O(1, "SHAPE")] === 127 && !own(pw(60, true)).length,
     "PWM MAN: the width itself (0: a square, 105 and up: FM-106's 95 %, the VA's narrowest)");
  const pl = pw(80, false), m = has(pl, 5, 11);
  ok(Math.abs(pl[O(1, "SHAPE")] - 48) <= 1 && m && Math.abs(amtOf(m) - 24) <= 1 && pl[L(0, "WAVE")] === 1 && pl[L(0, "DEPTH")] === 127,
     `PWM LFO: the width's middle (SHAPE ${pl[O(1, "SHAPE")]}) swung by LFO 1 (a triangle) on SHP2 (${amtOf(m)})`);
  // the filter
  const r0 = va({ "VCF RES": 0 }), r127 = va({ "VCF RES": 127 }), r64 = va({ "VCF RES": 64 });
  ok(r0.values[RES] === 0 && r127.values[RES] === 127 && r64.values[RES] > 90 && r64.values[RES] < 127, `RES: 0 -> 0, 64 -> ${r64.values[RES]}, 127 -> 127`);
  const cutVA = (h) => 127 * Math.log2(h / 30) / Math.log2(16000 / 30);
  ok(Math.abs(va({ "VCF FREQ": 64, "VCF RES": 100 }).values[CUT] - Math.round(cutVA(hz[64]))) <= 1 &&
     Math.abs(r0.values[CUT] - Math.round(cutVA(hz[64]) - 10)) <= 1, "CUT: the same frequency with resonance, 10 steps (0.7 octave) lower without");
  ok(/self-oscillates/.test(r127.notes.join()) && !/self-oscillates/.test(r64.notes.join()), "RES 127 with an oscillator: noted (the VA's filter does not sing)");
  const ep = va({ "VCF ENV": 80, "VCF FREQ": 30 }), en = va({ "VCF ENV": 80, "VCF FREQ": 100 }, {}, { neg: true });
  const fe = (v) => v.values[FENV] + v.values[FENVF] / 100;
  ok(fe(ep) > 20 && fe(en) < -20 && ep.values[FENVF] >= 0 && ep.values[FENVF] <= 99, `VCF ENV: FENV ${fe(ep).toFixed(2)} up, ${fe(en).toFixed(2)} inverted (hundredths)`);
  ok(Math.abs(ep.values[CUT] + 2 * fe(ep) - Math.min(127, Math.round(cutVA(junoCutoffHz(30 + 80 * 254 / 256)) - 10))) <= 1,
     "VCF ENV: the envelope's top lands on the Juno's (FENV x 2 cutoff steps)");
  const fl = va({ "VCF FREQ": 0, "VCF ENV": 95, "ENV A": 40, "ENV D": 70, "ENV S": 0, "ENV R": 70 }).values, nf = va({ "VCF FREQ": 70, "VCF ENV": 40, "ENV D": 70 }).values;
  ok(fl[E(1, "DEC")] < fl[E(0, "DEC")] && fl[E(1, "REL")] < fl[E(0, "REL")] && fl[E(1, "ATK")] > fl[E(0, "ATK")] &&
     nf[E(1, "DEC")] === nf[E(0, "DEC")], "VCF ENV from below the VA's 30 Hz floor: ENV 2 decays sooner, rises later (the course's middle on time); above it, as ENV 1");
  const kt = (k) => va({ "VCF KYBD": k }).values[FKTRK];
  ok(kt(0) === 0 && kt(64) > 20 && kt(64) < kt(127) && kt(127) > 90, `VCF KYBD: 0 -> 0, 64 -> ${kt(64)}, 127 -> ${kt(127)}`);
  const lf = va({ "VCF LFO": 60, "LFO RATE": 64 }), lm = has(lf.values, 5, 14);
  ok(lm && amtOf(lm) > 3 && lf.values[L(0, "RATE")] > 0, `VCF LFO: LFO 1 on CUT (${amtOf(lm)})`);
  // pitch, the LFO
  const dl = va({ "DCO LFO": 127, "LFO RATE": 100 }).values, pm = has(dl, 5, 1);
  ok(pm && pm.fine && Math.abs(amtOf(pm) - 5.5) <= 0.1 && dl[MFINE0], `DCO LFO 127: LFO 1 on PITCH, +-${(amtOf(pm) * 18.75).toFixed(0)} ct (FM-106's 104), a fine amount (version 5)`);
  const unfine = junoToVa(one({})).values.slice();
  unfine[MFINE0] = unfine[107] = 0;
  ok(junoToVa(one({})).blob[1] === 5 && junoVaPack(unfine)[1] === 4, "the blob: version 5 with a fine amount (the wheel's: every sound), else 4");
  // the mod wheel
  const wv = va({ "DCO LFO": 40, "LFO RATE": 90, "LFO DELAY": 50 }, { pulse: true }).values, wn = mods(wv).length;
  ok(wheelAt(wv, wn - 2) && own(wv).length === wn - 2 && wv[L(2, "RATE")] === wv[L(0, "RATE")] && wv[L(2, "FADE")] === wv[L(0, "FADE")] &&
     wv[L(2, "FADE")] > 0 && wheelAt(va({}).values, 0) && va({ "LFO RATE": 30 }).values[L(2, "RATE")] < va({ "LFO RATE": 90 }).values[L(2, "RATE")],
     `the mod wheel (CC 1): MODW opens LFO 3 (DEP3 63), LFO 3 on PITCH +-${(5.6 * 18.75).toFixed(0)} ct at the top (FM-106's CC 1 at 127), the Juno's LFO RATE and DELAY, the VA sound's last two slots`);
  const rate = (r) => va({ "DCO LFO": 20, "LFO RATE": r }).values[L(0, "RATE")];
  const hzOf = (v) => 0.05 * 800 ** (v / 127);
  ok(Math.abs(Math.log2(hzOf(rate(127)) / 15.65)) < 0.06 && Math.abs(Math.log2(hzOf(rate(64)) / (64 * 0.12322))) < 0.06 && rate(0) === 13,
     `LFO RATE: FM-106's Hz (127: ${hzOf(rate(127)).toFixed(1)} Hz); 0 -> about 0.1 Hz`);
  ok(/LFO RATE 0/.test(va({ "DCO LFO": 20, "LFO RATE": 0 }).notes.join()), "LFO RATE 0: noted");
  const fade = (d) => va({ "DCO LFO": 20, "LFO RATE": 64, "LFO DELAY": d }).values[L(0, "FADE")];
  ok(fade(0) === 0 && fade(30) > 0 && fade(30) < fade(100), `LFO DELAY: FADE 0, ${fade(30)}, ${fade(100)}`);
  // the envelope
  const env = va({ "ENV A": 0, "ENV D": 60, "ENV S": 64, "ENV R": 90 }).values, gate = va({ "ENV A": 50, "ENV S": 20 }, {}, { gate: true }).values;
  ok(env[E(0, "ATK")] === 20 && env[E(1, "ATK")] === 20 && env[E(0, "DEC")] === env[E(1, "DEC")] && env[E(1, "SUS")] === 64 &&
     Math.abs(env[E(0, "SUS")] - 64) <= 6 && env[VEL] === 0, `ENV: one ADSR for ENV 1 and 2 (ATK 0 -> 20: one tick), ENV 1's SUS by the VCA's response (${env[E(0, "SUS")]}), no velocity`);
  ok([gate[E(0, "ATK")], gate[E(0, "DEC")], gate[E(0, "SUS")], gate[E(0, "REL")]].join() === "6,0,127,16" && gate[E(1, "SUS")] === 20,
     "VCA GATE: ENV 1 a gate (the VCA's RC), ENV 2 the ADSR");
  const longR = va({ "ENV R": 120 });
  ok(longR.values[E(0, "REL")] === 127 && /ENV R 120 \(\d+ s\): the VA's longest release is 10 s/.test(longR.notes.join()), "a release past 10 s: the longest, noted");
}

/* ------------------------------------------------------------------ the extras: chorus, the singing filter --- */
{
  const ch = va({}, { chorus: "II" }), cm = has(ch.values, 6, 5);
  ok(ch.values[O(3, "LEVEL")] === ch.values[O(0, "LEVEL")] && ch.values[O(3, "WAVE")] === 0 && cm && Math.abs(amtOf(cm) - 0.5) < 0.05 &&
     ch.values[L(1, "WAVE")] === 3 && Math.abs(0.05 * 800 ** (ch.values[L(1, "RATE")] / 127) - 0.863) < 0.05 && /Chorus II: the FM-1's chorus is the part's send/.test(ch.notes.join()),
     `chorus II: a copy of the saw on OSC 4, LFO 2 (0.86 Hz, square) swinging its pitch ${amtOf(cm)} steps`);
  const c12 = va({}, { chorus: "I+II" });
  ok(c12.values[L(1, "WAVE")] === 0 && amtOf(has(c12.values, 6, 5)) > 1, "chorus I+II: the fast vibrato's copy (a sine)");
  const full = va({ "DCO SUB": 60, "DCO NOISE": 60 }, { chorus: "I", pulse: true });
  ok(!has(full.values, 6, 5) && /turn the part's CHORUS send up/.test(full.notes.join()), "chorus with four oscillators in use: no copy, noted");
  const pc = va({ "DCO PWM": 60 }, { chorus: "I", pulse: true, saw: false });
  ok(has(pc.values, 5, 10 + 3) && has(pc.values, 5, 11) && has(pc.values, 6, 5), "chorus on a PWM pulse: the copy's width swings too");
  ok(!/Chorus/.test(va({}, { chorus: "off" }).notes.join()), "chorus off: nothing");
  const sing = va({ "VCF RES": 127, "VCF FREQ": 60, "VCF KYBD": 127, "VCF ENV": 20, "VCF LFO": 10, "LFO RATE": 60, "DCO LFO": 50 }, { saw: false });
  const sv = sing.values;
  ok(sv[O(0, "WAVE")] === 3 && sv[O(0, "LEVEL")] > 0 && sv[O(0, "KTRK")] === 1 && sv[CUT] === 127 && sv[RES] === 0 &&
     has(sv, 2, 2) && has(sv, 5, 2) && !has(sv, 5, 1) && /sings on its own/.test(sing.notes.join()),
     "no oscillator, RES 127: a sine at the cutoff, following the keys; ENV 2 and LFO 1 on its pitch, no DCO vibrato");
  const st = 12 * Math.log2(junoCutoffHz(60) / 261.6256);
  ok(Math.abs(sv[O(0, "COARSE")] + sv[O(0, "FINE")] / 100 - st) < 0.01, `the singing filter's pitch: ${st.toFixed(2)} st from C4`);
  const mute = va({ "VCF RES": 40 }, { saw: false });
  ok([0, 1, 2, 3].every((k) => mute.values[O(k, "LEVEL")] === 0) && /silent/.test(mute.notes.join()), "no oscillator, little resonance: silent, as on the Juno (noted)");
  ok(/HPF 0/.test(va({}, {}, { hpf: 0 }).notes.join()) && !va({}, {}, { hpf: 1 }).notes.length &&
     va({ "DCO SUB": 100 }, {}, { hpf: 3 }).values[O(2, "LEVEL")] < va({ "DCO SUB": 100 }, {}, { hpf: 1 }).values[O(2, "LEVEL")],
     "HPF: 1 flat and nothing to say; 0 noted; 3 lowers the sub");
}

/* ------------------------------------------------------------------ names, the sound --- */
{
  ok(junoName("Palmer String") === "Palmer Strng" && junoName("Landscape Str") === "Landscap Str" && junoName("Short") === "Short" &&
     junoName("", 7) === "JUNO 07" && junoName("  aéb  ") === "a b" && junoName("XXXXXXXXXXXXXXX") === "XXXXXXXXXXXX" &&
     [junoName("Helicopter Polyphonic Strings")].every((n) => n.length <= 12),
     `names: 12 characters, vowels of the longest words first ("${junoName("Helicopter Polyphonic Strings")}")`);
  ok(junoName("A36 Strings III") === "A36 Strn III" && junoName("A16 Brass & Str") === "A16 Brs & St" &&
     junoName("BAS Velocity Screamer") === "BAS Vlct Scr" && junoName("BAS Velocity Screamer II") === "BAS Vl Sc II" &&
     junoName("SEQ Synch Bass 94BPM") === "SEQ Sy Bs 94",
     "names: then the last letters of the longest words, a roman numeral, a number, a first word in capitals and a lone sign kept");
  const parsed = parseJunoSyx(cat(frame(sliders({ "VCF FREQ": 90 }), sw1({ pulse: true }), sw2(), { name: "Palmer String" }), frame(sliders(), sw1(), sw2())));
  const s = soundFromJuno(parsed, 1), r = s.record, np = r[3];
  ok(recordValid(r) && r[2] === 17 && s.engine === 17 && s.engineName === "JU-06" && s.kind === "va" && s.patch.length === PATCH_SIZE.va && s.name === "Palmer Strng" &&
     String.fromCharCode(...r.subarray(4, 16)).replace(/\0+$/, "") === "Palmer Strng" && r[175] === 0xA6 && r[191] === 0,
     "the sound: a valid JU-06 record (engine 17, the template's), its name, added to the pool (binding mark, flags 0)");
  const sv = soundFromJuno(parsed, 1, { engine: 13 }), pj = parsed.patches[0], eq = (a, b) => Buffer.from(a).equals(Buffer.from(b));
  ok(sv.record[2] === 13 && sv.engine === 13 && sv.record.every((b, i) => i === 2 || (i >= 16 + np - 8 && i < 16 + np) || b === r[i]) &&
     eq(sv.patch, junoToVa(pj).blob) && eq(s.patch, junoToVa(pj, { panel: true }).blob) &&
     throws(() => soundFromJuno(parsed, 1, { engine: 12 }), /JU-06 or a VA sound/),
     "the sound as a VA sound (engine 13) on request: the same record (its engine and macros aside), the VA's layout; a JU-06 sound the panel's");
  const mac = junoToVa(pj, { panel: true }).macros, macV = junoToVa(pj).macros;
  ok(mac.every((v, k) => r[16 + np - 8 + k] === v + 64) && mac[0] === junoToVa(pj, { panel: true }).values[CUT] &&
     macV.every((v, k) => sv.record[16 + np - 8 + k] === v + 64),
     "the sound: the record's macros (P_E0..P_E7) are the patch's CUT RES FENV DRIVE MIX DTN ATK REL");
  ok(s.juno.name === "Palmer String" && s.juno.sliders.length === 16 && soundFromJuno(parsed, 2).name === "JUNO 02" &&
     throws(() => soundFromJuno(parsed, 3), /not in the file/), "the sound keeps the Juno patch; an unnamed patch is JUNO n; a bad index refused");
  // into a slot of the pool
  const objs = new Map(POOL_IDS.map((id) => [id, new Uint8Array(0)]));
  const placed = placeSound(objs, 1, s), slot = parseSoundObjects(placed.objs).slots[0];
  ok(slot.used && slot.engine === 17 && slot.patch === "va" && slot.added && slot.name === "Palmer Strng", "placed in the pool: U001, JU-06, its (VA) patch, an added sound");
  const old = placeSound(objs, 1, s, -1, { ju06: false }), oslot = parseSoundObjects(old.objs).slots[0];
  ok(oslot.engine === 13 && oslot.patch === "va" && /no JU-06 engine/.test(old.notes.join()), "placed on a firmware without JU-06: a VA sound, with a note");
  // the manager's library
  const items = libraryItemsFromFile("bank.syx", cat(Uint8Array.from([0xF0, 0x41, 0x32, 0, 5, 64, 0xF7]), frame(sliders(), sw1({ chorus: "I" }), sw2(), { name: "One" }), frame(sliders(), sw1(), sw2({ hpf: 0 }), { name: "Two" })));
  const n0 = importNotes(items[0]);
  ok(items.length === 2 && items.every((it) => it.engine === 17 && it.pool === 17 && it.kind === "va" && it.patch && it.file.juno) && n0.from === "Juno-106" &&
     /parameter message/.test(n0.notes[0]) && !/Chorus|HPF/.test(n0.notes.join()) && importNotes(items[1]) === null,
     "the library: a Juno .syx gives JU-06 items, the file's notes on the first, each its own (a JU-06 sound's chorus and HPF its own: no note)");
  ok(readSoundFile(items[0].file).kind === "va" && items[0].file.juno.notes.length === n0.notes.length, "the library: the sound file reads back, its notes kept");
  const dx7 = Uint8Array.from([0xF0, 0x43, 0x00, 0x00, 0x01, 0x1B, ...new Array(145).fill(0), ...[..."DX7 VOICE "].map((c) => c.charCodeAt(0)), 0, 0xF7]);
  dx7[161] = (128 - (dx7.subarray(6, 161).reduce((a, b) => a + b, 0) & 127)) & 127;
  ok(parseSyx(dx7).kind === "fm6" && libraryItemsFromFile("v.syx", dx7)[0].engine === 12 && !importNotes(libraryItemsFromFile("v.syx", dx7)[0]),
     "the library: a DX7 .syx still goes to FM6");
}

/* ------------------------------------------------------------------ JU-06's panel (a JU-06 sound) --- */
{
  const ju = (set, w1, w2, opts) => junoToVa(one(set, w1, w2, opts), { panel: true });
  const s = ju({}, { saw: true });
  ok(s.values[O(0, "WAVE")] === 0 && s.values[O(1, "WAVE")] === 1 && s.values[O(2, "WAVE")] === 1 && s.values[O(2, "COARSE")] === -12 &&
     s.values[OMODE + 3] === 2 && s.values[O(3, "KTRK")] === 0 && [1, 2, 3].every((k) => s.values[O(k, "LEVEL")] === 0) &&
     s.values[O(0, "LEVEL")] === va({}, { saw: true }).values[O(0, "LEVEL")] && s.blob.length === PATCH_SIZE.va,
     "panel: OSC 1 saw, 2 pulse, 3 sub an octave down, 4 noise, always there, the ones off at LEVEL 0; the saw's level the VA sound's");
  const set = { "DCO LFO": 40, "VCF LFO": 50, "DCO PWM": 80 }, r = ju(set, { pulse: true, saw: false }), rv = va(set, { pulse: true, saw: false });
  const m = mods(r.values);
  ok(m[0].src === 5 && m[0].dst === 1 && m[1].src === 5 && m[1].dst === 14 && m[2].src === 5 && m[2].dst === 11 &&
     amtOf(m[0]) === amtOf(has(rv.values, 5, 1)) && amtOf(m[1]) === amtOf(has(rv.values, 5, 14)) && amtOf(m[2]) === amtOf(has(rv.values, 5, 11)) &&
     amtOf(m[0]) > 0 && amtOf(m[1]) > 0 && amtOf(m[2]) > 0 && r.values[O(1, "SHAPE")] === rv.values[O(1, "SHAPE")],
     `panel: MOD 1 the DCO LFO (${amtOf(m[0])}), MOD 2 the VCF LFO (${amtOf(m[1])}), MOD 3 the PWM LFO (${amtOf(m[2])}): the VA sound's amounts in fixed slots`);
  const z = mods(s.values);
  ok(z.slice(0, 3).every((x, k) => x.src === 5 && x.dst === [1, 14, 11][k] && x.amt === 0 && !x.fine) && z.length === 5 &&
     s.values[L(0, "WAVE")] === 1 && s.values[L(0, "DEPTH")] === 127 && s.values[L(0, "RATE")] === va({ "DCO LFO": 10 }).values[L(0, "RATE")] &&
     !/LFO RATE 0/.test(ju({ "LFO RATE": 0 }).notes.join()),
     "panel: the three routes there at 0 when off, LFO 1 the Juno's LFO all the same (the panel's sliders bring them in)");
  const wd = ju({ "LFO RATE": 90, "LFO DELAY": 50 }).values;
  ok(wheelAt(s.values, 3) && wheelAt(wd, 3) && wd[L(2, "RATE")] === wd[L(0, "RATE")] && wd[L(2, "FADE")] === wd[L(0, "FADE")] && wd[L(2, "FADE")] > 0 &&
     wheelAt(ju(set, { pulse: true, saw: false }).values, 3),
     "panel: MOD 4 and MOD 5 the mod wheel's vibrato on every sound (MODW -> DEP3, LFO3 -> PITCH), LFO 3 at LFO 1's RATE and DELAY");
  // the Juno's chorus, HPF and ranges (version 6: value 107's bits 1..5 above slot 8's tenths)
  const cho = (v) => (v[107] >> 3) & 3, hpf = (v) => (v[107] >> 1) & 3, junoOn = (v) => (v[107] >> 5) & 1;
  const c = ju({}, { chorus: "II" });
  ok(["off", "I", "II", "I+II"].every((x, k) => cho(ju({}, { chorus: x }).values) === k && ju({}, { chorus: x }).chorus === 0) &&
     !has(c.values, 6, 5) && c.values[O(3, "LEVEL")] === 0 && c.values[O(0, "LEVEL")] === s.values[O(0, "LEVEL")] && !/Chorus/.test(c.notes.join()) &&
     va({}, { chorus: "II" }).chorus === 0 && !(va({}, { chorus: "II" }).values[107] >> 1),
     "panel: the chorus the sound's own (CHORUS off, I, II, I+II), no copy on an oscillator, the part's send left at 0; a VA sound none of it");
  const hs = [0, 1, 2, 3].map((h) => ju({ "DCO SUB": 100 }, {}, { hpf: h }));
  ok(hs.every((x, h) => hpf(x.values) === [3, 0, 1, 2][h] && !/HPF/.test(x.notes.join()) && x.values[O(2, "LEVEL")] === hs[1].values[O(2, "LEVEL")]) &&
     hs.every((x) => junoOn(x.values) && x.blob[1] === 6 && !(x.values[107] & 1)),
     "panel: HPF 0 the boost (3), 1 flat (0), 2 236 Hz (1), 3 754 Hz (2), the levels as they are, no note; JUNO on; version 6");
  // the ranges: DEC and REL on JUNO's scale (3 times the VA's); RES on JUNO's law, k >= 4 self-oscillating (121 on)
  const tm = (v) => 10 ** (4 * v / 127), e3 = ju({ "ENV D": 60, "ENV S": 40, "ENV R": 90 }).values, e1 = va({ "ENV D": 60, "ENV S": 40, "ENV R": 90 }).values;
  ok([E(0, "DEC"), E(0, "REL"), E(1, "DEC"), E(1, "REL")].every((i) => Math.abs(3 * tm(e3[i]) / tm(e1[i]) - 1) < 0.04) && e3[E(0, "ATK")] === e1[E(0, "ATK")] &&
     ju({ "ENV R": 110 }).values[E(0, "REL")] < 127 && !/release/.test(ju({ "ENV R": 110 }).notes.join()) &&
     /ENV R 120 \(\d+ s\): JU-06's longest release is 30 s/.test(ju({ "ENV R": 120 }).notes.join()),
     `panel: DEC and REL on JUNO's scale (a third of the value's time: ${e3[E(0, "REL")]} for the VA's ${e1[E(0, "REL")]}), the attack as it is; past 30 s noted`);
  const g = ju({ "ENV A": 50 }, {}, { gate: true }).values;
  ok([g[E(0, "ATK")], g[E(0, "DEC")], g[E(0, "SUS")], g[E(0, "REL")]].join() === "6,0,127,16", "panel: VCA GATE ENV 1 6 / 0 / 127 / 16 (eng_va.c va_ju06_with's gate)");
  const res = (n) => ju({ "VCF RES": n }).values[RES], kd = (r) => (r <= 96 ? 8192 - 60 * r : Math.floor(2552 * (127 - r) ** 2 / 961) - 120);
  ok([0, 40].every((n) => res(n) === va({ "VCF RES": n }).values[RES]) && [64, 80, 96].every((n) => Math.abs(kd(res(n)) / (8192 - 60 * va({ "VCF RES": n }).values[RES]) - 1) < 0.1) &&
     res(118) <= 120 && res(119) >= 121 && res(127) === 127 &&
     [96, 100, 105, 110, 115, 118, 119, 127].every((n, i, a) => !i || res(n) >= res(a[i - 1])) && kd(res(110)) > 0 && kd(res(119)) < 0 &&
     !/self-oscillates/.test(ju({ "VCF RES": 127 }).notes.join()),
     `panel: RES on JUNO's law: a VA sound's damping (the same value to 96), ${[96, 110, 115, 118, 119, 127].map(res).join(" ")} for the Juno's 96 110 115 118 119 127 (self-oscillating from 119), no note`);
  const sing = ju({ "VCF RES": 127, "VCF ENV": 60, "VCF LFO": 40 }, { saw: false, pulse: false });
  const ms = mods(sing.values), ie = ms.findIndex((x) => x.src === 2 && x.dst === 2), il = ms.findIndex((x) => x.src === 5 && x.dst === 2);
  ok(sing.values[O(0, "WAVE")] === 3 && ie >= 5 && il >= 5 && ms[1].dst === 14 && ms[1].amt === 0 && wheelAt(sing.values, 3),
     "panel: the singing filter's sine on OSC 1, its ENV 2 and LFO 1 routes after the panel's three and the wheel's two (MOD 2 left at 0)");
  const parsed = parseJunoSyx(frame(sliders(), sw1({ chorus: "I+II" }), sw2(), { name: "Wide" }));
  ok(soundFromJuno(parsed, 1).record[16 + 34] === 64 && soundFromJuno(parsed, 1, { engine: 13 }).record[16 + 34] === 64,
     "panel: a JU-06 record's CHORUS send (P_CHOR) the template's 0, as a VA record's: the chorus is in the sound");
}

/* ------------------------------------------------------------------ the JU-06 packs --- */
// the Juno-106's factory banks A and B (the installers place them: packs/ju-06-install.json), Future Classic and Lixor
// (the manager's packs): 64 JU-06 sounds each, listed in index.json, made by today's converter, every name its own
const index = JSON.parse(readFileSync(new URL("./packs/index.json", import.meta.url), "utf8"));
const JU_PACKS = ["ju-06-factory-a.json", "ju-06-factory-b.json", "ju-06-future-classic.json", "ju-06-lixor.json"];
const packFiles = {};
for (const file of JU_PACKS) {
  const pack = JSON.parse(readFileSync(new URL(`./packs/${file}`, import.meta.url), "utf8")), files = packFiles[file] = readPack(pack);
  const entry = index.packs.find((p) => p.file === file);
  ok(files.length === 64 && entry && entry.count === 64 && entry.engine === 17 && pack.engine === 17 && entry.name === pack.name && pack.licence &&
     files.every((f) => readSoundFile(f).kind === "va" && readSoundFile(f).engine === 17 && f.juno && f.binding === null),
     `${file}: 64 JU-06 sounds (engine 17, a VA patch each), listed in index.json, each with its Juno patch`);
  const again = files.map((f) => {
    const p = { sliders: Uint8Array.from(f.juno.sliders), sw1: f.juno.sw1, sw2: f.juno.sw2, name: f.juno.name, program: f.juno.program };
    return Buffer.from(junoToVa(p, { panel: true }).blob).toString("base64") === f.patch.data && junoName(f.juno.name) === f.name;
  });
  ok(again.every(Boolean), `${file}: made by today's converter (${again.filter((x) => !x).length} differ: tools/juno/make_juno_pack.mjs makes it again)`);
}
const fa = packFiles["ju-06-factory-a.json"], fb = packFiles["ju-06-factory-b.json"], allNames = JU_PACKS.flatMap((f) => packFiles[f].map((s) => s.name));
ok(fa.every((s, k) => s.name.startsWith(`A${1 + (k >> 3)}${1 + (k & 7)} `) && s.juno.program === k) && fb.every((s, k) => s.name.startsWith(`B${1 + (k >> 3)}${1 + (k & 7)} `)) &&
   fa[0].name === "A11 Brass" && fa[21].name === "A36 Strn III" && fb[0].name === "B11 Strings" && new Set(allNames).size === 256 &&
   index.packs.filter((p) => p.file.startsWith("ju-06")).map((p) => p.file).join() === JU_PACKS.join(),
   "JU-06 packs: factory A11..A88 and B11..B88 in order, their places in their names; 256 names all different (a pack updates by name); index order A, B, Future Classic, Lixor");
const files = fa;

/* ------------------------------------------------------------- JU-06's presets --- */
const jp = ju06Presets(), jh = ju06Header(jp);
ok(readFileSync(new URL("../firmware/src/ju06_presets.h", import.meta.url), "utf8") === jh.text,
   "JU-06 presets: firmware/src/ju06_presets.h is tools/juno/make_ju06_presets.mjs's");
ok(jp.length === 118 && LEFT_OUT.length === 11 && jp[0].name === "INIT JU-06" && jp[1].name === "BRASS" && jp[117].name === "OWGAN" &&
   jp.slice(1).every((p, k, a) => !k || p.place > a[k - 1].place) && jp.every((p) => /^[ -~]{1,12}$/.test(p.name) && !/["\\]/.test(p.name)) &&
   new Set(jp.map((p) => p.name)).size === 118,
   "JU-06 presets: INIT JU-06, then 117 of A11..B88 in order (BRASS .. OWGAN), 118 names of 1..12, all different");
ok(["B14 ORGAN I 2", "B31 BRASS 2", "B55 BRASS ENS 2", "B84 HIGH STRGS 2", "B85 ROCKET MEN 2", "A62 CLAV.", "B51 CLAV", "B54 AUTO REL SWP"]
     .every((x) => jp.some((p) => `${p.place} ${p.name}` === x)) && !jp.some((p) => LEFT_OUT.includes(p.place)),
   "JU-06 presets: Roland's names (a second alike: \" 2\"; over 12: by hand), no drum, percussion nor effect");
// the third region holds QUAD's, GRAIN's and WHEEL's lists too since 0.46-ju06.5 (1656 B, firmware/src/cr_res.h): the
// device build's linker is the guard, this one keeps the generator from growing past it
ok(jh.sizes.total + 1656 <= 8128 - 64, `JU-06 presets: ${jh.sizes.total} bytes, with the other lists' 1656 the third region's 8128 with 64 to spare`);
ok(jh.cols.every((i) => ![27, 28, 31, 29, 97, 98, 32, 34, 35, 36].includes(i)),
   "JU-06 presets: no column for the macros nor ENV 1 (the reader takes them from the preset_t)");

/* ------------------------------------------------------------------ the firmware --- */
const bin = fileURLToPath(new URL("../build/host/sound_templates", import.meta.url));   // (a path with spaces: not .pathname)
if (existsSync(bin)) {
  const check = (blobs) => execFileSync(bin, ["--va-check"], { input: blobs.map((b) => Buffer.from(b).toString("hex")).join("\n") + "\n" }).toString().trim().split("\n");
  const made = [{}, { "DCO LFO": 127, "LFO RATE": 127, "LFO DELAY": 127 }, { "VCF RES": 127, "VCF ENV": 127, "VCF FREQ": 0 }, { "VCF ENV": 127, "VCF FREQ": 127, "DCO SUB": 127, "DCO NOISE": 127 }]
    .flatMap((set) => [{}, { range: 0, pulse: true, chorus: "II" }, { range: 2, saw: false, pulse: true, chorus: "I+II" }, { saw: false }]
      .flatMap((w1) => [{}, { manual: true, neg: true, gate: true, hpf: 3 }].map((w2) => junoToVa(one(set, w1, w2)))));
  const res = check(made.map((m) => m.blob));
  ok(res.length === made.length && res.every((x, i) => x === `ok ${made[i].macros.join(" ")}`),
     `firmware: va_blob_ok takes ${made.length} made-up patches, its macros = ours`);
  const init = execFileSync(bin, ["--ju06-init"]).toString().trim().split(" "), ij = junoToVa(JUNO_INIT, { panel: true });
  ok(init[0] === Buffer.from(ij.blob).toString("hex") && init.slice(1, 4).join(" ") === "INIT JU-06 " + ij.macros[0] &&
     init.slice(3).map(Number).join() === ij.macros.join(), "firmware: INIT JU-06 (ju06_presets.h JUP_INIT) is the panel's conversion of JUNO_INIT, its macros too");
  const fw = execFileSync(bin, ["--ju06-presets"]).toString().trim().split("\n").map((l) => l.split("\t"));
  ok(fw.length === jp.length && fw.every(([hex, name, mac, chor], k) => hex === Buffer.from(jp[k].blob).toString("hex") &&
     name === jp[k].name && mac === jp[k].macros.join(" ") && Number(chor) === (k ? jp[k].chorus + 1 : 0)),
     `firmware: JU-06's ${fw.length} presets load as their conversions (patch, name, macros, chorus)`);
  const pres = check(files.map((f) => Uint8Array.from(Buffer.from(f.patch.data, "base64"))));
  ok(pres.every((x, i) => { const r = Uint8Array.from(Buffer.from(files[i].record, "base64")); return x === "ok " + Array.from(r.subarray(16 + r[3] - 8, 16 + r[3]), (v) => v - 64).join(" "); }),
     "firmware: factory bank A's 64 patches taken, their macros = their records'");
  const rest = ["ju-06-factory-b.json", "ju-06-future-classic.json", "ju-06-lixor.json"].flatMap((f) => packFiles[f]);
  const rres = check(rest.map((f) => Uint8Array.from(Buffer.from(f.patch.data, "base64"))));
  ok(rres.every((x, i) => { const r = Uint8Array.from(Buffer.from(rest[i].record, "base64")); return x === "ok " + Array.from(r.subarray(16 + r[3] - 8, 16 + r[3]), (v) => v - 64).join(" "); }),
     "firmware: factory bank B's, Future Classic's and Lixor's 192 patches taken, their macros = their records'");
} else console.log("(build/host/sound_templates missing: the firmware checks are skipped)");

console.log(fails ? `JUNO TESTS FAILED (${fails})` : "juno tests passed");
process.exit(fails ? 1 : 0);
