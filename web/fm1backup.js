// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
// Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
// Local, complete archives. Requests name whitelisted objects, never flash addresses (web/EDITOR_PROTOCOL.md).
// One file format ("felucca-backup" version 1) for every firmware that speaks the protocol; each firmware lists its
// own objects (BACKUP_LIST) and a restore writes the objects of the file that the connected firmware lists:
//   Felucca     0 the music now, 1 settings, 2..5 projects, 6 7 user preset banks, 8 the FM6 bank, 32..34 samples
//   ChoralRoot  1 settings, 6 7 user sound banks, 8 the FM6 bank, 9 the VA patches, 10 11 the FM6 patches (user sounds
//               1-16, 17-32: voice + function settings), 12 13 the CZ-1 tones (user sounds 1-16, 17-32), 14..21 the
//               CZ-1 banks A..H, 22 the FM TONE patches (0.14), 23 the favorites (0.22: the marks on sounds; a
//               firmware before it does not list 23, so a restore there leaves it in the file), 24 the progressions
//               (issue 64, cr_prog.h; listed with what the unit plays, stored or its factory set; a firmware without
//               them does not list 24: a restore there reports it skipped), 40..49 loop slots (no samples: the
//               all-synth firmware has no SAMPLE engine; ChoralRoot 0.1 archives with 32 33 restore without them);
//               the FM-1's step-sequencer firmware (0.46-seq, docs/SEQUENCER.md) lists 64..71 instead of 40..49:
//               its 16 patterns, two an object, so loops and patterns each restore only where they play
// so a Felucca archive restores its settings, banks and FM6 bank on ChoralRoot (its samples are reported skipped), and
// a ChoralRoot archive those (its settings record cut back to Felucca's) on Felucca; the rest stays in the file.
export const BACKUP_IDS = [0, 1, 2, 3, 4, 5, 6, 7, 8, 32, 33, 34];   // Felucca's archive (8: the FM6 patch bank)
const BACKUP_IDS_V1 = BACKUP_IDS.filter((id) => id !== 8);              // Felucca before FM6, and its archives
const idsOf = (n) => (n === BACKUP_IDS.length ? BACKUP_IDS : n === BACKUP_IDS_V1.length ? BACKUP_IDS_V1 : null);
export const CR_LOOP_IDS = Array.from({ length: 10 }, (_, k) => 40 + k);
export const CR_PAT_IDS = Array.from({ length: 8 }, (_, k) => 64 + k);   // the step sequencer's patterns 2k+1, 2k+2
export const CR_CZ_BANK_IDS = Array.from({ length: 8 }, (_, k) => 14 + k);
export const CR_BACKUP_IDS = [1, 6, 7, 8, 9, 10, 11, 12, 13, ...CR_CZ_BANK_IDS, 22, 23, 24, ...CR_LOOP_IDS];  // ChoralRoot's (9:
                                         // the VA patches, 10 11: the FM6 patches, 12 13: the CZ-1 tones, 14..21: the
                                         // CZ-1 banks, 22: the FM TONE patches, 23: the favorites, 24: the
                                         // progressions, 40..49: loops)
export const CR_SEQ_BACKUP_IDS = [...CR_BACKUP_IDS.filter((id) => !CR_LOOP_IDS.includes(id)), ...CR_PAT_IDS];   // the step
                                         // sequencer's firmware (patterns in the loops' place)
