#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// JU-06's factory presets (docs/VA.md "JU-06's factory presets"): INIT JU-06 and the Juno-106's factory patches
// A11..B88 in their order, but for the drums, percussion and effects (LEFT_OUT), converted as a JU-06 sound
// (web/fm1juno.js junoToVa, panel), written as firmware/src/ju06_presets.h for eng_va.c (the FM-1's third resource
// region, cr_res.h RES3_JU06: the app slot and the two other regions are full).
//
//   node tools/juno/make_ju06_presets.mjs            writes firmware/src/ju06_presets.h
//   node tools/juno/make_ju06_presets.mjs --check    exits 1 unless the file is what it would write (web/test_juno.mjs)
//
// The patches: the Juno data the device manager's packs keep (web/packs/ju-06-factory-a.json, -b.json: each sound's
// `juno`, from FM-106's Librarian.html FACTORY_PRESETS, tools/juno/make_juno_pack.mjs). The names: Roland's, as
// synthmania lists them (tools/juno/ju06_factory_names.json), by the rule of the other engines' factory presets
// (tools/gen_prophet_factory.py names): upper case; over 12 characters, SHORT's (written by hand); a name Roland gave
// two patches, SHORT_AT's for the second (" 2"); all different, printable, no '"' or '\'.
//
// The format (a quarter smaller than the VA's pairs, eng_va.c VAP_*): a preset_t each (its name in JU06_NAMES), the
// patch of INIT JU-06 (JUP_INIT: pairs on the init patch), then per preset a mask of JU06_MASK bytes over the
// JU06_COLS values that some preset sets, and the values of the set ones (eng_va.c ju06_preset_patch). A preset's
// macros (e) are its patch's (va_track_loaded loads a preset's patch when the part's macros are its), its envelope
// (env) ENV 1's, its sends (fx) the chorus alone (the Juno's chorus: the part's CHORUS send, cr_ui.c cu_load). The
// macros' and ENV 1's values are not columns: the reader takes them from the preset_t (since 0.46-ju06.5: 9 columns,
// 650 B fewer, for QUAD's lists in the region).
// Deterministic.
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { junoToVa, junoVaValues, junoVaInit, JUNO_INIT } from "../../web/fm1juno.js";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const OUT = join(ROOT, "firmware", "src", "ju06_presets.h");
// the drums, percussion and effects: user sounds still (the device manager's factory packs), not presets
export const LEFT_OUT = ["A32", "A64", "A65", "A66", "A67", "A81", "A83", "A84", "A86", "B32", "B63"];
// Roland's names (upper case) over 12 characters
const SHORT = {
  "MOVING STRINGS": "MOVING STRGS", "BRASS & STRINGS": "BRASS+STRGS", "ELECT. PIANO I": "E. PIANO I",
  "ELECT. PIANO II": "E. PIANO II", "BASS CLARINET": "BASS CLARNET", "BRASS ENSEMBLE": "BRASS ENSMBL",
  "SYNTH BASS II": "SYN BASS II", "FRONTIER ORGAN": "FRONTIER ORG", "DARK SYNTH PIANO": "DARK SYN PNO",
  "RESONANCE FUNK": "RES FUNK", "HARPSICHORD I": "HARPSICHRD I", "ORCHESTRAL PAD": "ORCHSTRL PAD",
  "RESONANT RISE": "RES RISE", "HARPSICHORD 2": "HARPSICHRD 2", "DARK ENSEMBLE": "DARK ENSMBL",
  "NOISE SWEEP 2": "NOISE SWP 2", "PHASE ENSEMBLE": "PHASE ENSMBL", "CHORUSED BELL": "CHORUSD BELL",
  "AUTO RELEASE NOISE SWEEP": "AUTO REL SWP", "CHORUS BELL 2": "CHORS BELL 2", "E. PIANO WITH TREMOLO": "E. PIANO TRM",
  "VIOLIN (HIGH)": "VIOLIN HIGH", "LOW DARK STRINGS": "LOW DK STRGS", "PICCOLO TRUMPET": "PICCOLO TRPT",
  "FORBIDDEN PLANET": "FORBIDDEN PL",
};
// .. and by patch where Roland named two patches alike (the second: " 2", as PROPHET's "HIGH STRGS 2")
const SHORT_AT = { B14: "ORGAN I 2", B31: "BRASS 2", B55: "BRASS ENS 2", B84: "HIGH STRGS 2", B85: "ROCKET MEN 2" };
const MACRO = [27, 28, 31, 29, 97, 98, 32, 36];             // eng_va.c VA_MACRO: CUT RES FENV DRIVE MIX DTN ATK REL
const ENV1 = [32, 34, 35, 36];                               // ENV 1's ATK DEC SUS REL (preset_t.env)
const OWN = new Set([...MACRO, ...ENV1]);                    // the values a preset_t carries: never columns nor pairs
const PLACE = (k) => `${"AB"[k >> 6]}${1 + ((k >> 3) & 7)}${1 + (k & 7)}`;   // pack index 0..127 -> A11..B88

