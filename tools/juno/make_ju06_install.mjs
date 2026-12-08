#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// What the installers place after an install on a ChoralRoot with JU-06 (docs/VA.md "JU-06"; web/index_pkg.html
// placeJu06, tools/fm1_install.py run_ju06_pack): web/packs/ju-06-install.json, {packs: the packs placed, in order,
// replaces: the slot digests (fm1sounds.js slotDigest) of the sounds they may take the place of when no slot is free}.
//
//   node tools/juno/make_ju06_install.mjs PACK... --replaces REV:PATH...
//   node tools/juno/make_ju06_install.mjs ju-06-factory-a.json ju-06-factory-b.json \
//       --replaces f45bbd3:web/packs/ju-06.json f03b84d:web/packs/ju-06.json 9a70905:web/packs/ju-06.json
//
// The replaced: the Future Classic sounds the installer (and the manager's Place all) placed until 2026-12-08, every
// version of that pack (0.46-ju06.1, .2, .3: git REV:PATH, read with git show), each as importSound writes it into an
// empty slot of a firmware with JU-06. A sound the user edited, renamed or saved over has another digest: it stays.
import { execFileSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { importSound, slotDigest, POOL_IDS } from "../../web/fm1sounds.js";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const args = process.argv.slice(2), cut = args.indexOf("--replaces");
const packs = cut < 0 ? args : args.slice(0, cut), revs = cut < 0 ? [] : args.slice(cut + 1);
if (!packs.length || packs.some((f) => !/^[a-z0-9-]+\.json$/.test(f)) || revs.some((r) => !/^[0-9a-f]{7,40}:[\w./-]+$/.test(r))) {
  console.error("usage: node tools/juno/make_ju06_install.mjs PACK... --replaces REV:PATH...");
  process.exit(2);
}
for (const f of packs) JSON.parse(readFileSync(join(ROOT, "web", "packs", f), "utf8"));   // (each pack there)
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
const out = { format: "choralroot-ju06-install", version: 1, packs,
  replaces: { what: "the Future Classic sounds placed until 2026-12-08 (packs/ju-06.json, 0.46-ju06.1 .. .3), untouched", from: revs,
    digests: [...digests].sort() } };
writeFileSync(join(ROOT, "web", "packs", "ju-06-install.json"), JSON.stringify(out, null, 1) + "\n");
console.log(`ju06 install: ${packs.join(", ")}; ${digests.size} replaceable sounds from ${revs.length} versions`);
