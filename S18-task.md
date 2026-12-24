# S18 — Solver layout

[FP32 migration](FP32-Migration.md) · Chaos and engine interface — use UE_FP32_CHAOS

- [x] **S18 — Solver layout.** Trace `PBDCollisionSolver.ispc` exported `FSolverBody` to its C++ producers and consumers. Select the correct rotation and position field types per reference. Verify size, alignment and field offsets across the boundary in both modes plus a representative collision. Stop on mismatch; compilation alone is insufficient.
  - Deferred by owner: measured ISPC and C++ solver layouts differ; no active ISPC body transfer was identified. See S18 results before adding a consumer.