const KNOWN = new Set([...BACKUP_IDS, ...CR_BACKUP_IDS, ...CR_PAT_IDS]);
export const BACKUP_CMD = { INFO: 1, LIST: 65, GET: 66, PUT: 67, RESTART: 72 };
const BACKUP_CHUNK = 256;
const isSample = (id) => id >= 32 && id <= 34;
const maxSize = (id) => (isSample(id) || !KNOWN.has(id) ? 81920 : 3840);
export function objectName(id) {
  if (id === 0) return "current music";
  if (id === 1) return "settings";
  if (id >= 2 && id <= 5) return `project ${id - 1}`;
  if (id === 6 || id === 7) return `user sounds ${id === 6 ? "1-16" : "17-32"}`;
  if (id === 8) return "FM6 patch bank";
  if (id === 9) return "VA patches";
  if (id === 10 || id === 11) return `FM6 patches ${id === 10 ? "1-16" : "17-32"}`;
  if (id === 12 || id === 13) return `CZ-1 tones ${id === 12 ? "1-16" : "17-32"}`;
  if (id >= 14 && id <= 21) return `CZ-1 bank ${String.fromCharCode(51 + id)}`;
  if (id === 22) return "FM TONE patches";
  if (id === 23) return "favorites";
  if (id === 24) return "progressions";
  if (isSample(id)) return `sample slot ${id - 31}`;
  if (id >= 40 && id <= 49) return `loop slot ${id - 39}`;
  if (id >= 64 && id <= 71) return `patterns ${2 * (id - 64) + 1}-${2 * (id - 64) + 2}`;
  if (id >= 50 && id <= 62) {               // 0.22, the sound pool: a bank of 10 slots (the last: 121..128)
    const a = (id - 50) * 10 + 1;
    return `user sounds ${String(a).padStart(3, "0")}-${String(Math.min(a + 9, 128)).padStart(3, "0")}`;
  }
  return `object ${id}`;
}
export const bkU32 = (n) => Array.from({ length: 5 }, (_, i) => (n >>> (i * 7)) & (i === 4 ? 15 : 127));
export const bkR32 = (a, off = 0) => {
  if (a.length < off + 5 || a[off + 4] > 15) throw new Error("Invalid archive number");
  return (a[off] | a[off + 1] << 7 | a[off + 2] << 14 | a[off + 3] << 21 | a[off + 4] << 28) >>> 0;
};
export function bkPack(bytes) {
  const a = [];
  for (let off = 0; off < bytes.length; off += 7) {
    const chunk = bytes.subarray(off, off + 7);
    a.push(chunk.reduce((m, b, i) => m | (b >>> 7) << i, 0), ...chunk.map((b) => b & 127));
  }
  return a;
}
export function bkUnpack(a, size) {
  const out = new Uint8Array(size); let i = 0, j = 0;
  while (j < size) {
    const n = Math.min(7, size - j), mask = a[i++];
    if (mask == null || mask >>> n) throw new Error("Invalid archive bytes");
    for (let k = 0; k < n; k++) {
      if (a[i] == null || a[i] > 127) throw new Error("Short archive chunk");
      out[j++] = a[i++] | (mask >>> k & 1) << 7;
    }
  }
  if (i !== a.length) throw new Error("Trailing archive bytes");
  return out;
}
export function bkCrc(bytes) {
  let c = 0xffffffff;
  for (const b of bytes) {
    c ^= b;
    for (let k = 0; k < 8; k++) c = c >>> 1 ^ (c & 1 ? 0xedb88320 : 0);
  }
  return (~c) >>> 0;
}
const BK_RC = { 1: "Invalid archive object", 2: "Archive data failed validation", 3: "Stop playback first (the loop or the sequencer on the FM-1)",
  4: "Flash write failed", 5: "Start a fresh backup" };
