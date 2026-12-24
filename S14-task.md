# S14 — Native helper audit

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S14 — Native helper audit.** Review `NativeFP32Pose.h/.cpp`, `NativeFP32PoseNormalization.cpp` and `RawFloatTransform.isph`. Check all callers after S04–S13. Resolve orphan references, missing includes or disabled-mode work without removing needed benchmark exports. Compile helper units and check for unresolved symbols in affected modules.
