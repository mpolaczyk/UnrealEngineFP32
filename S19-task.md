# S19 — Integration bounds

[FP32 migration](FP32-Migration.md) · Chaos and engine interface — use UE_FP32_CHAOS

- [x] **S19 — Integration bounds.** In `PBDRigidsEvolutionGBF.cpp` cover both the original migration and follow-up cast fix. Gate bounds and velocity inflation arithmetic as a unit. Check stationary and moving bodies against each reference, including the precision of intermediates.
