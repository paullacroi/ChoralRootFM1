// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// fm1backup.js against simulated devices: 7-bit packing, CRC, manifest checks, a full capture,
// validation before the first write, restore order (live music last) and abort on a failed chunk;
// ChoralRoot's objects (9 the VA patches, 40..49 the loops), a ChoralRoot round trip, busy retries, RESTART,
// and the archives across firmwares (Felucca -> ChoralRoot, ChoralRoot -> Felucca: the settings record cut back);
// the progressions (24, issue 64): captured, restored where the firmware lists 24, reported skipped where it does not;
// the step sequencer's patterns (64..71): their records read, and archives across the looper and the sequencer.
import { BACKUP_IDS, CR_BACKUP_IDS, CR_SEQ_BACKUP_IDS, CR_PAT_IDS, patternHeader, patternParts, patternObject, patternRecord, PAT_SPEEDS, BACKUP_CMD, unitIdOf, bkU32, bkR32, bkPack, bkUnpack, bkCrc, bkManifest, readBackup, captureBackup,
  restoreBackup, deviceInfo, restartDevice, backupFileName, backupFamily, objectName } from "./fm1backup.js";
import { progSimFactory, progDecode } from "./fm1prog.js";

let fails = 0;
const ok = (c, what) => { console.log(`${what.padEnd(72)} ${c ? "ok" : "FAIL"}`); if (!c) fails++; };
const throws = (f) => { try { f(); return false; } catch { return true; } };
const athrows = async (f) => { try { await f(); return false; } catch { return true; } };

const rnd = (n, seed) => Uint8Array.from({ length: n }, (_, i) => (i * 131 + seed * 17 + (i >> 3)) & 255);
ok(bkR32(bkU32(0xdeadbeef)) === 0xdeadbeef && bkCrc(new TextEncoder().encode("123456789")) === 0xcbf43926, "backup: numbers and CRC-32");
const b = rnd(1000, 1);
ok(bkUnpack(bkPack(b), b.length).every((v, i) => v === b[i]), "backup: 7-bit pack / unpack round trip");
ok(throws(() => bkUnpack([...bkPack(b.subarray(0, 14)), 0], 14)), "backup: trailing bytes refused");

