#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// A Juno-106 .syx as a device manager pack (docs/DEVICE-MANAGER.md "Packs", docs/SOUNDS.md "Juno-106 .syx import"):
// every patch converted to a JU-06 sound (engine 17, the VA's voice: placed as a VA sound on a firmware without JU-06)
// by web/fm1juno.js, as the manager's Add files does, written as a choralroot-pack
// and listed in web/packs/index.json (replacing an entry of the same file).
//
//   node tools/juno/make_juno_pack.mjs SYX FILE NAME AUTHOR LICENCE
//   node tools/juno/make_juno_pack.mjs ~/fm-106/presets/Future_Classic_Bank.syx ju-06.json \
//       "JU-06: Future Classic bank" "Future_Classic_Bank.syx from PatttF's FM-106 (presets/), converted" "GPL-3.0-only"
//
// FILE is written in web/packs/. The sounds carry their Juno patch and their notes (the sound file's `juno`), so a pack
// can be made again from itself and the manager lists what each sound approximates. Deterministic: no dates.
import { readFileSync, writeFileSync } from "node:fs";
import { basename, dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { parseJunoSyx, soundFromJuno } from "../../web/fm1juno.js";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const [src, file, name, author, licence] = process.argv.slice(2);
if (!src || !file || !name || !author || !licence || !/^[a-z0-9-]+\.json$/.test(file) || file.startsWith("factory-")) {
  console.error("usage: node tools/juno/make_juno_pack.mjs SYX FILE NAME AUTHOR LICENCE (FILE: a-z0-9-.json, not factory-*)");
  process.exit(2);
}
const b64 = (u8) => Buffer.from(u8).toString("base64");
const parsed = parseJunoSyx(new Uint8Array(readFileSync(src)));
const sounds = parsed.patches.map((_, k) => {
  const s = soundFromJuno(parsed, k + 1), notes = [...(k ? [] : parsed.notes), ...s.notes];
  return { format: "choralroot-sound", version: 1, firmware: null, created: null, slot: null, name: s.name, engine: s.engine,
    engineName: s.engineName, binding: null, record: b64(s.record), patch: { kind: s.kind, data: b64(s.patch) },
    juno: { ...s.juno, notes } };
});
const engine = sounds.length ? sounds[0].engine : 17;   // (JU-06, engine 17: soundFromJuno's)
const pack = { format: "choralroot-pack", version: 1, name, author, licence, engine, source: basename(src), sounds };
const dir = join(ROOT, "web", "packs");
writeFileSync(join(dir, file), JSON.stringify(pack, null, 1).replace(/^ +/gm, "") + "\n");   // (as make_packs.py's indent=0)
const indexPath = join(dir, "index.json"), index = JSON.parse(readFileSync(indexPath, "utf8"));
const entry = { file, name, engine, count: sounds.length, patches: sounds.length };
const at = index.packs.findIndex((p) => p.file === file);
if (at >= 0) index.packs[at] = entry; else index.packs.push(entry);
writeFileSync(indexPath, JSON.stringify(index, null, 1) + "\n");
console.log(`juno pack: web/packs/${file}: ${sounds.length} JU-06 sounds from ${basename(src)} (${sounds.filter((s) => s.juno.notes.length).length} with notes)`);
