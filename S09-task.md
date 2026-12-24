# S09 — Skinned evaluation

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S09 — Skinned evaluation.** Compare `SkeletalMeshComponent.cpp`, `SkinnedAsset.h` and `SkinnedAsset.cpp`. Restore stock evaluation when off; avoid temporary native arrays there. Verify matching declarations/definitions, required-bone handling and final output type in both modes.
  - Deferred: the on-mode native path may copy unwritten non-required bones and lacks stock required-bone diagnostics. Source-level findings, not runtime-reproduced.