/* a device: objects by id, sample slots, the order of writes */
function device(objs, opt = {}) {
  const ids = opt.ids || BACKUP_IDS;
  const d = { objs: new Map(objs), log: [], staged: null, busy: opt.busy || 0, restarts: 0 };
  d.request = async ([cmd, a]) => {
    if (cmd === BACKUP_CMD.INFO) return [...new TextEncoder().encode(opt.version || "FELUCCA 1.0"), 0, 0, 0, 0, 0, 0, 0, 0, 0x42, 1, 3];
    if (cmd === BACKUP_CMD.RESTART && opt.version?.startsWith("ChoralRoot")) { d.restarts++; return [0]; }
    if (cmd === BACKUP_CMD.LIST) {
      const out = [1, 0, ids.length];
      for (const id of ids) { const v = d.objs.get(id) || new Uint8Array(0); out.push(id, ...bkU32(v.length), ...bkU32(v.length ? bkCrc(v) : 0)); }
      return out;
    }
    if (cmd === BACKUP_CMD.GET) {
      const id = a[0], off = bkR32(a, 1), n = a[6] | a[7] << 7, v = d.objs.get(id);
      if (opt.changeOnGet === id && off === 0) v[0] ^= 1;
      return [id, 0, ...bkU32(off), n & 127, n >> 7, ...bkPack(v.subarray(off, off + n))];
    }
    if (cmd === BACKUP_CMD.PUT) {
      const [op, id] = a;
      if (op === 0) {
        if (!ids.includes(id) || id >= 32 && id <= 34 || (opt.sizes?.[id] !== undefined && bkR32(a, 2) !== opt.sizes[id])) return [op, id, 1];
        if (d.busy) { d.busy--; d.log.push(`busy ${id}`); return [op, id, 3]; }
        d.staged = { id, size: bkR32(a, 2), crc: bkR32(a, 7), bytes: [] }; return [op, id, 0];
      }
      if (op === 1) {
        if (opt.failChunk === id) return [op, id, 2];
        const off = bkR32(a, 2), p = a.slice(7), n = Math.min(256, d.staged.size - off);
        d.staged.bytes.push(...bkUnpack(p, n)); return [op, id, 0];
      }
      if (op === 2) { const s = Uint8Array.from(d.staged.bytes); const rc = bkCrc(s) === d.staged.crc ? 0 : 2; if (!rc) { d.objs.set(id, s); d.log.push(id); } return [op, id, rc]; }
      if (op === 3) { d.log.push(`abort ${id}`); return [op, id, 0]; }
    }
    if (cmd === 11 || cmd === 12 || cmd === 13 || cmd === 14) { if (cmd === 13 || cmd === 14) d.log.push(32 + a[0]); return [a[0], 0]; }
    throw new Error(`unexpected ${cmd}`);
  };
  return d;
}
const objs = [[0, rnd(3388, 2)], [1, rnd(1200, 3)], [2, rnd(3388, 4)], [6, rnd(3080, 5)]];
const dev = device(objs);
const file = await captureBackup(dev.request, "TEST");
ok(file.objects.length === BACKUP_IDS.length && file.objects[0].size === 3388 && file.objects[3].size === 0, "backup: capture lists every object, empty ones as 0");
ok(readBackup(JSON.stringify(file)).objects[2].bytes.every((v, i) => v === objs[2][1][i]), "backup: capture -> file -> bytes round trip");
ok(await athrows(() => captureBackup(device(objs.map(([i, v]) => [i, v.slice()]), { changeOnGet: 2 }).request, "TEST")), "backup: a device that changes during capture fails the capture");

const bad = JSON.parse(JSON.stringify(file)); bad.objects[2].crc ^= 1;
ok(throws(() => readBackup(bad)), "backup: a damaged file is refused");
const noRun = JSON.parse(JSON.stringify(file)); noRun.objects[0] = { ...noRun.objects[0], size: 0, crc: 0, data: "" };
noRun.firmware = "FELUCCA 1.0";
ok(throws(() => readBackup(noRun)), "backup: a file without the current music is refused");
ok(throws(() => bkManifest([1, 0, 3])), "backup: a short manifest is refused");

const target = device([]);
const damaged = JSON.parse(JSON.stringify(file)); damaged.objects[6].crc ^= 1;
ok(await athrows(() => restoreBackup(target.request, damaged)) && target.log.length === 0, "backup: restore validates every byte before the first write");
await restoreBackup(target.request, file);
const order = target.log.filter((x) => typeof x === "number");
ok(order.at(-1) === 0 && order.at(-2) === 1 && order.indexOf(2) < order.indexOf(1), "backup: restore order: projects, banks, samples, settings, live music last");
ok([0, 1, 2, 6].every((id) => target.objs.get(id).every((v, i) => v === objs.find((o) => o[0] === id)[1][i])), "backup: restored objects equal the source");
{   /* the FM6 patch bank (id 8) and the archives of firmware before it (11 objects, no id 8) */
  ok(BACKUP_IDS.includes(8) && file.objects.some((o) => o.id === 8), "backup: the FM6 bank (id 8) is part of the archive");
  const old = JSON.parse(JSON.stringify(file)); old.objects = old.objects.filter((o) => o.id !== 8);
  ok(readBackup(old).objects.length === 11, "backup: an archive of the 11 objects before FM6 still reads");
  const odd = JSON.parse(JSON.stringify(file)); odd.objects = odd.objects.filter((o) => o.id !== 33); odd.firmware = "FELUCCA 1.0";
  ok(throws(() => readBackup(odd)), "backup: a Felucca archive missing another object is refused");
  const dup = JSON.parse(JSON.stringify(file)); dup.objects[3] = { ...dup.objects[2] };
  ok(throws(() => readBackup(dup)), "backup: an archive with an object twice is refused");
}
const failing = device([], { failChunk: 2 });
ok(await athrows(() => restoreBackup(failing.request, file)) && failing.log.includes("abort 2") && !failing.log.includes(0), "backup: a refused chunk aborts that object and stops before the live music");

