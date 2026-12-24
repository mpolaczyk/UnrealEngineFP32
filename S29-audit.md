# S29 - Compatibility boundaries and task split

## Scope and method

Read-only compatibility audit for animation and physics assets, archives, versioning and replication. Historical comparison: worktree against S24 (`5c607b254d3db451bb164f3b8572f3d5d3c61f72`). Prior reports read first:

- `Engine\Intermediate\FP32Tests\S25-audit.md`
- `Engine\Intermediate\FP32Tests\S26-audit.md`
- `Engine\Intermediate\FP32Tests\S27-audit.md`
- `Engine\Intermediate\FP32Tests\S28-audit.md`

No engine source, configuration or assets were modified or resaved. No build or runtime test was run.

## Executive result

The repository already contains two important compatibility patterns:

- Existing animation raw keys are explicitly float-backed: `FRawAnimSequenceTrack` stores `FVector3f` position/scale and `FQuat4f` rotation arrays (`Engine/Source/Runtime/Engine/Public/Animation/AnimTypes.h:852-867`). Its bulk serializer validates the release custom version before raw-track serialization (`AnimTypes.h:889-919`).
- Chaos particle data already separates wire compatibility from native storage: rigid particle positions remain precision-selected, while quaternion and previous velocity arrays already use float storage and legacy archives convert old double values through explicit temporary arrays (`PBDRigidParticles.h:223-270`). The custom version is `FUE5ReleaseStreamObjectVersion::SinglePrecisonParticleDataPT` (`PBDRigidParticles.h:229-232`).

The safe compatibility rule is to preserve existing archive, DDC and wire formats. Runtime precision switches must convert at typed boundaries; they must not reinterpret or bulk-serialize native-width memory as the existing wire format.

## Animation compatibility

### Raw and compressed animation assets

`FRawAnimSequenceTrack` is already float-width for position, rotation and scale keys. The explicit `FVector3f`/`FQuat4f` arrays and `BulkSerialize` path establish an existing on-disk format (`AnimTypes.h:857-874`). The custom-version gate preserves compatibility for older raw animation serialization (`AnimTypes.h:899-919`).

`UAnimSequence::Serialize` explicitly registers framework and UE 5 custom versions before its normal property serialization (`AnimSequence.cpp:637-645`). Editor-only raw data is serialized separately and can be removed while cooking; cooked/compressed data is not the native pose storage format (`AnimSequence.cpp:691-711`).

`FCompressedAnimSequence` stores track maps, curve names and byte streams plus a codec-selected `ICompressedAnimData` structure (`AnimCompressionTypes.h:772-811`). `SerializeCompressedData` serializes codec-independent metadata and byte counts first, then loads or writes codec byte streams according to custom-version and bulk-data rules (`AnimCompressionTypes.cpp:1477-1535`).

Compatibility conclusion:

- Do not change `FRawAnimSequenceTrack`, compressed track maps, curve names, compressed byte-stream layout or codec payload semantics.
- `FNativeFP32Pose` and `AnimBP3f` are runtime/decompression representations, not new asset formats.
- ACL/native output must remain reconstructable from the same compressed payload; native support changes decoding and scratch storage, not the asset bytes.
- A future Core switch must not turn raw track conversion helpers into alias-dependent conversions. Keep `FVector3f` and `FQuat4f` explicit.

### ACL and codec fallback

S26 found ACL advertises `AnimBP3f` and writes `FTransform3f*`, while unsupported and legacy codecs retain `AnimBP`/`FCompactPose` fallback. S29 confirms that this is already a typed runtime format boundary, not an archive format change:

- The codec decides supported pose format and writer.
- ACL native writer receives `FTransform3f` atoms.
- A fallback copyback or stock decoder must remain available.
- Existing cooked/compressed assets need no resave or DDC invalidation solely for a native decode switch.

## Chaos and physics compatibility

### Particle and archive formats

`TPBDRigidParticles<T,d>::Serialize` serializes the precision-selected `MP` position array, then uses the UE5 release custom version to choose float or legacy double storage for `MQ`, `MPreV`, and `MPreW` (`PBDRigidParticles.h:223-270`). New-format data writes float arrays directly; old-format data creates explicit double temporaries, serializes them, and converts back to float at load.

