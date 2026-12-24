# S17 — Physics types

[FP32 migration](FP32-Migration.md) · Chaos and engine interface — use UE_FP32_CHAOS

- [x] **S17 — Physics types.** Audit `ChaosCore` headers `Real.h`, `Core.h`, `AABB.h` and Chaos headers `DynamicParticles.h`, `PBDParticles.h`, `RigidParticles.h`, `AABBTree.h`. Trace aliases and conversion consumers. Gate actual changed choices, not comments or inert aliases. Verify default `FReal` remains double and stock container layouts do not change.
