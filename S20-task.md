# S20 — Physics interface

[FP32 migration](FP32-Migration.md) · Chaos and engine interface — use UE_FP32_CHAOS

- [x] **S20 — Physics interface.** In `PhysicsCore\Private\ChaosEngineInterface.cpp` restore stock radial force and impulse intermediates when off. Preserve migrated arithmetic when on. Check both operations, including zero distance and falloff behavior.
