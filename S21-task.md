# S21 — Chaos checkpoint

[FP32 migration](FP32-Migration.md) · Chaos and engine interface — use UE_FP32_CHAOS

- [x] **S21 — Chaos checkpoint.** Run `Engine\Source\Programs\ChaosAABBBenchmark\build.ps1` and the executable per README. Identify which exports actually exercise the switch. Check numerical deltas and containment against the reference, and run a matching Chaos simulation smoke test. Record raw FP32 deviations; do not add compensation.
