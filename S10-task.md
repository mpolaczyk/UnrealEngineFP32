# S10 — Sequence evaluation

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S10 — Sequence evaluation.** Trace `AnimNode_SequencePlayer.cpp` through `AnimationDecompression.cpp`. Gate native pose binding, initialization, `AnimBP3f` selection and writeback. Verify off never requests native decoding; on retains supported and unsupported codec paths, reference and additive poses.
  - Deferred: native decoding may overwrite the separately decoded root or an authored reference pose with its initialized value. Source-level findings, not runtime-reproduced.
