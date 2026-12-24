# S26 - Animation Alias Map

## Scope and method

Read-only audit of the animation FP32 path. Historical comparison: worktree against S24 (`5c607b254d3db451bb164f3b8572f3d5d3c61f72`). No source, configuration, asset, or intermediate build output was changed for this audit.

Prior report read first: `Engine\Intermediate\FP32Tests\S25-audit.md`.

## Executive result

The current implementation already has a separate native pose format rather than changing `FTransform` globally. `FCompactPose` remains an array of double-backed `FTransform` atoms, while `FNativeFP32Pose` owns a `TArray<FTransform3f>` under `UE::Anim::Private`: `BonePose.h:347-350`; `NativeFP32Pose.h:20-62`.

The switch is therefore a dual-storage A/B path, not a native-replacement path. It is usable now while `FTransform` remains double, but it still copies and synchronizes both pose families at several boundaries. Its main removable costs are unnecessary `FTransform`/`FTransform3f` conversions around sequence extraction, blending and skeletal evaluation. It must keep compact-pose storage and copy-back paths until `FTransform` itself becomes precision-selected or component APIs are redesigned around a native-only pose family.

ACL is the codec-side native entry point. The ACL codecs expose `AnimBP3f`, allocate no separate codec asset format, and write directly into `FTransform3f` through a dedicated track writer. Other codecs and modes without `AnimBP3f` fallback to `FCompactPose`/`FTransform` decompression.

## Alias and format map

| Symbol | Current storage or meaning | Precision boundary |
|---|---|---|
| `FCompactPose` | `FBaseCompactPose<FAnimStackAllocator>`, backed by `FTransform` atoms | double-backed public pose storage |
| `FTransform` | current Engine transform alias | remains double while global Core aliases stay double |
| `FTransform3f` | explicit float transform alias | native FP32 animation storage |
| `FNativeFP32Pose` | `TArray<FTransform3f> Transforms` | contiguous native FP32 transform array |
| `EAnimationPoseFormatType::AnimBP` | `FCompactPose`/`FTransform` | stock compact-pose codec format |
| `EAnimationPoseFormatType::AnimBP3f` | raw `FTransform3f*` | native pose codec format |
| `FAnimPoseDecompressionData` | format-tagged raw pose buffer | distinguishes `FTransform*` and `FTransform3f*` |

Evidence: `BonePose.h:347-350`; `NativeFP32Pose.h:20-62`; `AnimEnums.h:82-99`; `AnimBoneDecompressionData.h:24-42,89-105`.

## Compact pose and native pose ownership

`FPoseContext` contains both `Pose` and `NativePose` when `UE_FP32_ANIMATION` is enabled. Its reset methods initialize and reset both representations: `AnimNodeBase.h:353-429`.

`FAnimationPoseData` points at `FPoseContext::NativePose` for pose-context construction, but points at no native pose for slot-pose contexts or legacy constructor paths: `AnimationPoseData.cpp:9-29,43-64`. Native operations are therefore guarded by `TryGetNativePose()`; no native pose means the implementation follows the stock compact-pose path.

`FNativeFP32Pose` owns exactly one `TArray<FTransform3f>` allocation. It grows/resizes on `SetNumUninitialized`, `Reserve`, and temporary pose construction. It has no separate rotation, translation or scale arrays.

## ACL decompression path

ACL exposes native decompression through `AnimBP3f`:

- ACL implementations add `AnimBP3f` to `SupportsPoseFormat` and map the format to `DecompressPose_AnimBP3f`.
- `DecompressPose_AnimBPImpl` uses `TransformType` to build a typed `TArrayView` over the format-tagged raw buffer.
- `FUEOutputWriter3f` writes ACL float quaternions/vectors directly to `FTransform3f`.
- Bind-pose/strip fallback reads double-backed `FTransform` bind poses and converts ACL default values into the float output.

Evidence: `ACLDecompressionImpl.h:174-215`; `ACLDecompressionImpl.h:482-539`; `AnimBoneCompressionCodec_ACLBase.h:113-188`; `AnimBoneCompressionCodec_ACL.cpp:68-87,131-137`.

The native `FNativeFP32Pose` path is reached only after the codec confirms support:

1. `AnimationDecompression.cpp` creates a native pose sized to compact bones.
2. It initializes additive identity or compact reference pose.
3. `DecompressPose3f` checks `AnimBP3f` support and calls the codec with a raw `FTransform3f*`.
4. ACL writes native atoms.
5. `NativePose.CopyToCompactPose(OutPose)` synchronizes back to `FCompactPose`.

