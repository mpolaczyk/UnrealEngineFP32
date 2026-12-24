# S06 — Graph blending

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S06 — Graph blending.** In `AnimationRuntime.cpp` gate native two-pose and n-way blending, normalization and synchronization. Leave additive work for S07. Verify stock fallback for missing native data and unchanged on-path dispatch for valid inputs.
