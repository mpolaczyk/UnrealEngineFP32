# S04 — Weighted kernels

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S04 — Weighted kernels.** Compare `AnimationRuntime.ispc` and `RawFloatTransform.isph` with both references. Restore stock arithmetic for existing overwrite/accumulate exports when off, not just their signatures. Keep native exports available to existing callers. Compile ISPC twice and compare exported signatures and weighted results.
