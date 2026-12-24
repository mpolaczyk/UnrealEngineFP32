# S23 — Matrix validation

[FP32 migration](FP32-Migration.md) · Release checks for the switch

- [x] **S23 — Matrix validation.** Exercise all four rows with targeted UBT builds for affected Engine, ACLPlugin, ChaosCore, Chaos and PhysicsCore consumers and their ISPC dependencies. Verify actual dispatch and layouts, not just macro values. Repeat default after stock to catch stale generated output. Record commands and failures per row; request owner-run builds if a full target is required.
