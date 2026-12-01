#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// A Juno-106 .syx (converted by web/fm1juno.js) or a pack of VA sounds as "name|blob hex" lines, for
// tests/va_levels.c's "va LIST" (the imported sounds' loudness beside the VA's factory presets):
//   node tools/juno/juno_list.mjs FILE.syx|PACK.json > LIST && build/host/va_levels va LIST
import { readFileSync } from "node:fs";
import { parseJunoSyx, soundFromJuno } from "../../web/fm1juno.js";

const src = process.argv[2];
if (!src) { console.error("usage: node tools/juno/juno_list.mjs FILE.syx|PACK.json"); process.exit(2); }
const hex = (u8) => Buffer.from(u8).toString("hex");
if (/\.json$/i.test(src)) {
  for (const s of JSON.parse(readFileSync(src, "utf8")).sounds)
    if (s.patch && s.patch.kind === "va") console.log(`${s.name}|${hex(Buffer.from(s.patch.data, "base64"))}`);
} else {
  const parsed = parseJunoSyx(new Uint8Array(readFileSync(src)));
  parsed.patches.forEach((_, k) => { const s = soundFromJuno(parsed, k + 1); console.log(`${s.name}|${hex(s.patch)}`); });
}