/* ------------------------------------------------------------------ ChoralRoot --- */
// the settings records: Felucca's PER4 (magic "PER4", 572 bytes here) and ChoralRoot's PER5 (+ its 192-byte block)
const per = (size, magic, seed) => { const b = rnd(size, seed); new DataView(b.buffer).setUint32(0, magic, true); return b; };
const PER4 = 0x50455234, PER5 = 0x50455235, S4 = 572, S5 = S4 + 192;
const crOpt = { ids: CR_BACKUP_IDS, version: "ChoralRoot 0.1", sizes: { 1: undefined } };
const crObjs = [[1, per(S5, PER5, 7)], [6, rnd(3080, 8)], [8, rnd(3612, 9)], [9, rnd(3536, 10)], [10, rnd(2064, 14)], [11, rnd(2064, 15)],
                [12, rnd(2320, 16)], [13, rnd(2320, 17)], [14, rnd(2332, 18)], [21, rnd(2332, 19)], [22, rnd(2576, 20)],
                [23, Uint8Array.from([1, 2, 0x80, 1, 0x01, 16, 1, 0x02])],   // the favourites (0.22): U01 and P5's program 1
                [24, progSimFactory()],                                         // the progressions (issue 64)
                [40, rnd(46, 11)], [44, rnd(2118, 12)], [49, rnd(3602, 13)]];
{
  const cr = device(crObjs, crOpt);
  const info = await deviceInfo(cr.request);
  ok(info && info.version === "ChoralRoot 0.1" && info.family === "choralroot" && info.unitId === null, "choralroot: INFO -> version, family (no unit ID tag: null)");
  const enc = (t) => [...new TextEncoder().encode(t)];
  const a = [...enc("ChoralRoot 0.22"), 0, 0, 0, 0, 0, 0, 0, 0, 0x42, 1, 3, 0x43, 1, 3, 0x49, 8, ...enc("A1B2C3D4")];
  const felInfoReply = [...enc("FELUCCA v1.0"), 0, 2, 90, 4, 16, 82, ...enc("FM6"), 0, ...enc("VA"), 0, 4, 16, 0x55, 1, 3, 0x4D, 1, 64, 1, 0x42, 1, 3];
  const withTag = await deviceInfo(async () => a), felInfo = await deviceInfo(async () => felInfoReply);
  ok(unitIdOf(a) === "A1B2C3D4" && unitIdOf(a.slice(0, -10)) === null && unitIdOf(a.slice(0, -1)) === null && unitIdOf(felInfoReply) === null &&
     withTag.version === "ChoralRoot 0.22" && withTag.unitId === "A1B2C3D4" && felInfo.version === "FELUCCA v1.0" && felInfo.unitId === null,
     "unitIdOf / deviceInfo: INFO's 49 08 and 8 hex digits after 42 / 43 (3y66); none without it or cut short; Felucca: none, the version as before");
  const crFile = await captureBackup(cr.request, info.version);
  ok(crFile.objects.map((o) => o.id).join() === CR_BACKUP_IDS.join() && crFile.objects.find((o) => o.id === 9).size === 3536 &&
     crFile.objects.find((o) => o.id === 49).size === 3602 && crFile.objects.find((o) => o.id === 41).size === 0 &&
     crFile.objects.find((o) => o.id === 10).size === 2064 && crFile.objects.find((o) => o.id === 11).size === 2064,
     "choralroot: capture lists settings, banks, FM6, VA (9), FM6 patches (10, 11), loops 40..49 (no samples)");
  ok(crFile.objects.find((o) => o.id === 12).size === 2320 && crFile.objects.find((o) => o.id === 14).size === 2332 &&
     crFile.objects.find((o) => o.id === 15).size === 0 && crFile.objects.find((o) => o.id === 21).size === 2332,
     "choralroot: capture lists the CZ-1 tones (12, 13) and the CZ-1 banks (14..21; a bank never saved: none)");
  ok(crFile.objects.find((o) => o.id === 22).size === 2576, "choralroot: capture lists the QUAD patches (22)");
  ok(readBackup(JSON.stringify(crFile)).objects.length === 30, "choralroot: the archive reads back (30 objects)");
  ok(crFile.objects.find((o) => o.id === 24).size === 560 && progDecode(readBackup(crFile).objects.find((o) => o.id === 24).bytes)[0].keys.length === 8,
     "choralroot: capture lists the progressions (24), which decode");
  ok(crFile.objects.find((o) => o.id === 23).size === 8, "choralroot: capture lists the favourites (23, 0.22)");
  ok(objectName(9) === "VA patches" && objectName(10) === "FM6 patches 1-16" && objectName(11) === "FM6 patches 17-32" &&
     objectName(12) === "CZ-1 tones 1-16" && objectName(13) === "CZ-1 tones 17-32" && objectName(14) === "CZ-1 bank A" &&
     objectName(21) === "CZ-1 bank H" && objectName(22) === "FM TONE patches" && objectName(23) === "favorites" && CR_BACKUP_IDS.includes(23) &&
     objectName(24) === "progressions" && CR_BACKUP_IDS.includes(24) && objectName(44) === "loop slot 5" && objectName(33) === "sample slot 2", "choralroot: object names");
  ok(backupFileName(info.version, new Date("2026-10-06T12:00:00Z")) === "choralroot-backup-20261006.json" &&
     backupFileName("FELUCCA 1.0", new Date("2026-10-06T12:00:00Z")) === "felucca-backup-20261006.json", "choralroot: file names");

  // round trip: an erased ChoralRoot restores everything, settings after the rest; busy answers are retried
  const blank = device([], { ...crOpt, busy: 1 });
  let busies = 0;
  const r = await restoreBackup(blank.request, crFile, () => {}, { onBusy: () => busies++ });
  const order = blank.log.filter((x) => typeof x === "number");
  ok(crObjs.every(([id, v]) => blank.objs.get(id) && blank.objs.get(id).every((b, i) => b === v[i])) && !r.skipped.length,
     "choralroot: round trip: every object restored byte for byte, none skipped");
  ok(order.at(-1) === 1 && order.includes(9) && order.includes(10) && order.includes(11) && order.includes(49),
     "choralroot: the settings last, the VA and FM6 patches and loops before");
  ok(busies === 1 && blank.log[0] === "busy 6", "choralroot: a busy answer (a loop plays) is retried after a second");
  await restartDevice(blank.request);
  ok(blank.restarts === 1, "choralroot: RESTART");
  // a backup made on 0.22 restored onto a firmware before it (no object 23 in its list): the favourites stay in the
  // file, reported skipped; nothing is sent for them; the sounds go in
  const cr021 = device([], { ...crOpt, ids: CR_BACKUP_IDS.filter((id) => id !== 23), version: "ChoralRoot 0.21" });
  const ro = await restoreBackup(cr021.request, crFile, () => {});
  ok(ro.skipped.join() === "23" && !cr021.objs.has(23) && !cr021.log.includes(23) && ro.restored.includes(6) && ro.restored.at(-1) === 1,
     "choralroot 0.22 archive -> 0.21: the favourites (23) skipped, never sent; the rest restored");
  // .. onto a firmware without progressions (no 24 in its list): skipped, never sent
  const noProg = device([], { ...crOpt, ids: CR_BACKUP_IDS.filter((id) => id !== 24) });
  const rp = await restoreBackup(noProg.request, crFile, () => {});
  ok(rp.skipped.join() === "24" && !noProg.objs.has(24) && !noProg.log.includes(24) && rp.restored.includes(23) && rp.restored.at(-1) === 1,
     "choralroot archive -> a firmware without progressions: 24 skipped, never sent; the rest restored");
  const stubborn = device([], { ...crOpt, busy: 99 });
  ok(await athrows(() => restoreBackup(stubborn.request, crFile, () => {}, { busyTries: 0 })), "choralroot: still busy after the retries: the restore stops");

  // a Felucca archive on ChoralRoot: its settings, banks and FM6 bank; the music, projects and samples stay in the file
  const fel = await captureBackup(device([[0, rnd(3584, 20)], [1, per(S4, PER4, 21)], [3, rnd(3584, 22)], [6, rnd(3080, 23)], [8, rnd(3472, 24)]]).request, "FELUCCA 1.0");
  const onCr = device([], crOpt);
  const r2 = await restoreBackup(onCr.request, fel);
  ok(r2.restored.join() === "6,7,8,1", "felucca -> choralroot: banks, FM6 bank, then the settings");
  ok(onCr.objs.get(1).length === S4 && new DataView(onCr.objs.get(1).buffer).getUint32(0, true) === PER4 && onCr.objs.get(6).length === 3080 &&
     onCr.objs.get(8).length === 3472 && !onCr.objs.has(0) && !onCr.objs.has(3), "felucca -> choralroot: settings (PER4 as it is), banks, FM6 bank; no music, no projects");
  ok([0, 2, 3, 4, 5, 32, 33, 34].every((id) => r2.skipped.includes(id)) && !r2.skipped.includes(6), "felucca -> choralroot: the music, projects and the sample slots are reported skipped");

  // an older ChoralRoot archive (0.1, with sample slots 1-2) on this firmware: everything but the samples
  const old = JSON.parse(JSON.stringify(crFile));
  const smp = (id) => ({ id, size: 0, crc: 0, data: "" });
  old.objects.splice(5, 0, smp(32), smp(33));
  const onNew = device([], crOpt);
  const r4 = await restoreBackup(onNew.request, old);
  ok(r4.skipped.join() === "32,33" && r4.restored.includes(9) && r4.restored.at(-1) === 1, "choralroot 0.1 archive: its sample slots reported skipped, the rest restored");

  // a ChoralRoot archive on Felucca: the settings record cut back to PER4, the VA patches and loops skipped
  const onFel = device([[1, per(S4, PER4, 30)]], { sizes: { 1: S4 } });
  const r3 = await restoreBackup(onFel.request, crFile);
  const s = onFel.objs.get(1);
  ok(s.length === S4 && new DataView(s.buffer).getUint32(0, true) === PER4 && s.subarray(4).every((b, i) => b === crObjs[0][1][4 + i]),
     "choralroot -> felucca: the settings record becomes PER4 (Felucca's fields, the ChoralRoot block dropped)");
  ok(onFel.objs.get(6).length === 3080 && onFel.objs.get(8).length === 3612 && [9, 10, 11, 12, 14, 21, 40, 49].every((id) => r3.skipped.includes(id)) &&
     !onFel.objs.has(9) && !onFel.objs.has(10),
     "choralroot -> felucca: banks and FM6 bank sent (the device's own check takes or refuses its layout), VA / FM6 patches and loops skipped");
  ok(backupFamily("ChoralRoot 0.1") === "choralroot" && backupFamily("MELODEE 1") === "other", "families");
}