This is the correct boundary pattern:

- Archive format remains custom-versioned.
- The runtime `TParticles<T,d>` or future float particle storage does not become the format-definition mechanism.
- Legacy data is widened/narrowed explicitly through typed constructs.
- New data must not conditionally add native-width bytes without a custom-version and load/save branch.

Similar custom-version branches exist for rigid, kinematic and simple geometry particle arrays (`PBDRigidParticles.h:229-232`, `KinematicGeometryParticles.h:70-75`, `SimpleGeometryParticles.h:95-100`).

### Fast struct and migrated state serialization

`FSerializedMultiPhysicsState` owns serialized data as byte entries and a header containing context and body/constraint counts (`SerializedMultiPhysicsState.h:71-115`).

Chaos fast struct serialization can bulk-copy numeric properties based on `FProperty::GetElementSize()` and little-endian numeric properties (`SerializationUtils.cpp:20-62`). This makes runtime struct layout changes a serialization compatibility risk:

- Bulk copy must not be used for a native-width struct unless load/save compatibility and layout versioning are explicit.
- Unversioned tagged struct serialization is not automatically a stable wire format.
- A float runtime implementation must either keep persisted structs in their existing explicit property/layout form or add a versioned conversion wrapper.
- `MigratedStateAsBytes` and solver debug/visualization serialization must be audited rather than assumed layout-neutral.

## Replication and networking

`FRepMovement` is the principal actor motion wire structure. It contains `FVector` location/velocities/acceleration and `FRotator` rotation, plus quantization levels and optional physics fields (`ReplicatedState.h:118-180`). It has a dedicated `NetSerialize` implementation and shared net serializer traits (`ReplicatedState.h:184-186,322-328`).

The net serializer:

- Uses an engine network custom version (`ReplicatedState.cpp:69-71`).
- Quantizes vectors according to location/velocity/acceleration quantization settings (`ReplicatedState.cpp:42-64,94-117,150-156`).
- Quantizes rotation through byte/short/long rotator encodings (`ReplicatedState.cpp:97-109`).
- Does not derive a format change from native C++ float/double storage.

Future Core float alias changes must not alter the existing quantized wire contract accidentally. Location, velocity and acceleration should be converted through explicit `FVector3d`/`FVector3f` boundaries and then serialized using the existing quantization functions. Keep the bit layouts and network custom-version gates unchanged unless there is a separate owner-approved wire-format version.

The Iris `FRepMovementNetSerializer` is a compatibility consumer of the same fields and server-frame/handle behavior (`RepMovementNetSerializer.h:9-21`, `RepMovementNetSerializer.cpp:870-879`). It must be tested against the same quantization profiles in stock and migrated modes.

## Confirmed compatibility findings

1. Existing animation raw keys are already float-width, so native runtime pose switches do not require asset resaves.
2. Existing compressed animation byte streams and codec identity are the stable asset interface; native `FTransform3f` output is a runtime-only view.
3. Chaos rigid-particle serialization already demonstrates the required custom-version conversion pattern.
4. `FRepMovement` and Iris serializers quantize and version movement independently of C++ native storage; keep these formats stable.
5. Fast struct/bulk serialization can become unsafe if native struct widths replace persisted property widths without conversion and versioning.
6. Reflection and Blueprint assets are at risk from a global Core alias switch because default pin/property types are coupled to UHT and `FDoubleProperty` assumptions (S28).
7. S27 remains a confirmed blocker for any C++/ISPC solver-body transfer because C++ `FSolverBody::FState` and ISPC `FSolverBody` layouts are not proven equal.

## Consolidated implementation backlog

The following tasks start at S30. Each task is implementation-scoped and ends with one acceptance check.

### S30 — Add a precision-selected Chaos real policy

Add opt-in `UE_FP32_CHAOS_REAL=0` under the existing master/Chaos policy. Select explicit `FRealSingle` or `FRealDouble` through typed aliases, leaving global Core aliases double.  
**Acceptance:** stock and Chaos-float-only preprocess and compile with clean dependency/ISPC output; all explicit float/double overload identities remain distinct.

### S31 — Prove a typed Chaos AABB boundary

