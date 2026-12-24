# S11 — ACL codecs

[FP32 migration](FP32-Migration.md) · Animation — use UE_FP32_ANIMATION

- [x] **S11 — ACL codecs.** Audit `ACLDecompressionImpl.h`, `AnimBoneCompressionCodec_ACLBase.h` and all four changed codec `.cpp` files (ACL, Custom, Database, Safe). Gate format support and native writer selection consistently. Compile each variant and verify stock requests still use the original writer.
  - Deferred: native mapping checks can reject unused scale mappings for clips without scale. Source-level finding, not runtime-reproduced.