// the presets: [{place, name, values (108), macros, env, chorus}], INIT JU-06 first
export function ju06Presets() {
  const roland = JSON.parse(readFileSync(join(ROOT, "tools", "juno", "ju06_factory_names.json"), "utf8")).names;
  const sounds = ["a", "b"].flatMap((b) => JSON.parse(readFileSync(join(ROOT, "web", "packs", `ju-06-factory-${b}.json`), "utf8")).sounds);
  if (sounds.length !== 128 || sounds.some((s, k) => !s.juno || !s.juno.name.startsWith(PLACE(k) + " ")))
    throw new Error("web/packs/ju-06-factory-a.json, -b.json: not the 128 patches A11..B88 in order");
  const one = (place, juno, name) => {
    const c = junoToVa({ ...juno, sliders: Uint8Array.from(juno.sliders) }, { panel: true }), values = junoVaValues(c.blob);
    const macros = MACRO.map((i) => values[i]);
    if (macros.join() !== c.macros.join()) throw new Error(`${place}: the blob's macros ${macros} are not the conversion's ${c.macros}`);
    return { place, name, values, blob: c.blob, macros, env: ENV1.map((i) => values[i]), chorus: c.chorus };
  };
  const out = [one("INIT", { ...JUNO_INIT, sliders: JUNO_INIT.sliders }, "INIT JU-06")], used = new Set();
  sounds.forEach((s, k) => {
    const place = PLACE(k);
    if (LEFT_OUT.includes(place)) return;
    const full = String(roland[place] || "").toUpperCase();
    if (SHORT[full] && !SHORT_AT[place]) used.add(full);
    out.push(one(place, s.juno, SHORT_AT[place] || SHORT[full] || full));
  });
  for (const p of out)
    if (!p.name || p.name.length > 12 || [...p.name].some((c) => c < " " || c > "~" || c === '"' || c === "\\"))
      throw new Error(`${p.place}: no preset name of 1..12 characters (${JSON.stringify(p.name)})`);
  const dup = out.map((p) => p.name).filter((n, k, a) => a.indexOf(n) !== k);
  if (dup.length) throw new Error("two presets share a name: " + dup.join(", "));
  const unused = Object.keys(SHORT).filter((n) => !used.has(n));
  if (unused.length) throw new Error("SHORT names no patch: " + unused.join(", "));
  if (out.length !== 1 + 128 - LEFT_OUT.length) throw new Error(`${out.length - 1} patches, not ${128 - LEFT_OUT.length}`);
  return out;
}