function bkCheck(rc) {
  if (rc) { const e = new Error(BK_RC[rc] || `Archive error ${rc}`); e.rc = rc; throw e; }
}
// BACKUP_LIST's reply -> [{id, size, crc}]: any firmware's list (distinct ids; Felucca's, ChoralRoot's or unknown ones)
export function bkManifest(a) {
  if (a[0] !== 1) throw new Error("Unsupported archive protocol");
  bkCheck(a[1]);
  const n = a[2];
  if (!n || a.length !== 3 + n * 11) throw new Error("Incomplete archive manifest");
  const seen = new Set();
  return Array.from({ length: n }, (_, i) => {
    const p = 3 + i * 11, id = a[p];
    if (seen.has(id)) throw new Error("Unexpected archive object");
    seen.add(id);
    const size = bkR32(a, p + 1), crc = bkR32(a, p + 6);
    if (size > maxSize(id) || (!size && crc)) throw new Error("Archive object too large");
    return { id, size, crc };
  });
}
const bkBase64 = (bytes) => { let s = ""; for (const b of bytes) s += String.fromCharCode(b); return btoa(s); };
export const backupFamily = (firmware) => (/^choralroot/i.test(firmware || "") ? "choralroot" : /^felucca/i.test(firmware || "") ? "felucca" : "other");
export function readBackup(file) {
  if (typeof file === "string") file = JSON.parse(file);
  if (!file || file.format !== "felucca-backup" || file.version !== 1 || !Array.isArray(file.objects) || !file.objects.length)
    throw new Error("Not a complete FM-1 backup");
  const felucca = backupFamily(file.firmware) === "felucca", ids = idsOf(file.objects.length), seen = new Set();
  if (felucca && (!ids || file.objects.some((o, i) => !o || o.id !== ids[i])))   // Felucca writes its whole set, in order
    throw new Error("Not a complete Felucca backup");
  const objects = file.objects.map((o) => {
    if (!o || !Number.isInteger(o.id) || o.id < 0 || o.id > 127 || seen.has(o.id) || !Number.isInteger(o.size) || o.size < 0 ||
        o.size > maxSize(o.id) || !Number.isInteger(o.crc) || o.crc < 0 || o.crc > 0xffffffff || typeof o.data !== "string" ||
        o.data.length !== 4 * Math.ceil(o.size / 3) || !/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(o.data))
      throw new Error("Invalid backup object");
    seen.add(o.id);
    const bytes = Uint8Array.from(atob(o.data), (c) => c.charCodeAt(0));
    if (bytes.length !== o.size || bkCrc(bytes) !== o.crc) throw new Error("Backup checksum mismatch");
    if (isSample(o.id) && o.size) {
      if (o.size < 512) throw new Error("Short sample backup");
      const view = new DataView(bytes.buffer), length = view.getUint32(16, true), count = bytes[6];
      if (view.getUint32(0, true) !== 0x504d5346 || view.getUint16(4, true) !== 1 || !count || count > 16 ||
          length !== o.size - 512 || bkCrc(bytes.subarray(512)) !== view.getUint32(20, true)) throw new Error("Invalid sample backup");
      for (let z = 0; z < count; z++) {
        const off = 32 + z * 28, start = view.getUint32(off,true), n = view.getUint32(off+4,true),
          ls = view.getUint32(off+8,true), le = view.getUint32(off+12,true), rate = view.getUint32(off+16,true);
        if (!n || start > length || Math.ceil(n/2) > length - start || n > 163840 || ls > le || le >= n ||
            !rate || rate > 262144 || bytes[off+24] > 88 || bytes[off+25] > bytes[off+26]) throw new Error("Invalid sample zone");
      }
    }
    return { ...o, bytes };
  });
  const by = new Map(objects.map((o) => [o.id, o]));
  if ((by.has(0) && !by.get(0).size) || (felucca && !by.get(1).size)) throw new Error("Backup is missing the current music or settings");
  if (!objects.some((o) => o.size)) throw new Error("The backup holds nothing");
  return { ...file, objects };
}
export async function captureBackup(request, firmware, onProgress = () => {}) {
  const manifest = bkManifest(await request([BACKUP_CMD.LIST, []], { timeout: 3000, retries: 0 }));
  const objects = [], total = manifest.reduce((n, o) => n + o.size, 0); let done = 0;
  for (const o of manifest) {
    const bytes = new Uint8Array(o.size);
    for (let off = 0; off < o.size; off += BACKUP_CHUNK) {
      const size = Math.min(BACKUP_CHUNK, o.size - off);
      const a = await request([BACKUP_CMD.GET, [o.id, ...bkU32(off), size & 127, size >>> 7]], { timeout: 1000, retries: 1 });
      bkCheck(a[1]);
      if (a[0] !== o.id || bkR32(a, 2) !== off || (a[7] | a[8] << 7) !== size) throw new Error("Unexpected backup reply");
      bytes.set(bkUnpack(a.slice(9), size), off);
      done += size; onProgress(done, total);
    }
    if (bkCrc(bytes) !== o.crc) throw new Error("The device changed during backup. Try again while stopped.");
    objects.push({ ...o, data: bkBase64(bytes) });
  }
  const file = { format: "felucca-backup", version: 1, firmware, created: new Date().toISOString(), objects };
  readBackup(file); return file;
}
// the settings record across firmwares: ChoralRoot's (PER5) is Felucca's (PER4) + its own 192-byte block at the end
const PER4 = 0x50455234, PER5 = 0x50455235, CR_BLOCK = 192;
function adaptObject(o, dev) {
  if (o.id !== 1 || !dev.size || o.size === dev.size || o.size !== dev.size + CR_BLOCK) return o;
  const view = new DataView(o.bytes.buffer, o.bytes.byteOffset, o.size);
  if (view.getUint32(0, true) !== PER5) return o;
  const bytes = o.bytes.slice(0, dev.size);
  new DataView(bytes.buffer).setUint32(0, PER4, true);
  return { ...o, bytes, size: bytes.length, crc: bkCrc(bytes), converted: true };
}
const bkSleep = (ms) => new Promise((r) => setTimeout(r, ms));
// restore the objects of `file` that the connected firmware lists; opts.onBusy() while the FM-1 answers busy (a loop
// plays: rc 3, retried each second, opts.busyTries times). -> the archive with restored / skipped ids
export async function restoreBackup(request, file, onProgress = () => {}, opts = {}) {
  const archive = readBackup(file); // Validate every byte before the first destructive request.
  const device = new Map(bkManifest(await request([BACKUP_CMD.LIST, []], { timeout: 3000, retries: 0 })).map((o) => [o.id, o]));
  const plan = archive.objects.filter((o) => device.has(o.id)).map((o) => adaptObject(o, device.get(o.id)));
  const skipped = archive.objects.filter((o) => !device.has(o.id)).map((o) => o.id), restored = [];
  const total = plan.reduce((n, o) => n + o.size, 0); let done = 0;
  const busyTries = opts.busyTries ?? 120;
  const ask = async (r, o = {}) => request(r, { timeout: 4000, retries: 0, ...o });
  const retry = async (f) => {
    for (let i = 0; ; i++) {
      try { return await f(); }
      catch (e) { if (e.rc !== 3 || i >= busyTries) throw e; if (opts.onBusy) opts.onBusy(); await bkSleep(1000); }
    }
  };
  const put = async (args) => { const a = await ask([BACKUP_CMD.PUT, args]); bkCheck(a[2]); return a; };
  // Restore the live music last, the settings before it. Objects commit one by one; a disconnect can leave a partial restore.
  const order = [...plan.filter((o) => o.id > 1), ...plan.filter((o) => o.id === 1), ...plan.filter((o) => o.id === 0)];
  for (const o of order) {
    if (isSample(o.id)) {
      const slot = o.id - 32;
      const check = (a) => { if (a[0] !== slot) throw new Error("Unexpected sample reply"); bkCheck(a.at(-1)); };
      if (!o.size) await retry(async () => check(await ask([14, [slot]])));
      else {
        await retry(async () => check(await ask([11, [slot]])));
        for (let off = 512; off < o.size; off += BACKUP_CHUNK) {
          const chunk = o.bytes.subarray(off, off + BACKUP_CHUNK);
          await retry(async () => check(await ask([12, [slot, off & 127, off >>> 7 & 127, off >>> 14 & 127, ...bkPack(chunk)]])));
          done += chunk.length; onProgress(done, total);
        }
        await retry(async () => check(await ask([13, [slot, ...bkPack(o.bytes.subarray(0, 480))]])));
        done += 512; onProgress(done, total);
      }
    } else {
      try { await retry(() => put([0, o.id, ...bkU32(o.size), ...bkU32(o.crc)])); }
      catch (e) { if (o.converted && e.rc === 1) { skipped.push(o.id); continue; } throw e; }
      try {
        for (let off = 0; off < o.size; off += BACKUP_CHUNK) {
          const chunk = o.bytes.subarray(off, off + BACKUP_CHUNK);
          await put([1, o.id, ...bkU32(off), ...bkPack(chunk)]);
          done += chunk.length; onProgress(done, total);
        }
        await retry(() => put([2, o.id]));
      } catch (e) {
        await put([3, o.id]).catch(() => {});
        if (o.converted && e.rc === 2) { skipped.push(o.id); continue; }   // another firmware's settings: best effort
        throw e;
      }
    }
    restored.push(o.id);
  }
  return { ...archive, restored, skipped };
}
// the unit's ID in ChoralRoot's INFO reply (cr_backup.c CRB_INFO, docs/INSTALL-COMPAT.md "Several FM-1s"): after the
// version's NUL, Felucca's 7 bytes (no engines), the tagged fields (tag, length, value): 42 01 03, 43 01 03, then 49 08
// and the ID's 8 hex digits -> "A1B2C3D4"; null without that tag (a ChoralRoot from before it, SAFE MODE)
export function unitIdOf(a) {
  let p = a.indexOf(0);
  if (p < 0) return null;
  for (p += 8; p + 2 <= a.length && p + 2 + a[p + 1] <= a.length; p += 2 + a[p + 1]) {
    const v = String.fromCharCode(...a.slice(p + 2, p + 2 + a[p + 1]));
    if (a[p] === 0x49 && /^[0-9A-F]{8}$/.test(v)) return v;
  }
  return null;
}
// INFO -> {version, family, unitId (ChoralRoot's, or null)}; null when the firmware does not answer (stock, an update loader)
export async function deviceInfo(request) {
  let a;
  try { a = await request([BACKUP_CMD.INFO, []], { timeout: 1500, retries: 0 }); } catch (_) { return null; }
  const end = a.indexOf(0), version = String.fromCharCode(...a.slice(0, end < 0 ? a.length : end));
  const family = backupFamily(version);
  return { version, family, unitId: family === "choralroot" ? unitIdOf(a) : null };
}
// ChoralRoot: restart after a restore, so everything restored loads from flash (its settings wait for it)
export async function restartDevice(request) {
  const a = await request([BACKUP_CMD.RESTART, []], { timeout: 2000, retries: 0 });
  bkCheck(a[0]);
}
export const backupFileName = (firmware, date = new Date()) =>
  `${backupFamily(firmware) === "other" ? "fm1" : backupFamily(firmware)}-backup-${date.toISOString().slice(0, 10).replace(/-/g, "")}.json`;