/* ------------------------------------------------------- the step sequencer's patterns --- */
// two records as 0.46-seq.2's firmware packed them (version 1: firmware/src/cr_seq.c cr_seq_pack, written by a C program
// on the engine): an empty pattern; and T1 four chords, T2 12 steps at x3/2 (of a sixteenth: today's x24) muted with a
// progression's chord and properties, T4 four notes, T5 32 hits over 64 steps, swing 66, transpose -5. The same two in
// version 2 (0.46-seq.3: the speeds x1 .. x32 steps a bar; nothing else changed): PAT_EMPTY2_HEX, PAT_FULL2_HEX; and in
// version 3 (0.46-seq.4: four tracks, the empty T3 left out, T4 and T5 now T3 and T4): PAT_EMPTY3_HEX, PAT_FULL3_HEX;
// and in version 4 (0.46-seq.5: T3 holds T1's bass line, flags 2; a new pattern's T1-T3 a bar a step, its T4 1/16):
// PAT_EMPTY4_HEX, PAT_FULL4_HEX; and in version 5 (0.46-seq.7: each track's swing, the full one's 66 58 50 75):
// PAT_EMPTY5_HEX, PAT_FULL5_HEX
const PAT_EMPTY_HEX = "43525331010532001004000000000000000000001004000000000000000000001004000000000000000000001004000000000000000000001004000000000000" +
  "00000000";