// the C header and its sizes
export function ju06Header(list = ju06Presets()) {
  const init = junoVaInit(), base = list[0].values;
  const cols = base.map((_, i) => i).filter((i) => !OWN.has(i) && list.some((p) => p.values[i] !== base[i]));
  const nmask = (cols.length + 7) >> 3, u8 = (v) => v & 0xFF;
  const pairs = base.flatMap((v, i) => (v !== init[i] && !OWN.has(i) ? [i, u8(v)] : []));
  for (const p of list)                        // the reader writes them back as int8_t, va_clampv'd: they must fit
    for (const i of OWN)
      if (p.values[i] < -128 || p.values[i] > 127) throw new Error(`${p.place}: value ${i} ${p.values[i]} is not an int8_t`);
  const rows = list.map((p) => {
    const mask = new Array(nmask).fill(0), vals = [];
    if (p !== list[0])
      cols.forEach((i, c) => { if (p.values[i] !== base[i]) { mask[c >> 3] |= 1 << (c & 7); vals.push(u8(p.values[i])); } });
    return { bytes: [...mask, ...vals], note: p === list[0] ? p.name : `${p.place} ${p.name}` };
  });
  const ndata = rows.reduce((n, r) => n + r.bytes.length, 0);
  let off = 0;
  const offs = list.map((p) => { const o = off; off += p.name.length + 1; return o; });
  const sizes = { init: pairs.length + 1, cols: cols.length, data: ndata, names: off, presets: 24 * list.length };
  sizes.total = Object.values(sizes).reduce((a, b) => a + b, 0);
  const wrap = (nums, pre) => {
    const L = [];
    for (let i = 0; i < nums.length; i += 16) L.push(pre + nums.slice(i, i + 16).join(", ") + ",");
    return L;
  };
  const L = [
    "/* SPDX-License-Identifier: GPL-3.0-only",
    " * Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca) */",
    "/* JU-06's factory presets: written by tools/juno/make_ju06_presets.mjs (do not edit), from the Juno-106's factory",
    " * patches (Roland's; web/packs/ju-06-factory-a.json, -b.json) and their names (tools/juno/ju06_factory_names.json):",
    ` * INIT JU-06 and ${list.length - 1} patches, A11..B88 but for ${LEFT_OUT.join(" ")}. ${sizes.total} bytes, in the FM-1's third`,
    " * resource region (cr_res.h RES3_JU06): the presets, their names, INIT JU-06's patch, the columns, the masks and",
    " * values (eng_va.c ju06_preset_patch: the macros' and ENV 1's values from the preset_t). Included by eng_va.c alone */",
    "#pragma once",
    `#define JU06_NPRESETS ${list.length}u`,
    `#define JU06_NCOL ${cols.length}u           /* the patch values some preset sets */`,
    `#define JU06_MASK ${nmask}u            /* a preset's mask: bit c & 7 of byte c >> 3, column c set */`,
    "/* INIT JU-06: the init patch (eng_va.c va_init_patch) with these (index, value) pairs, 0xFF ends, then its macros",
    " * and ENV 1 (JU06_PRESETS[0]) */",
    "static const uint8_t JUP_INIT[] RES3_JU06 = {",
    ...wrap(pairs, "    "), "    0xFF};",
    "/* the columns: the patch values (eng_va.c VA_NP) that some preset sets, the others stay INIT JU-06's (the macros'",
    " * and ENV 1's: the preset's preset_t) */",
    "static const uint8_t JU06_COLS[JU06_NCOL] RES3_JU06 = {",
    ...wrap(cols, "    "), "};",
    "/* per preset (INIT JU-06 first, its mask 0): its mask, then the set columns' values in turn (int8_t) */",
    `static const uint8_t JU06_PDATA[${ndata}] RES3_JU06 = {`,
    ...rows.flatMap((r) => [`    /* ${r.note} */`, ...wrap(r.bytes, "    ")]), "};",
    "/* the names, one after another (preset_t.name points into it) */",
    "static const char JU06_NAMES[] RES3_JU06 =",
    ...list.map((p, k) => `    "${p.name}\\0"${k === list.length - 1 ? ";" : ""}`),
    "/* {name, the macros (CUT RES FENV DRIVE MIX DTN ATK REL: the patch's), ENV 1 (ATK DEC SUS REL), fenv, mono, the",
    " * sends (the chorus alone: CHORUS + 1; INIT JU-06 none), pattern} */",
    `static const preset_t JU06_PRESETS[JU06_NPRESETS] RES3_JU06 = {`,
    ...list.map((p, k) => `    {JU06_NAMES + ${offs[k]}, {${p.macros.join(", ")}}, {${p.env.join(", ")}}, 0, 0, {0, ${k ? p.chorus + 1 : 0}, 0, 0}, 0},   /* ${p.place} */`),
    "};",
  ];
  return { text: L.join("\n") + "\n", sizes, cols };
}

if (process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1]) {
  const { text, sizes, cols } = ju06Header();
  const was = (() => { try { return readFileSync(OUT, "utf8"); } catch { return ""; } })();
  if (process.argv.includes("--check")) {
    if (was !== text) { console.error("firmware/src/ju06_presets.h is not tools/juno/make_ju06_presets.mjs's: run it"); process.exit(1); }
    console.log("ju06_presets.h: up to date");
  } else {
    writeFileSync(OUT, text);
    console.log(`ju06_presets.h: ${JSON.stringify(sizes)} (${cols.length} columns)`);
  }
}