Add a precision-explicit AABB/transform conversion root and static layout assertions for `TAABB<FRealDouble,3>`, `TAABB<FRealSingle,3>`, Engine transforms and the ISPC structs.  
**Acceptance:** the Chaos AABB benchmark passes double reference, raw float, conservative float and mixed transformed-bounds cases for rotated/scaled/translated inputs in both stock and Chaos-float-only modes.

### S32 — Preserve particle archive formats

Partition runtime particle precision from `TPBDRigidParticles` archive serialization. Extend existing custom-version branches rather than writing native-width arrays directly. Preserve old and new float fields and explicit typed double fallback.  
**Acceptance:** round-trip old and new particle archives with no asset resave; loaded values match explicit typed conversion and no bulk native-width reinterpretation occurs.

### S33 — Make broad phase precision-consistent

Precision-select bounds and broad-phase trees at the broad-phase root. Centralize Engine/Chaos typed conversion for all bounds, inflation, queries and overlap visitors.  
**Acceptance:** a representative overlap/raycast/collision set matches the S24 behavior within the measured S24 tolerance in stock and Chaos-float-only modes, with no implicit double detour in the float tree.

### S34 — Define and verify the solver ABI

Create a precision-explicit C++ solver-state POD and matching ISPC layout, with static `sizeof`, `alignof` and `offsetof` assertions. Remove or guard any inactive body transfer until the layouts prove identical.  
**Acceptance:** dynamic/dynamic and dynamic/kinematic representative collisions produce matching offsets and results across stock, default and Chaos-float-only builds; every SIMD target agrees.

### S35 — Eliminate avoidable animation decode copies

Keep existing compressed assets and codecs unchanged. Make native ACL decoding write once into native atoms, and keep stock `FTransform` decoding available as fallback.  
**Acceptance:** native and fallback decode additive, identity, root, reference-pose and unsupported-codec cases to equivalent poses for stock and animation-only modes.

### S36 — Reuse native graph pose scratch storage

Replace per-node/per-source native pose allocation and redundant copyback at graph blend boundaries with context-owned reusable native scratch poses. Preserve required compact-pose synchronization.  
**Acceptance:** graph blend and normalization produce the S24 native/stock results, and native allocation/copy-count instrumentation shows no per-source/per-node unnecessary conversion in the supported native path.

### S37 — Establish a native skeletal evaluation boundary

Keep `FCompactPose` compatibility but add a typed native component-space evaluation boundary that copybacks only to consumers that require `FTransform`. Remove stale native pose flags and preserve required-bone diagnostics.  
**Acceptance:** sequence-to-graph-to-skeletal output matches stock and S24 cases for required and non-required bones, and no native path reads unwritten non-required storage.

### S38 — Preserve animation archive and DDC formats

Keep raw track fields, custom versions, codec metadata, compressed byte streams and DDC keys semantically unchanged. Add native decode support only behind existing codec support checks.  
**Acceptance:** existing cooked assets, DDC entries and older custom-version raw tracks load without resave or cache invalidation; stock and native modes reproduce the same decoded pose.

### S39 — Introduce a coherent Core math alias family

Add `UE_FP32_CORE_MATH=1` support only after physics compatibility. Define one shared scalar and use it for the complete default alias family, while leaving all explicit `*f` and `*d` types unchanged.  
**Acceptance:** stock/Core-float clean builds compile every default/explicit vector, quaternion, matrix, plane, transform, bounds, rotator and ray family with no duplicate overload or layout fallback.

### S40 — Update UHT and Blueprint boundaries without changing pins

Make UHT, `NoExportTypes.h`, `FLargeWorldCoordinatesReal`, property types and make/break nodes consume the selected Core family while preserving existing script pin identities and typed conversion.  
**Acceptance:** representative existing Blueprints and assets load and round-trip in Core-float mode without resave; generated property sizes and pin types match C++ layouts.

### S41 — Stabilize replication and movement wire formats

Centralize `FRepMovement` location/velocity/acceleration/rotation conversion at Engine/physics boundaries. Preserve quantization levels, network custom-version gates and Iris serializer behavior.  
**Acceptance:** stock and migrated builds exchange identical existing replicated bit layouts for location, velocity, acceleration and rotation across quantization profiles, including no-physics and physics cases.