const PAT_FULL_HEX = "43525331010542fb1004000011110000000000003c0064043c0064043c0064043c0064040c050100000800000000000040d2d0080d4310040000000000000000" +
  "0000100400004444000000000000245a02245a02245a02245a024004000055555555555555550164086408640864016408640864086401640864086408640164" +
  "0864086408640164086408640864016408640864086401640864086408640164086408640864";
const PAT_EMPTY2_HEX = "43525331020532001007000000000000000000001007000000000000000000001007000000000000000000001007000000000000000000001007000000000000" +
  "00000000";
const PAT_FULL2_HEX = "43525331020542fb1007000011110000000000003c0064043c0064043c0064043c0064040c080100000800000000000040d2d0080d4310070000000000000000" +
  "0000100700004444000000000000245a02245a02245a02245a024007000055555555555555550164086408640864016408640864086401640864086408640164" +
  "0864086408640164086408640864016408640864086401640864086408640164086408640864";
const PAT_EMPTY3_HEX = "4352533103043200100700000000000000000000100700000000000000000000100700000000000000000000100700000000000000000000";
const PAT_FULL3_HEX = "43525331030442fb1007000011110000000000003c0064043c0064043c0064043c0064040c080100000800000000000040d2d0080d4310070000444400000000" +
  "0000245a02245a02245a02245a024007000055555555555555550164086408640864016408640864086401640864086408640164086408640864016408640864" +
  "0864016408640864086401640864086408640164086408640864";
