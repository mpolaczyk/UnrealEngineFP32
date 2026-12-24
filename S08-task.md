# S08 — Space conversions

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S08 — Space conversions.** Gate native local/component conversions in `AnimNodeSpaceConversions.cpp` and related context methods. Verify both directions use the correct source pose and stock mode does not synchronize a second buffer.
  - Deferred: native component-space writeback may leave local-space flags stale; source-level finding, not runtime-reproduced.
