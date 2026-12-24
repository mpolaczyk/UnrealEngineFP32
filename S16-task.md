# S16 — Bounds kernels

[FP32 migration](FP32-Migration.md) · Chaos and engine interface — use UE_FP32_CHAOS

- [x] **S16 — Bounds kernels.** In `ChaosCore\Private\Chaos\AABB.ispc` compare the first experiment and later mixed transforms. Restore stock arithmetic for original exports when off; keep raw on-mode behavior and standalone benchmark exports. Compile both modes and compare transformed bounds for rotated/scaled inputs.