const PAT_EMPTY4_HEX = "4352533104043200100000000000000000000000100000000000000000000000100000000000000000000000100700000000000000000000";
const PAT_FULL4_HEX = "43525331040442fb1000000011110000000000003c0064043c0064043c0064043c0064040c080100000800000000000040d2d0080d4310000200444400000000" +
  "0000245a02245a02245a02245a024007000055555555555555550164086408640864016408640864086401640864086408640164086408640864016408640864" +
  "0864016408640864086401640864086408640164086408640864";
const PAT_EMPTY5_HEX = "4352533105043200100000320000000000000000100000320000000000000000100000320000000000000000100700320000000000000000";
const PAT_FULL5_HEX = "43525331050442fb1000004211110000000000003c0064043c0064043c0064043c0064040c08013a000800000000000040d2d0080d4310000232444400000000" +
  "0000245a02245a02245a02245a024007004b55555555555555550164086408640864016408640864086401640864086408640164086408640864016408640864" +
  "0864016408640864086401640864086408640164086408640864";
{
  const hex = (h) => Uint8Array.from(h.match(/../g).map((x) => parseInt(x, 16)));
  for (const [v, eh, fh] of [[1, PAT_EMPTY_HEX, PAT_FULL_HEX], [2, PAT_EMPTY2_HEX, PAT_FULL2_HEX], [3, PAT_EMPTY3_HEX, PAT_FULL3_HEX],
                             [4, PAT_EMPTY4_HEX, PAT_FULL4_HEX], [5, PAT_EMPTY5_HEX, PAT_FULL5_HEX]]) {
    const e = patternHeader(hex(eh)), f = patternHeader(hex(fh)), sp = v < 4 ? "1/16,1/16,1/16,1/16" : "1,1,1,1/16";
    ok(e && e.valid && e.steps === 0 && e.swing === 50 && e.tracks.length === 4 && e.version === v &&
       e.tracks.every((t) => t.len === 16 && !t.muted && !t.src && t.swing === 50) && e.tracks.map((t) => PAT_SPEEDS[t.speed]).join() === sp,
       `patterns: an empty record (version ${v}) reads (16 steps a track at ${sp}, swing 50, no step)`);
    ok(f && f.valid && f.steps === 41 && f.swing === 66 && f.transpose === -5 && f.tracks.map((t) => t.steps).join() === "4,1,4,32" &&
       f.tracks[1].len === 12 && PAT_SPEEDS[f.tracks[1].speed] === "1/24" && f.tracks[1].muted && f.tracks[3].len === 64 &&
       f.tracks[2].src === (v < 4 ? 0 : 1) && f.tracks.map((t) => t.swing).join() === (v < 5 ? "66,66,66,66" : "66,58,50,75"),
       `patterns: the full record (version ${v}) reads as the firmware packed it (steps per track, lengths, speed, mute, swing, transpose${v < 4 ? "" : ", T3 T1's line"}${v < 5 ? ", the pattern's swing on each track" : ", each track's swing"})`);
  }
  ok(!patternHeader(Uint8Array.from(hex(PAT_EMPTY_HEX), (b, i) => (i === 9 ? 7 : b))).valid &&
     patternHeader(Uint8Array.from(hex(PAT_EMPTY2_HEX), (b, i) => (i === 9 ? 9 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY2_HEX), (b, i) => (i === 9 ? 10 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY2_HEX), (b, i) => (i === 4 ? 3 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY5_HEX), (b, i) => (i === 4 ? 6 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY5_HEX), (b, i) => (i === 8 + 3 ? 76 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY5_HEX), (b, i) => (i === 8 + 3 ? 0 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY4_HEX), (b, i) => (i === 8 + 3 ? 50 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY3_HEX), (b, i) => (i === 4 ? 2 : b))).valid,
     "patterns: a version 1 speed past 6, a version 2 speed past 9, version 3 of five tracks, version 6, a version 5 track swing of 76 or 0, a version 4 track swing byte, version 2 of four: not valid");
  ok(patternHeader(Uint8Array.from(hex(PAT_EMPTY4_HEX), (b, i) => (i === 8 + 24 + 2 ? 4 : b))).tracks[2].src === 2 &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY4_HEX), (b, i) => (i === 8 + 2 ? 2 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY4_HEX), (b, i) => (i === 8 + 24 + 2 ? 6 : b))).valid &&
     !patternHeader(Uint8Array.from(hex(PAT_EMPTY3_HEX), (b, i) => (i === 8 + 24 + 2 ? 2 : b))).valid,
     "patterns: T3's source (version 4) read; a source on T1, past T2, or in a version 3 record: not valid");
  const full = hex(PAT_FULL5_HEX);
  ok(!patternHeader(full.slice(0, -1)).valid && !patternHeader(Uint8Array.from([...full, 0])).valid &&
     !patternHeader(Uint8Array.from(full, (b, i) => (i === 3 ? 0x32 : b))).valid && patternHeader(new Uint8Array(0)) === null,
     "patterns: a byte short, a byte too many, another magic: not valid; no bytes: empty");
  const o = patternObject(full, null), parts = patternParts(o);
  ok(o.length === 4 + full.length && parts.b === null && parts.a.every((b, i) => b === full[i]) && patternObject(null, null).length === 0 &&
     patternParts(new Uint8Array(0)).a === null && patternParts(Uint8Array.from([1, 0, 0, 0])) === null,
     "patterns: an object of one pattern and its parts; two empty: no bytes; lengths that do not add up: null");
  const spec = { swing: 66, transpose: -5, tracks: [
    { steps: [0, 4, 8, 12].map((k) => ({ k, root: 60, vel: 100, len: 4 })) },
    { len: 12, speed: 8, muted: true, swing: 58, steps: [{ k: 11, root: 64, qx: 0xD2, vel: 80, len: 8, st0: 1 | 3 << 2, st1: 3 | 2 << 5 }] },
    { src: 1, swing: 50, steps: [2, 6, 10, 14].map((k) => ({ k, root: 36, vel: 90, len: 2 })) },
    { len: 64, swing: 75, steps: Array.from({ length: 32 }, (_, i) => ({ k: 2 * i, root: (2 * i) % 8 ? 8 : 1, vel: 100 })) }] };
  const enc = patternRecord(spec);
  ok(enc.length === full.length && enc.every((b, i) => b === full[i]) && patternRecord().every((b, i) => b === hex(PAT_EMPTY5_HEX)[i]),
     "patterns: patternRecord packs byte for byte as the firmware (the full and the empty record, version 5)");
  ok(objectName(64) === "patterns 1-2" && objectName(71) === "patterns 15-16" && CR_SEQ_BACKUP_IDS.includes(64) &&
     !CR_SEQ_BACKUP_IDS.includes(40) && CR_SEQ_BACKUP_IDS.length === CR_BACKUP_IDS.length - 2, "patterns: names, the sequencer's ids (64..71, no 40..49)");
  // a looper archive onto the sequencer's firmware: its loops skipped and never sent, the rest restored; the
  // sequencer's archive onto it: the patterns go back byte for byte; onto a looper: the patterns skipped, never sent
  const seqOpt = { ids: CR_SEQ_BACKUP_IDS, version: "ChoralRoot 0.46-seq.1", sizes: { 1: undefined } };
  const looper = device(crObjs, crOpt), loopFile = await captureBackup(looper.request, "ChoralRoot 0.46");
  const seqDev = device([], seqOpt), r1 = await restoreBackup(seqDev.request, loopFile);
  ok([40, 44, 49].every((id) => r1.skipped.includes(id)) && !seqDev.log.some((x) => x >= 40 && x <= 49) && r1.restored.includes(23) &&
     r1.restored.at(-1) === 1, "patterns: a looper archive on the sequencer: loops 40..49 skipped, never sent; the rest restored");
  const pats = [[64, patternObject(full, hex(PAT_EMPTY_HEX))], [66, patternObject(null, full)]];
  const seqSrc = device([...crObjs.filter(([id]) => id < 40), ...pats], seqOpt), seqFile = await captureBackup(seqSrc.request, seqOpt.version);
  ok(seqFile.objects.filter((o) => o.id >= 64).length === 8 && seqFile.objects.find((o) => o.id === 66).size === 4 + full.length &&
     !seqFile.objects.some((o) => o.id >= 40 && o.id <= 49), "patterns: the sequencer's capture holds 64..71, no loop slot");
  const seqDst = device([], seqOpt), r2 = await restoreBackup(seqDst.request, seqFile);
  ok(pats.every(([id, v]) => seqDst.objs.get(id).every((b, i) => b === v[i])) && !r2.skipped.length, "patterns: sequencer -> sequencer: byte for byte");
  const loopDst = device([], crOpt), r3 = await restoreBackup(loopDst.request, seqFile);
  ok(CR_PAT_IDS.every((id) => r3.skipped.includes(id)) && !loopDst.log.some((x) => x >= 64), "patterns: sequencer -> looper: 64..71 skipped, never sent");
}

console.log(fails ? `BACKUP WEB TESTS FAILED (${fails})` : "backup web tests passed");
process.exit(fails ? 1 : 0);