// Installer connection: no editor page or watcher owns this input simultaneously.
export class BackupConnection {
  constructor(input, output) {
    this.input = input; this.output = output; this.pending = null;
    input.onmidimessage = (e) => {
      const d = e.data;
      if (d.length < 6 || d[0] !== 240 || d[1] !== 125 || d[2] !== 70 || d[3] !== 76 || d.at(-1) !== 247) return;
      if (this.pending?.cmd === d[4]) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.resolve(Array.from(d.slice(5, -1))); }
    };
  }
  async request([cmd, args], opt = {}) {
    if (this.pending || this.closed || this.input.state === "disconnected" || this.output.state === "disconnected") throw new Error("Backup connection closed or busy");
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.pending = null; reject(new Error("Backup timed out. Keep the FM-1 connected and stopped.")); }, opt.timeout || 1200);
      this.pending = { cmd, timer, resolve, reject };
      try { this.output.send([240, 125, 70, 76, cmd, ...args, 247]); }
      catch (e) { clearTimeout(timer); this.pending = null; reject(e); }
    });
  }
  close() {
    this.closed = true; this.input.onmidimessage = null;
    if (this.pending) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.reject(new Error("Backup connection closed")); }
  }
}

// ---- a loop slot's record (objects 40..49, docs/LOOPER.md "Slots and the record"; firmware cr_loop.c cr_loop_pack):
// "CRL1", version 1, the time signature (0 4/4, 1 3/4, 2 6/8), the layers, flags (0; 0.18: 1 = it holds bass-side notes;
// not read here), len u32 (ticks), the events u16, ppqn u16,
// then per layer its event count u16, then 7 bytes per event. -> null (empty), or the header with the length in bars
// (cr_loop_bar: 4 quarter notes in 4/4, 3 otherwise) and valid (the header's checks of cr_loop_unpack)
export const LOOP_MAGIC = 0x314C5243, LOOP_PPQN = 96, LOOP_SIGS = ["4/4", "3/4", "6/8"];
export function loopHeader(bytes) {
  if (!bytes || !bytes.length) return null;
  if (bytes.length < 16) return { valid: false, size: bytes.length };
  const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const sig = bytes[5], nlayers = bytes[6], len = v.getUint32(8, true), nev = v.getUint16(12, true), ppqn = v.getUint16(14, true);
  let counted = 0;
  for (let l = 0; l < nlayers && 16 + 2 * l + 1 < bytes.length; l++) counted += v.getUint16(16 + 2 * l, true);
  const valid = v.getUint32(0, true) === LOOP_MAGIC && bytes[4] === 1 && sig < LOOP_SIGS.length && ppqn === LOOP_PPQN &&
    nlayers > 0 && nlayers <= 32 && nev > 0 && len > 0 && bytes.length >= 16 + 2 * nlayers + 7 * nev && counted === nev;
  const bar = (sig === 0 ? 4 : 3) * (ppqn || LOOP_PPQN);
  return { valid, sig, sigName: LOOP_SIGS[sig] || "?", nlayers, len, nev, ppqn, bars: len / bar, size: bytes.length };
}

