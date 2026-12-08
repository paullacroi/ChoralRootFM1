#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// Juno-106 patches as a device manager pack (docs/DEVICE-MANAGER.md "Packs", docs/SOUNDS.md "Juno-106 .syx import"):
// every patch converted to a JU-06 sound (engine 17, the VA's voice: placed as a VA sound on a firmware without JU-06)
// by web/fm1juno.js, as the manager's Add files does, written as a choralroot-pack
// and listed in web/packs/index.json (replacing an entry of the same file).
//
//   node tools/juno/make_juno_pack.mjs SRC FILE NAME AUTHOR LICENCE
//
// SRC: a Juno-106 .syx (parseJunoSyx), FM-106's JSON patch list (presets/Lixor_Bank.json: parseJunoJson), or FM-106's
// Librarian.html followed by #A or #B: the Juno-106's factory bank A or B (its FACTORY_PRESETS, A11..A88 then
// B11..B88). The JU-06 packs (from https://github.com/PatttF/fm-106, at a17aeb5; FM=that checkout):
//   node tools/juno/make_juno_pack.mjs $FM/Librarian.html#A ju-06-factory-a.json "JU-06: Juno-106 factory bank A" \
//       "Roland's Juno-106 factory patches A11..A88, from FM-106's Librarian.html, converted" "Roland's factory patches"
//   node tools/juno/make_juno_pack.mjs $FM/Librarian.html#B ju-06-factory-b.json "JU-06: Juno-106 factory bank B" \
//       "Roland's Juno-106 factory patches B11..B88, from FM-106's Librarian.html, converted" "Roland's factory patches"
//   node tools/juno/make_juno_pack.mjs $FM/presets/Future_Classic_Bank.syx ju-06-future-classic.json \
//       "JU-06: Future Classic bank" "Future_Classic_Bank.syx from PatttF's FM-106 (presets/), converted" \
//       "GPL-3.0-only (as FM-106 ships it)"
//   node tools/juno/make_juno_pack.mjs $FM/presets/Lixor_Bank.json ju-06-lixor.json "JU-06: Lixor bank" \
//       "Lixor_Bank.json from PatttF's FM-106 (presets/), converted" "GPL-3.0-only (as FM-106 ships it)"
// (Lixor's .json rather than its .syx: the same patches with their whole names, the .syx cuts them at 15 characters.)
//
// FILE is written in web/packs/. The sounds carry their Juno patch and their notes (the sound file's `juno`), so a pack
// can be made again from itself and the manager lists what each sound approximates. Deterministic: no dates.
import { readFileSync, writeFileSync } from "node:fs";
import { basename, dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { parseJunoSyx, parseJunoJson, soundFromJuno } from "../../web/fm1juno.js";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const [src, file, name, author, licence] = process.argv.slice(2);
if (!src || !file || !name || !author || !licence || !/^[a-z0-9-]+\.json$/.test(file) || file.startsWith("factory-")) {
  console.error("usage: node tools/juno/make_juno_pack.mjs SRC FILE NAME AUTHOR LICENCE (SRC: .syx, .json, Librarian.html#A|#B; FILE: a-z0-9-.json, not factory-*)");
  process.exit(2);
}
// FM-106's Librarian.html: its one line `const FACTORY_PRESETS = [...];` (128 patches, A11..B88), bank A or B of it
function librarianBank(path, bank) {
  const line = readFileSync(path, "utf8").split("\n").find((l) => l.startsWith("const FACTORY_PRESETS = "));
  if (!line) throw new Error(`${path}: no FACTORY_PRESETS line`);
  const all = JSON.parse(line.slice("const FACTORY_PRESETS = ".length).replace(/;\s*$/, ""));
  const list = all.filter((p) => String(p.name).startsWith(bank));
  if (all.length !== 128 || list.length !== 64 || list.some((p, k) => !p.name.startsWith(`${bank}${1 + (k >> 3)}${1 + (k & 7)} `)))
    throw new Error(`${path}: FACTORY_PRESETS is not the 128 patches A11..B88 in order`);
  return list;
}
const [path, bank] = src.split("#");
const parsed = bank ? parseJunoJson(librarianBank(path, bank)) :
  /\.json$/i.test(path) ? parseJunoJson(readFileSync(path, "utf8")) : parseJunoSyx(new Uint8Array(readFileSync(path)));
const b64 = (u8) => Buffer.from(u8).toString("base64");
const sounds = parsed.patches.map((_, k) => {
  const s = soundFromJuno(parsed, k + 1), notes = [...(k ? [] : parsed.notes), ...s.notes];
  return { format: "choralroot-sound", version: 1, firmware: null, created: null, slot: null, name: s.name, engine: s.engine,
    engineName: s.engineName, binding: null, record: b64(s.record), patch: { kind: s.kind, data: b64(s.patch) },
    juno: { ...s.juno, notes } };
});
const engine = sounds.length ? sounds[0].engine : 17;   // (JU-06, engine 17: soundFromJuno's)
const source = basename(path) + (bank ? ` (FACTORY_PRESETS, bank ${bank})` : "");
const pack = { format: "choralroot-pack", version: 1, name, author, licence, engine, source, sounds };
const dir = join(ROOT, "web", "packs");
writeFileSync(join(dir, file), JSON.stringify(pack, null, 1).replace(/^ +/gm, "") + "\n");   // (as make_packs.py's indent=0)
const indexPath = join(dir, "index.json"), index = JSON.parse(readFileSync(indexPath, "utf8"));
const entry = { file, name, engine, count: sounds.length, patches: sounds.length };
const at = index.packs.findIndex((p) => p.file === file);
if (at >= 0) index.packs[at] = entry; else index.packs.push(entry);
writeFileSync(indexPath, JSON.stringify(index, null, 1) + "\n");
console.log(`juno pack: web/packs/${file}: ${sounds.length} JU-06 sounds from ${source} (${sounds.filter((s) => s.juno.notes.length).length} with notes)`);