Evidence: `AnimationDecompression.cpp:208-234`; `NativeFP32Pose.cpp:121-138`.

## Sequence and graph path

Sequence playback evaluates into `FAnimationPoseData(Output)` and then synchronizes native pose content from `Output.Pose` after sequence extraction: `AnimNode_SequencePlayer.cpp:138-148`.

This sequence synchronization is a copy: `FNativeFP32Pose::CopyFromCompactPose` resizes if needed and converts each `FTransform` to `FTransform3f`: `NativeFP32Pose.cpp:67-79`. For sequences that already decode natively, the later copy from compact pose may duplicate data instead of preserving native output.

Local/component conversion is also dual-represented:

- Component-to-local moves native storage, converts native transforms to local, and copies native values back into compact pose.
- Local-to-component moves native storage, converts native transforms to component space, and copies native values back into compact pose.

Evidence: `AnimNodeSpaceConversions.cpp:38-52,104-110`; `NativeFP32Pose.cpp:95-119`.

## Blending path

For native-capable graph contexts, blending allocates `TArray<FNativeFP32Pose> NativeSources` sized to the source pose count, copies every `FCompactPose` source to `FTransform3f`, overwrites/accumulates native poses, normalizes native rotations, and copies the result back to `FCompactPose`: `AnimationRuntime.cpp:350-382,418-440`.

Two-source blending creates a source native copy and performs native overwrite/accumulate/normalization before copy-back: `AnimationRuntime.cpp:553-565`.

Additive accumulation also has a dual path:

- Mesh-space rotation additive updates compact pose first, then copies the compact result back into native storage.
- Local additive creates a native source copy and performs native accumulation before copy-back.

Evidence: `AnimationRuntime.cpp:1260-1301`.

These are confirmed avoidable copies once native pose data is produced and consumed consistently. They cannot be eliminated while a downstream graph or evaluation API requires `FCompactPose`, unless native and compact pose ownership are unified or a precision-selected view is introduced.

## Skeletal evaluation path

At skeletal finalization, the engine fills double-backed component-space transforms, copies all bone atoms to `TArray<FTransform3f>`, runs the float overload of `FillComponentSpaceTransforms`, and converts component-space float results back to `FTransform`: `SkeletalMeshComponent.cpp:2591-2607`.

The float overload exists in `USkinnedAsset` and performs hierarchy multiplication with `FTransform3f`: `SkinnedAsset.h:235-236`; `SkinnedAsset.cpp:554-574`.

This is the largest confirmed removeable/convertible evaluator copy only if the downstream consumer remains float. With the current output arrays and render/physics boundaries still double-backed, it cannot be replaced wholesale; it is a guarded A/B native evaluator and must remain synchronized.

## `SkinnedAsset.h` overload collision

`USkinnedAsset` explicitly overloads `FillComponentSpaceTransforms` for `TArray<FTransform>` and `TArray<FTransform3f>`: `Engine/SkinnedAsset.h:235-236`.

This is currently safe only because the overload signatures differ on all input/output array element types. Collision risk is real when:

- `FTransform` later aliases or becomes a selected family that is indistinguishable from `FTransform3f`.
- A template helper accepts `TArray<FTransform>` and `TArray<FTransform3f>` without explicit overload constraints.
- Callers pass mixed views or raw pointers rather than typed arrays.
- Implicit conversion constructors or `TArrayView` overloads make the typed overload ambiguous.

The implementation must preserve explicit `FTransform3f` and `FTransform3d` meanings. It should not overload by only a precision macro or silently reinterpret storage. When Core aliases switch later, `FTransform` should remain a coherence-selected alias while `FTransform3f` stays explicit and overload resolution should be audited in every caller.

## Codec fallback requirements

The fallback contract is:

- `UE_FP32_ANIMATION=0`: no native format declarations or native pose storage. `AnimBP` remains the only stock codec format.
- `UE_FP32_ANIMATION=1`: native formats are compiled, and ACL codecs advertise `AnimBP3f`.
- If a codec advertises only `AnimBP`, native decompression must fall back to the existing compact-pose codec and copy native state from compact pose only where a native graph context requires it.
- Legacy engine codecs explicitly return only `AnimBP`; they must remain compatible stock fallbacks: `AnimCompress.cpp:708-712,730-733`.
- Mixed ACL and non-ACL sequences in one build must not assume codec support; support is runtime per codec.

The fallback must also preserve additive identity and bind-pose stripping. Native decompression initializes from identity/ref-pose before writing; if native support is unavailable, existing compact-pose behavior must remain unchanged.

## Confirmed blockers

