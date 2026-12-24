# S07 — Additive poses

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S07 — Additive poses.** Trace additive accumulation in `AnimationRuntime.cpp`, `AnimationRuntime.ispc` and `NativeFP32Pose.cpp`. Gate native dispatch and writeback together. Check identity, zero weight and nonzero weight against the corresponding reference; preserve unsupported-mode fallbacks.
  - Deferred: frozen native additive rotation differs from stock, including for identity and partial weights, in a focused kernel probe.