// ---- the step sequencer's patterns (objects 64..71, docs/SEQUENCER.md "Data"; firmware cr_ui_seq.c, cr_seq.c
// cr_seq_pack): an object is la u16, lb u16, then pattern 2k+1's record (la bytes; 0: never saved) and 2k+2's (lb).
// A record: "CRS1", version 5, the tracks (4: T1, T2 chords, T3 bass, T4 drums), swing (50..75: the one last set for
// all tracks), transpose (-12..12); per track its length (1..64 steps), speed (0..9: a step is 1 1/2 1/3 1/4 1/6 1/8 1/12
// 1/16 1/24 1/32 of a bar of 4/4), flags (1: muted; T3's bits 1-2, version 4 on: whose bass line it holds, 0 its own, 1
// T1's, 2 T2's), the track's swing (50..75; 0 before version 5: each track plays the pattern's), the steps used (u64,
// bit k = step k + 1), then each used step: root, qx (the chord tracks), velocity | 0x80 when two property bytes follow,
// length (all but the drums), [st0, st1]. Version 4 (0.46-seq.5, .6) has no track swing; version 3 (0.46-seq.4) no T3
// source either.
// Versions 1 and 2 (0.46-seq.1 .. .3) had five tracks, T3 a third chord track: read without it (their T4, T5 as T3,
// T4), as the firmware reads them; version 1's speeds were 0..6, x1/8 .. x2 of a sixteenth, read as PAT_SPEED_V1 says.
// PAT_PACK_MAX: the longest record read (a five-track one); a version 3 or 4 record is 1400 bytes at most.
export const PAT_MAGIC = "CRS1", PAT_TRACKS = 4, PAT_STEPS = 64, PAT_PACK_MAX = 1796;
export const PAT_SPEEDS = ["1", "1/2", "1/3", "1/4", "1/6", "1/8", "1/12", "1/16", "1/24", "1/32"], PAT_TRACK_NAMES = ["T1", "T2", "T3", "T4"];
// a new pattern's speeds (0.46-seq.5: a bar a step, the drums 1/16); version 1's speeds as these; T3's sources
export const PAT_SPEED_NEW = [0, 0, 0, 7], PAT_SPEED_V1 = [1, 3, 5, 6, 7, 8, 9], PAT_SOURCES = ["", "T1", "T2"];
// an object -> {a, b}: each pattern's record (Uint8Array, null when empty), or null when the object is malformed
export function patternParts(bytes) {
  if (!bytes || !bytes.length) return { a: null, b: null };
  if (bytes.length < 4) return null;
  const la = bytes[0] | bytes[1] << 8, lb = bytes[2] | bytes[3] << 8;
  if (la > PAT_PACK_MAX || lb > PAT_PACK_MAX || 4 + la + lb !== bytes.length) return null;
  return { a: la ? bytes.slice(4, 4 + la) : null, b: lb ? bytes.slice(4 + la, 4 + la + lb) : null };
}
// two records (null: empty) -> the object (empty when both are)
export function patternObject(a, b) {
  const la = a ? a.length : 0, lb = b ? b.length : 0;
  if (!la && !lb) return new Uint8Array(0);
  const o = new Uint8Array(4 + la + lb);
  o[0] = la & 255; o[1] = la >> 8; o[2] = lb & 255; o[3] = lb >> 8;
  if (la) o.set(a, 4);
  if (lb) o.set(b, 4 + la);
  return o;
}
// a record -> null (empty), or {valid, swing, transpose, tracks: [{len, speed, muted, src, swing, steps}] (PAT_TRACKS;
// src: T3's, PAT_SOURCES; swing: the track's, the pattern's before version 5), steps (all tracks), version, size}, valid as the firmware's cr_seq_unpack checks it (every field, the
// record's exact length)
export function patternHeader(rec) {
  if (!rec || !rec.length) return null;
  const bad = { valid: false, size: rec.length };
  const nr = rec[4] < 3 ? 5 : PAT_TRACKS, rb = nr - 2;   // (the record's tracks; its bass track, the drums after it)
  if (rec.length < 8 || String.fromCharCode(rec[0], rec[1], rec[2], rec[3]) !== PAT_MAGIC || !rec[4] || rec[4] > 5 || rec[5] !== nr ||
      rec[6] < 50 || rec[6] > 75 || ((rec[7] << 24) >> 24) < -12 || ((rec[7] << 24) >> 24) > 12) return bad;
  const tracks = [];
  let i = 8, steps = 0;
  for (let t = 0; t < nr; t++) {
    if (i + 12 > rec.length || !rec[i] || rec[i] > PAT_STEPS || rec[i + 1] >= (rec[4] === 1 ? PAT_SPEED_V1 : PAT_SPEEDS).length ||
        (rec[i + 2] & ~(rec[4] >= 4 && t === rb ? 7 : 1)) || (rec[i + 2] & 6) > 4 ||
        (rec[4] < 5 ? rec[i + 3] : rec[i + 3] < 50 || rec[i + 3] > 75)) return bad;
    const tr = { len: rec[i], speed: rec[4] === 1 ? PAT_SPEED_V1[rec[i + 1]] : rec[i + 1], muted: !!(rec[i + 2] & 1),
                 src: (rec[i + 2] >> 1) & 3, swing: rec[4] < 5 ? rec[6] : rec[i + 3], steps: 0 };
    const used = rec.slice(i + 4, i + 12);
    i += 12;
    for (let k = 0; k < PAT_STEPS; k++) {
      if (!((used[k >> 3] >> (k & 7)) & 1)) continue;
      const need = t < rb ? 4 : t === rb ? 3 : 2;
      if (i + need > rec.length) return bad;
      const root = rec[i++], qx = t < rb ? rec[i++] : 0, v = rec[i++], len = t <= rb ? rec[i++] : 0;
      let st0 = 0, st1 = 0;
      if (v & 0x80) { if (i + 2 > rec.length) return bad; st0 = rec[i++]; st1 = rec[i++]; }
      const prog = qx >> 4 >= 13;                    // (cr_loop.h CRL_EV_PROG: a progression's chord)
      if (!(v & 127) || (st0 >> 2) >= 12 || (st1 & 31) >= 26) return bad;   // (CRL_NCOND, CRL_NVOIC)
      if (t > rb ? !root || root > 31 : !len || (prog ? root >= 240 : root > 127)) return bad;
      tr.steps++;
    }
    if (nr === PAT_TRACKS || t !== 2) {              // (a five-track record's T3: read, left out)
      steps += tr.steps;
      tracks.push(tr);
    }
  }
  if (i !== rec.length) return bad;
  return { valid: true, swing: rec[6], transpose: (rec[7] << 24) >> 24, tracks, steps, version: rec[4], size: rec.length };
}
// a pattern -> its record, as the firmware packs it (cr_seq_pack): spec {swing 50, transpose 0, tracks: [{len 16, speed
// (PAT_SPEED_NEW's), muted, src (T3's, 0..2), swing (the pattern's), steps: [{k (0..63), root, qx (T1, T2), vel, len
// (T1-T3), st0, st1}]}] (4 tracks; missing ones: 16 steps, empty)}
export function patternRecord(spec = {}) {
  const o = [0x43, 0x52, 0x53, 0x31, 5, PAT_TRACKS, spec.swing ?? 50, (spec.transpose ?? 0) & 255];
  for (let t = 0; t < PAT_TRACKS; t++) {
    const tr = (spec.tracks || [])[t] || {}, steps = [...(tr.steps || [])].sort((a, b) => a.k - b.k), used = new Uint8Array(8);
    for (const s of steps) used[s.k >> 3] |= 1 << (s.k & 7);
    o.push(tr.len ?? 16, tr.speed ?? PAT_SPEED_NEW[t], (tr.muted ? 1 : 0) | (t === 2 ? (tr.src & 3) << 1 : 0),
           tr.swing ?? spec.swing ?? 50, ...used);
    for (const s of steps) {
      const f = s.st0 || s.st1 ? 0x80 : 0;
      o.push(s.root);
      if (t < 2) o.push(s.qx || 0);
      o.push((s.vel ?? 100) | f);
      if (t !== 3) o.push(s.len ?? 4);
      if (f) o.push(s.st0 || 0, s.st1 || 0);
    }
  }
  return Uint8Array.from(o);
}