1. `FCompactPose` and `FNativeFP32Pose` coexist; native poses are synchronized back to compact storage at sequence, graph and skeletal boundaries.
2. Blending allocates one native source pose per source pose and converts from compact storage, duplicating pose arrays.
3. Skeletal evaluation copies bone-local transforms to native storage and component-space native results back to double-backed output.
4. Graph local/component conversions perform native and compact pose conversion plus native hierarchical conversion.
5. `FTransform` remains double and explicit `FTransform3f` overloads coexist, so a future global alias switch risks overload collision.
6. Native ACL support is codec-dependent; legacy or unsupported codecs require stock fallback.
7. ACL native output uses raw `FTransform3f*` and format-tagged decompression data. Layout or reinterpretation mismatches can become ABI bugs even if C++ type checks compile.

## Hypotheses, not yet verified

- Native ACL decompression can reduce decompression allocation and conversion costs enough to remove current copy-back work in a complete native graph.
- Native source pose arrays may be reused across graph nodes instead of allocating one native pose per blend source.
- A native-only skeletal evaluation path can avoid float-to-double copyback until explicit component/render/physics boundaries.
- Global `FTransform` switching would expose overload ambiguity beyond `USkinnedAsset::FillComponentSpaceTransforms`.

No build or runtime verification was performed, as prohibited for S26.

## What can be removed while `FTransform` stays double

Confirmed small reductions:

- Remove native/skeletal copyback where no compact-pose consumer exists, without changing `FCompactPose` itself.
- Remove redundant native allocation/copy in graph nodes that already contain native pose state.
- Reuse native source scratch poses across repeated blend operations where lifetime is proven safe.
- Make ACL output native directly once and keep compact-pose output only as an explicit compatibility result.
- Add typed overload guards and static size/alignment assertions beside native/compact conversion boundaries.

These changes remain layout-neutral and do not require changing `FTransform` or `FCompactPose`.

## What must wait

- Removing `FCompactPose` from the general graph API.
- Eliminating compact/native synchronization for every graph node.
- Removing explicit float/double overload pairs in `USkinnedAsset`.
- Making native skeletal evaluation the only component-space path.
- Changing archive or codec wire formats.

These wait until `FTransform` is coherence-selected or the graph/storage API is redesigned around a precision-explicit pose family.

## Small proposed fixes

1. Split native pose allocation from native pose synchronization. Use native pose as the result and only convert back to compact at explicit legacy consumers.
2. Replace per-source native `TArray` allocation in blends with reusable scratch pose storage sized once per graph context.
3. Preserve codec fallback as a two-phase contract: confirm `AnimBP3f` support, decode native, otherwise decode `AnimBP` stock and copy once.
4. Keep `FCompactPose` and `FNativeFP32Pose` explicit, but gate graph propagation of native state rather than copying it at every sequence/space-conversion boundary.
5. Add static assertions for `sizeof(FTransform)`, `sizeof(FTransform3f)`, `alignof` and `FTransform3f` array base offsets before raw ACL writes.
6. Audit overloads when `FTransform` becomes precision-selected; preserve explicit `FTransform3f`/`FTransform3d` overload identities.

## Verification commands

No build or runtime verification was run for this audit.

```powershell
$UE='G:\EpicGames\UnrealEngineFP32'
$S24='5c607b254d3db451bb164f3b8572f3d5d3c61f72'

# Compare animation and ACL implementation against S24.
git -C $UE --no-pager diff $S24 -- `
  Engine/Source/Runtime/Engine/Classes/Animation `
  Engine/Source/Runtime/Engine/Classes/Engine/SkinnedAsset.h `
  Engine/Source/Runtime/Engine/Private/Animation `
  Engine/Source/Runtime/Engine/Private/SkinnedAsset.cpp `
  Engine/Source/Runtime/Engine/Public/Animation `
  Engine/Plugins/Animation/ACLPlugin

# Future implementation acceptance checks:
# - stock, animation-only, Chaos-only, and default compile without stale generated output;
# - ACL native and fallback codecs return the same pose for additive/non-additive, root motion,
#   bind-pose stripping and retargeting;
# - native pose allocates once and is reused across graph blend nodes where possible;
# - no conversion or reinterpretation occurs outside explicit FTransform/FTransform3f boundaries;
# - static_assert sizeof/alignof for FTransform, FTransform3f and FNativeFP32Pose storage;
# - overload and ISPC layout checks for USkinnedAsset component-space conversion;
# - owner-run TopDown or equivalent animation workload after implementation, with stock and default
#   compared using the same scene, settings and workload.
```