### S42 — Add mode-matrix and rollback verification

Build and run only targeted affected modules in Stock, Animation-only, Chaos-only and Default modes. Keep all matrix rows reproducible and restore default settings after tests.  
**Acceptance:** all four rows use matching C++/ISPC policy and dependency output, stale generated output is absent, and reverting to default after stock is bit/layout consistent.

### S43 — Add compatibility smoke coverage without asset conversion

Load representative existing animation, skeletal mesh, Chaos, blueprint and actor assets in migrated modes. Do not resave or rewrite assets.  
**Acceptance:** load succeeds, serialized values match typed boundary conversions, no native-width reinterpretation or format rewrite is observed, and owner-run rollback/stock comparisons pass.

## Task ordering rationale

S30-S34 establish a stable Chaos runtime and archive/ABI boundary. S35-S38 migrate animation decoding and graph storage without changing asset formats. S39-S40 are gated on both because a Core switch changes overload and reflection identities. S41-S43 preserve networking, matrix rollback and existing content. Assets remain format-preserving; format changes are not prerequisites.

## Changed files

- Added: `Engine\Intermediate\FP32Tests\S29-audit.md`
- Updated only the S29 status in: `FP32-Migration.md`

No engine source, configuration or asset was changed or resaved.

## Exact commands and results

Read-only commands used:

```powershell
Set-Location 'G:\EpicGames\UnrealEngineFP32'

git --no-pager status --short
git --no-pager status --short --branch
git --no-pager diff --stat
git --no-pager diff -- FP32-Migration.md
git --no-pager diff --name-only
git --no-pager diff --name-status 5c607b254d3db451bb164f3b8572f3d5d3c61f72 --
git --no-pager diff --stat 5c607b254d3db451bb164f3b8572f3d5d3c61f72 --
git --no-pager log --oneline 57158df66100894d30bfab1ef1050c8ca62b4707..ab2ee53f2f568427276cded7246904e6f3ea3f7e

# S29 focused searches
rg -n "Serialize\(FChaosArchive|CustomVer|SinglePrecisonParticleDataPT" `
  Engine/Source/Runtime/Experimental/Chaos/Public/Chaos/PBDRigidParticles.h
rg -n "FastStructSerialize|SerializeProperty|CanBulkSerialize" `
  Engine/Source/Runtime/Experimental/Chaos/Private/Chaos/Serialization/SerializationUtils.cpp
rg -n "FRawAnimSequenceTrack|FVector3f|FQuat4f|RawAnimSequenceTrackSerializer" `
  Engine/Source/Runtime/Engine/Public/Animation/AnimTypes.h
rg -n "SerializeCompressedData|CompressedByteStream|CompressedTrackToSkeletonMapTable" `
  Engine/Source/Runtime/Engine/Private/Animation/AnimCompressionTypes.cpp `
  Engine/Source/Runtime/Engine/Public/Animation/AnimCompressionTypes.h
rg -n "struct FRepMovement|NetSerialize|SerializeQuantizedVector|QuantizationLevel" `
  Engine/Source/Runtime/Engine/Classes/Engine/ReplicatedState.h `
  Engine/Source/Runtime/Engine/Private/Engine/ReplicatedState.cpp
```

The relevant worktree diff is limited to `FP32-Migration.md`; S25-S28 audit reports are already present. No source, configuration or asset conflict was found in the scoped S29 paths. No build command or engine build script was run.

## Mode and blocker result

Modes exercised: source-level audit only; no binaries were built.

- Stock and S24 format assumptions remain unchanged.
- **Confirmed blocker:** C++/ISPC solver layout mismatch must be resolved before any persisted/native solver layout change.
- **Confirmed blocker:** bulk or unversioned Chaos struct serialization can expose native-width layout changes.
- **Confirmed blocker:** Core float alias changes require UHT, Blueprint and reflection compatibility work.
- **Confirmed compatibility constraint:** animation and movement network formats can remain unchanged through typed runtime boundaries.

## Result

**Done.** S29 defines compatibility boundaries and consolidates S25-S29 findings into a numbered S30-S43 implementation backlog. Existing asset and wire formats remain unchanged; the report and migration status are ready for owner review.
