#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 ChoralRoot FM-1 contributors (a fork of Felucca)
"""The Juno-106 tables of web/fm1juno.js, copied from PatttF's FM-106 (https://github.com/PatttF/fm-106, GPL-3.0),
whose engine is the reference the Juno-106 import converts from (docs/SOUNDS.md "Juno-106 .syx import").

  python3 tools/juno/gen_juno_tables.py FM106_TABLES_H           rewrites the block in web/fm1juno.js
  python3 tools/juno/gen_juno_tables.py FM106_TABLES_H --check   exits 1 unless the block is what the file gives

FM106_TABLES_H: fm-106's firmware/src/fm106_tables.h (checked against fm-106 at 2026-12-01). Each table is copied as
the engine reads it, never typed:

  JN_VCF_G1   FM106_VCF_G1 at the cutoff slider's DAC codes (slider s -> code s x 32, the D7811G's s << 7 >> 2), then
              code 4095 (the DAC's top, 0x3FFF): 129 values. Each is the TPT stage gain g / (1 + g), Q15, of the
              measured voice card frequency (kV4Hz, KR-106): fm1juno.js turns it back into Hz
  JN_ATK      FM106_ENV_ATK: the attack's increment per envelope tick (4.2335 ms), 14-bit envelope
  JN_DEC_REL  FM106_ENV_DEC_REL: the decay / release multiplier per tick, Q16
  JN_SUB      FM106_SUB_LEVEL_J106, JN_NOISE FM106_NOISE_LEVEL_J106: the sub and noise sliders' tapers, Q15
  JN_VCA      FM106_VCA_LAW: the VCA level slider's gain, Q12 (4096 = 1)
  JN_VCA_HW   FM106_VCA_HW: the VCA's response to the envelope (index = envelope >> 6), Q15
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
TARGET = ROOT / "web" / "fm1juno.js"
BEGIN = "/* <juno-tables: tools/juno/gen_juno_tables.py, from FM-106's firmware/src/fm106_tables.h; do not edit> */"
END = "/* </juno-tables> */"


def table(text, name):
    m = re.search(r"\b" + name + r"\[(\d+)\][^=]*=\s*\{(.*?)\};", text, re.S)
    if not m:
        raise SystemExit(f"{name} not found")
    vals = [int(v, 0) for v in re.findall(r"0x[0-9A-Fa-f]+|\d+", m.group(2))]
    if len(vals) != int(m.group(1)):
        raise SystemExit(f"{name}: {len(vals)} values, the array says {m.group(1)}")
    return vals


def js(name, vals, per=16):
    rows = [", ".join(str(v) for v in vals[i:i + per]) for i in range(0, len(vals), per)]
    return f"const {name} = [\n  " + ",\n  ".join(rows) + "];"


def block(src):
    text = Path(src).read_text(encoding="utf-8")
    g1 = table(text, "FM106_VCF_G1")
    if len(g1) != 4096:
        raise SystemExit("FM106_VCF_G1: 4096 values expected")
    parts = [BEGIN,
             js("JN_VCF_G1", [g1[s * 32] for s in range(128)] + [g1[4095]]),
             js("JN_ATK", table(text, "FM106_ENV_ATK")),
             js("JN_DEC_REL", table(text, "FM106_ENV_DEC_REL")),
             js("JN_SUB", table(text, "FM106_SUB_LEVEL_J106")),
             js("JN_NOISE", table(text, "FM106_NOISE_LEVEL_J106")),
             js("JN_VCA", table(text, "FM106_VCA_LAW")),
             js("JN_VCA_HW", table(text, "FM106_VCA_HW")),
             END]
    return "\n".join(parts)


def main(argv):
    if len(argv) not in (2, 3) or (len(argv) == 3 and argv[2] != "--check"):
        sys.exit(__doc__)
    new = block(argv[1])
    cur = TARGET.read_text(encoding="utf-8")
    i, j = cur.find(BEGIN), cur.find(END)
    if i < 0 or j < i:
        raise SystemExit(f"{TARGET}: the juno-tables markers are missing")
    out = cur[:i] + new + cur[j + len(END):]
    if len(argv) == 3:
        ok = out == cur
        print(f"juno tables: {'ok' if ok else 'DIFFER from ' + argv[1]}")
        sys.exit(0 if ok else 1)
    TARGET.write_text(out, encoding="utf-8")
    print(f"juno tables: {TARGET.relative_to(ROOT)} written")


if __name__ == "__main__":
    main(sys.argv)
