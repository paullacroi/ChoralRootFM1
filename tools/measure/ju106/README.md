# A measurement: FM-106's Juno-106 voice as a ChoralRoot engine

**Not part of the firmware, never merged.** This folder lives only on the branch `measure/ju106-voice` of the
fork. It answers one question: what a dedicated Juno-106 engine, written after FM-106, would cost ChoralRoot in
flash, RAM and CPU. Today JU-06 reuses the VA's voice. FM-106 is github.com/PatttF/fm-106 at a17aeb5, a port of
KR-106 to the FM-1, GPL-3.0-only like ChoralRoot.

## What is here

- `fm106/`: FM-106's DSP headers, unchanged. They hold the DCO, VCF, ADSR, chorus and tables (`fm106_tables.h`,
  `fm106_osc.h`, `fm106_vcf.h`, `fm106_adsr.h`, `fm106_chorus.h`), plus `fm106_presets.h`, which the host
  measurement uses.
- `ju106_voice.h`: FM-106's voice and part code, cut down to what a ChoralRoot part would run. It comes from
  `fm106_engine.h`:
  - `fm106_render_voice_ex`, without the sequencer's accent and velocity;
  - the LFO with its delay and the post stage of `fm106_audio_render` (HPF, VCA level, chorus);
  - the sound fields of `fm106_load_preset`;
  - the voice start of `fm106_note_on`.

  ChoralRoot allocates voices itself, so FM-106's voice modes are left out.
- `ju106_cpu.c`: the CPU on the host, counted the way `tests/regress.c` counts an engine:
  - 8 notes held, blocks of 32 samples;
  - 0.5 s to settle, then 1 s counted;
  - instructions per sample, counted by the kernel.

  Each part's chorus is measured separately.
- `ju106_measure.c`: the same code as one object for the FM-1. `tools/build.py measure_ju106` compiles it with
  FM-106's float flags (`-mcpu=r3 -mfprev1 -ffp-contract=off`), but never links it into the app. The build then
  prints its code, tables and state by symbol, and the VA's own functions in the same build.

## Running it

```
cc -O2 -w -o build/host/ju106_cpu tools/measure/ju106/ju106_cpu.c -lm && build/host/ju106_cpu
```

For the FM-1, run any device build of this branch and read the `measure ju106:` and `measure va:` lines of its log.
