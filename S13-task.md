# S13 — Pose storage

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S13 — Pose storage.** Audit `AnimNodeBase.h/.cpp`, `AnimationPoseData.h/.cpp` and `BoneContainer.h`. Remove migrated members, allocations, resets and copies from off mode, guarding remaining references together. Compare context size/alignment with stock and verify on-mode pose lifetime, copy and reset behavior.
  - Deferred: native context copy, assignment and reset paths can leave storage empty or stale. Source-level findings, not runtime-reproduced.
