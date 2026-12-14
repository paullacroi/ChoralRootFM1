#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// What tools/fm1_install.py run_ju06_pack does after an install on a ChoralRoot with JU-06 (docs/VA.md "JU-06"; the
// web installer's placeJu06 did the same until 2026-12-14): web/packs/ju-06-install.json, {packs: the packs placed, in order,
// replaces: the slot digests (fm1sounds.js slotDigest) of the sounds they may take the place of when no slot is free,
// remove: the slot digests of the sounds removed instead on a firmware that has them as JU-06's factory presets}.
//
//   node tools/juno/make_ju06_install.mjs PACK... --replaces REV:PATH... --remove PACK...
//   node tools/juno/make_ju06_install.mjs ju-06-factory-a.json ju-06-factory-b.json \
//       --replaces f45bbd3:web/packs/ju-06.json f03b84d:web/packs/ju-06.json 9a70905:web/packs/ju-06.json \
//       --remove ju-06-factory-a.json ju-06-factory-b.json
//
// The replaced: the Future Classic sounds the installer (and the manager's Place all) placed until 2026-12-08, every
// version of that pack (0.46-ju06.1, .2, .3: git REV:PATH, read with git show), each as importSound writes it into an
// empty slot of a firmware with JU-06. A sound the user edited, renamed or saved over has another digest: it stays.
// The removed (2026-12-08): from ChoralRoot 0.46-ju06.4 the Juno-106's factory sounds are JU-06's factory presets
// (firmware/src/ju06_presets.h; fm1sounds.js ju06PresetsOf), so the copies of them the installers placed (the packs of
// --remove, as importSound writes them) go, but for the 11 the firmware leaves out (make_ju06_presets.mjs LEFT_OUT:
// drums, percussion, effects), which stay user sounds.
import { execFileSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { importSound, slotDigest, POOL_IDS } from "../../web/fm1sounds.js";
import { LEFT_OUT } from "./make_ju06_presets.mjs";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const args = process.argv.slice(2), cut = args.indexOf("--replaces"), rm = args.indexOf("--remove");
const end = (i) => [cut, rm, args.length].filter((x) => x > i).sort((a, b) => a - b)[0];
const packs = args.slice(0, [cut, rm, args.length].filter((x) => x >= 0).sort((a, b) => a - b)[0]);
const revs = cut < 0 ? [] : args.slice(cut + 1, end(cut)), gone = rm < 0 ? [] : args.slice(rm + 1, end(rm));
if (!packs.length || [...packs, ...gone].some((f) => !/^[a-z0-9-]+\.json$/.test(f)) ||
    revs.some((r) => !/^[0-9a-f]{7,40}:[\w./-]+$/.test(r))) {
  console.error("usage: node tools/juno/make_ju06_install.mjs PACK... --replaces REV:PATH... --remove PACK...");
  process.exit(2);
}
const readPack = (f) => JSON.parse(readFileSync(join(ROOT, "web", "packs", f), "utf8"));
for (const f of packs) readPack(f);   // (each pack there)
const empty = () => Object.fromEntries(POOL_IDS.map((id) => [id, new Uint8Array(0)]));
const digests = new Set();
for (const rev of revs) {
  const pack = JSON.parse(execFileSync("git", ["show", rev], { cwd: ROOT, maxBuffer: 1 << 26 }).toString());
  for (const s of pack.sounds) {
    if (s.engine !== 17) throw new Error(`${rev}: ${s.name} is not a JU-06 sound`);
    const r = importSound(empty(), 1, s, { quadV6: true, ju06: true });
    digests.add(slotDigest(r.objs, 1));
  }
}
const removed = new Set();
let kept = 0;
for (const f of gone)
  for (const s of readPack(f).sounds) {
    const code = String(s.juno && s.juno.name || s.name).slice(0, 3);
    if (s.engine !== 17 || !/^[AB][1-8][1-8]$/.test(code)) throw new Error(`${f}: ${s.name} is not a Juno-106 factory sound`);
    if (LEFT_OUT.includes(code)) { kept++; continue; }
    removed.add(slotDigest(importSound(empty(), 1, s, { quadV6: true, ju06: true }).objs, 1));
  }
if (gone.length && removed.size + kept !== 128) throw new Error(`--remove: ${removed.size} + ${kept} sounds, not the 128 of banks A and B`);
const out = { format: "choralroot-ju06-install", version: 1, packs,
  replaces: { what: "the Future Classic sounds placed until 2026-12-08 (packs/ju-06.json, 0.46-ju06.1 .. .3), untouched", from: revs,
    digests: [...digests].sort() },
  ...(gone.length ? { remove: { what: "the Juno-106 factory sounds JU-06 has as factory presets from 0.46-ju06.4 (all but " +
    `${LEFT_OUT.join(" ")}), as the installers placed them, untouched`, from: gone, digests: [...removed].sort() } } : {}) };
writeFileSync(join(ROOT, "web", "packs", "ju-06-install.json"), JSON.stringify(out, null, 1) + "\n");
console.log(`ju06 install: ${packs.join(", ")}; ${digests.size} replaceable sounds from ${revs.length} versions` +
  (gone.length ? `; ${removed.size} removable (${kept} kept)` : ""));
