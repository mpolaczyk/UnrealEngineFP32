# S05 — Bone kernels

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S05 — Bone kernels.** In `BonePose.ispc` and shared helpers restore stock normalization and indexed interpolation when off. Preserve native kernels when on. Check zero-length rotations, untouched translation/scale, indices and SIMD tails with the pose benchmark or a focused harness.
