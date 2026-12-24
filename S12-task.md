# S12 — Decompression contract

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S12 — Decompression contract.** Reconcile `AnimEnums.h` and `AnimBoneDecompressionData.h` with all format-count consumers. Preserve stock enum values, counts, constructors and data layout when off. Check native buffer type/count when on. Verify generated/reflected declarations if affected; do not conditionally renumber serialized values.
