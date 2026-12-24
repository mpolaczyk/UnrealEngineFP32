# S15 — Animation checkpoint

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S15 — Animation checkpoint.** Run `Engine\Source\Programs\AnimationPoseBenchmark\build.ps1` per its README. Verify which Git revision it actually compares, distinguish live vs explicit native exports, and check stock/default results. Exercise sequence → graph → skeletal output with ACL and a fallback case in a matching build. Record correctness separately from timings; a kernel benchmark alone does not test graph integration.
  - Deferred: the frozen benchmark script references unavailable revision `9327eb956` in this checkout; the S15 checkpoint was owner-confirmed without supplied case details.
