# S48 - Animation Compatibility

## Result

**Passed.** S48 verification completed with the existing stock/native animation fixtures plus a transient in-memory ACL clip.

No asset resave, cache invalidation, packaging, benchmark, editor startup, or S49 work was performed. The transient ACL fixture used existing raw data and ACL compression settings in memory; it did not modify the animation asset or DDC cache.

## Verified evidence

### Raw-track custom versions

`FRawAnimSequenceTrack` stores explicit float key arrays:

- `PosKeys`: `TArray<FVector3f>`
- `RotKeys`: `TArray<FQuat4f>`
- `ScaleKeys`: `TArray<FVector3f>`
- `SingleKeySize`: `sizeof(FVector3f) + sizeof(FQuat4f) + sizeof(FVector3f>`

Evidence: `Engine/Source/Runtime/Engine/Public/Animation/AnimTypes.h:852-926`.

Its archive gate requires `FUE5ReleaseStreamObjectVersion::RawAnimSequenceTrackSerializer` at custom-version 39. Pre-bulk custom versions do not consume bytes, while version 39 round-trips position, rotation and scale arrays through bulk serialization.

Existing fixture evidence:

- `MM_Death_Back_01`: custom version 68, bulk threshold 39, 34 keys, 1384 serialized bytes.
- The same fixture failed only its ACL codec-class check: it is not an ACL-compressed clip.

The raw-track optional asset fixture remains in `System.Animation.NativeFP32Clip`.

### ACL metadata and fallback

ACL codecs advertise and implement `AnimBP3f`, and native mapping validation rejects invalid track, atom and scale mappings before writes.

Evidence:

- `Engine/Plugins/Animation/ACLPlugin/Source/ACLPlugin/Classes/AnimBoneCompressionCodec_ACLBase.h`
- `Engine/Plugins/Animation/ACLPlugin/Source/ACLPlugin/Public/ACLDecompressionImpl.h`
- `Engine/Plugins/Animation/ACLPlugin/Source/ACLPlugin/Private/Tests/ACLDecompressionFallbackTests.cpp`

`System.Animation.ACLDecompressionFallback` passed:

- ACL native format advertisement passed.
- Invalid native mappings were rejected.
- Clips without scale accepted only compatible scale mappings.
- Unsupported native formats remained stock-compatible.

### Transient ACL compressed bytes and stock/native parity

No existing ACL-compressed project clip was found in the tested fixture candidates. The transient fixture therefore creates an in-memory `UAnimBoneCompressionSettings` with `UAnimBoneCompressionCodec_ACL`, compresses the existing `MM_Idle` raw model, and keeps the resulting bytes and codec entirely transient.

Test: `System.Animation.NativeFP32Clip.TransientACL`

Runtime evidence:

- Codec: `AnimBoneCompressionCodec_ACL`
- Tracks: 89
- Compressed bytes: 33605
- Compressed-byte CRC32: `a4174bbd`
- DDC key: `00ae2586f6ce96f31c0517b159796f400b32b350`
- Raw track count: 228 keys
- Raw single-key width: 40 bytes
- Stock and native ACL decoding agreed at 0, midpoint and duration.
- Compressed-byte content was unchanged after stock/native decoding.
- The sequence DDC key was unchanged.

The fixture is implemented in `Engine/Plugins/Animation/ACLPlugin/Source/ACLPlugin/Private/Tests/ACLDecompressionFallbackTests.cpp`.

### Pose lifetime and native layout

`System.Animation.NativeFP32PoseLifetime` passed in the final run.

This verifies native pose lifetime, copy/assignment, additive initialization, blend scratch reuse and legacy/native synchronization covered by the fixture.

### Linked build fix

`FNativeFP32Pose.h` now exports `ResetToRefPose` and `ResetToAdditiveIdentity` with `ENGINE_API`, allowing the linked TopDownEditor build to resolve the class methods.

Evidence: `Engine/Source/Runtime/Engine/Public/Animation/NativeFP32Pose.h:72-73`.

## Final automation run

TopDownEditor was linked incrementally and three automation tests ran in a normal editor process with `-NullRHI` and `-NoAnalytics`:

- `System.Animation.ACLDecompressionFallback`: Success
- `System.Animation.NativeFP32Clip.TransientACL`: Success
- `System.Animation.NativeFP32PoseLifetime`: Success
- Queue result: 3 tests performed, 0 failures

The transient fixture's `FMemMark` is required because ACL decompression allocates from the frame stack.

## Gaps and exclusions

- No existing project clip was identified as an ACL-compressed asset; the passing parity evidence uses a transient ACL compression of existing raw `MM_Idle` data.
- `MM_Death_Back_01` is documented only as raw-track evidence and is not an ACL codec fixture.
- No stock and native build pair was compiled under separate `UE_FP32_ANIMATION` policies.
- No DDC cache was invalidated, populated, cleaned or rewritten.
- No asset was saved or resaved.
- No packaging or benchmark timing was run.
- No S49 work was performed.
