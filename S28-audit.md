# S28 - Global Alias and Reflection Dependencies

## Scope and method

Read-only audit of the Core math alias family and reflection/LWC dependencies. Historical comparison: worktree against S24 (`5c607b254d3db451bb164f3b8572f3d5d3c61f72`), after reading S25-S27 reports. No build, source, configuration, asset, or intermediate build output was changed for this audit.

Prior reports read first:

- `Engine\Intermediate\FP32Tests\S25-audit.md`
- `Engine\Intermediate\FP32Tests\S26-audit.md`
- `Engine\Intermediate\FP32Tests\S27-audit.md`

## Executive result

Global Core math is currently an explicit double alias family. `MathFwd.h:48-59` selects `double` for `FVector`, `FVector2D`, `FVector4`, `FQuat`, `FMatrix`, `FPlane`, `FTransform`, `FSphere`, `FBox`, `FBox2D`, `FRotator`, and `FRay`. `MathFwd.h:61-84` simultaneously defines explicit `*d` and `*f` variants.

The forward declarations are broad but coherent in source today: the default aliases and explicit `*d` aliases are identical instantiations, while `*f` aliases are separate float instantiations. The main implementation issue is that every LWC declaration currently fixes component type to `double` in `UE_DECLARE_LWC_TYPE_3`/`UE_DECLARE_LWC_TYPE_EX` (`LargeWorldCoordinates.h:7-28`) instead of selecting a shared Core-Math scalar. Changing individual aliases would create a mixed family and overload ambiguity.

The existing switch must remain a single family-level choice:

- Stock/default Core mode: unqualified aliases use `double`.
- Opt-in Core float mode: unqualified aliases use `float`.
- Explicit `*f` aliases always use `float`.
- Explicit `*d` aliases always use `double`.
- Explicit `FTransform3f`/`FTransform3d`, `FVector3f`/`FVector3d`, quaternion, plane, matrix, bounds and related names keep their meanings.

This audit found no safe independent switch of only `FVector`, only `FTransform`, or only a bounds type. That would leave conversions and overload resolution mixed while reflection and generated data remain selected elsewhere.

## Alias-family map

| Family | Default alias | Explicit variants | Evidence |
|---|---|---|---|
| Vector 2/3/4 | `FVector2D`, `FVector`, `FVector4` | `FVector2f/FVector2d`, `FVector3f/FVector3d`, `FVector4f/FVector4d` | `MathFwd.h:49-50,61-63,74-76` |
| Quaternion | `FQuat` | `FQuat4f`, `FQuat4d` | `MathFwd.h:51,64,77` |
| Matrix | `FMatrix` | `FMatrix44f`, `FMatrix44d` | `MathFwd.h:52,65,78` |
| Plane | `FPlane` | `FPlane4f`, `FPlane4d` | `MathFwd.h:53,66,79` |
| Transform | `FTransform` | `FTransform3f`, `FTransform3d` | `MathFwd.h:54,67,80` |
| Sphere/ray/box | `FSphere`, `FRay`, `FBox`, `FBox2D` | `FSphere3f/3d`, `FRay3f/3d`, `FBox3f/3d`, `FBox2f/2d` | `MathFwd.h:55-59,68-72,81-84` |
| Rotator | `FRotator` | `FRotator3f`, `FRotator3d` | `MathFwd.h:58,71,84` |
| Box-sphere bounds | `FBoxSphereBounds = FBoxSphereBounds3d` | `FBoxSphereBounds3f`, `FBoxSphereBounds3d`; `FCompact...` remains float extent | `MathFwd.h:138-143` |

The family declarations are also emitted by macro-backed LWC declarations:

- `UE_DECLARE_LWC_TYPE(Vector,3)` creates float, double and a component-selected default type (`LargeWorldCoordinates.h:7-28`, `Vector.h` declaration location).
- Vector, plane, quaternion, matrix, transform, sphere, box, ray and rotator headers all use `UE_DECLARE_LWC_TYPE`, including `Transform.h:25`, `Quat.h:1454`, `Plane.h:720`, `Matrix.h:593-596`, `Rotator.h:904`, `Box.h:1015`, `Sphere.h:378`, and `Ray.h:233`.
- The macro currently hardcodes `double` for component-selected defaults. It must receive one shared Core-Math scalar rather than a floating family of independent macros.

## Scalar and bounds consequences

The `FBoxSphereBounds` template has independent origin and extent scalar parameters (`BoxSphereBounds.h:20-28`). This is already not a simple one-scalar family:

- `FBoxSphereBounds3f` uses float for origin, box extent and radius.
- `FBoxSphereBounds3d` uses double for origin, box extent and radius.
- The compact bounds aliases keep float extents mixed with a double origin family.
- The default alias is explicitly double in `MathFwd.h:138-143`.

A global float switch must preserve this distinction. The float Core family is not equivalent to every bounds implementation becoming `FBoxSphereBounds<float,float>` blindly: compact and mixed `Origin/Extent/ExtentType` layouts must be selected deliberately and checked at conversion boundaries.

## Template, overload and specialization risks

Confirmed high-risk areas:

1. If `FVector` aliases `TVector<float>`, overload pairs such as `TVector<float>` and `FVector3f` become duplicate aliases. Generic overload resolution can become ambiguous or fail outright even if explicit source text differs.
2. If `FTransform` aliases `TTransform<float>`, `FTransform` and `FTransform3f` become the same type. Existing overload pairs such as `USkinnedAsset::FillComponentSpaceTransforms(TArray<FTransform>&)` and `(TArray<FTransform3f>&)` become duplicate overloads. This is one of the critical animation blockers identified in S26.
3. If `FQuat`, `FPlane`, `FMatrix`, `FRotator`, or `FVector4` switch, explicit-template constructors and overloads across every math header must be re-audited.
4. Chaos is already mixed: `Chaos::FReal` is double while Engine Core aliases are double. A global Core float switch would make Engine boundaries harder unless `Chaos::FReal`, explicit float/double types and ISPC layouts are updated as separate tasks.
5. `UE_DECLARE_LWC_TYPE` and macros that emit `ispc` forward declarations are compiled by C++ and exposed to generated headers. A conditional component scalar must not alter only C++ declarations; generated ISPC and UBT must see the same scalar family.

Recommended migration pattern: add a precision-selected scalar type to `FP32Config.h` for Core math, for example a compile-time alias such as `UE::Core::FCoreReal`, and use it only to define `FVector`, `FQuat`, `FMatrix`, `FPlane`, `FTransform`, bounds and related defaults. Keep explicit `*f`/`*d` typedefs unchanged and do not use macro-only per-file switches.

No per-function overload should change between stock and float Core modes. API overload identities should remain type-distinct in every mode, or the implementation should compile only a precision-explicit internal family.

## UHT and reflection

The reflection mirror is not just a comment. `NoExportTypes.h:561-608` mirrors float, double and default vector structs, and the same mirror pattern exists for quaternion, plane, ray, rotator, bounds, matrix and transform at `733-755`, `919-975`, `1546-1587`, `1648-1700`, `1746-1800`, and `2098-2150`.

Important details:

- `FVector3f` is `float` and Blueprint-visible; `FVector3d` is `double` and not Blueprint-visible; `FVector` is Blueprint-visible and uses `FLargeWorldCoordinatesReal`.
- The equivalent exposure split exists for `FQuat`, `FPlane`, `FRotator`, `FBox`, `FBoxSphereBounds`, `FMatrix`, and `FTransform`. Float variants are selectively Blueprint-visible; double variants are generally not.
- `NoExportTypes.h` includes the real C++ headers under `#if CPP` and contains mirrored reflection declarations under `#if !CPP` (`NoExportTypes.h:6-30`).
- UHT's LWC scalar property is restricted to `NoExportTypes.h` and currently maps `CppTypeText` to `double` (`UhtLargeWorldCoordinatesRealProperty.cs:14-31,73-75`).
- Runtime casting currently also treats the property as `FDoubleProperty` (`UnrealType.h:2596`) and has dedicated casts/stack/type flags (`ObjectMacros.h:403`, `ObjectGlobals.h:5240`).

The reflection blocker is concrete: switching `FVector` from double to float cannot leave `FLargeWorldCoordinatesReal` as `FDoubleProperty` or C++/generated code will disagree on scalar width and property layout. UHT must select a float property for the float-Core build, or separate the Core-family scalar property from the legacy LWC-real property and keep asset compatibility through explicit conversion.

Duplicate or case-insensitive UHT names are already acknowledged in `NoExportTypes.h`: `FVector2d`/`FVector2D` and `FBox2d`/`FBox2D` have collision notes (`692-708`, `1614-1639`). A global switch must not re-enable those aliases or make UHT infer a second default name.

## Blueprint assumptions

Confirmed assumptions:

- `FVector`, `FTransform`, `FQuat`, `FRotator`, `FPlane`, `FBox`, `FBoxSphereBounds`, `FMatrix`, and `FRay` are BlueprintType or expose native make/break metadata in `NoExportTypes.h`.
- Float variants are used as internal/legacy Blueprint types in several cases; explicit float/double variants do not represent the same script pin.
- Kismet make/break, graph pin rendering and VM property generation consume these reflected definitions, not only C++ aliases.
- Blueprint pins for default `FVector`/`FTransform` would change width and native make/break ABI if the alias alone changes.

A safe implementation should keep the existing Blueprint-facing unqualified pin names stable as pin identity, while converting into explicitly selected native scalar storage at node boundaries. It must not change on-disk script pin identity merely by making a C++ alias float. Existing Blueprint bytecode and native make/break implementations require compatibility tests.

## Blockers for physics and animation

These blockers exist before a global Core switch and are not caused by global reflection:

- Physics: `Chaos::FReal` remains double, with explicit float/double rigid transforms and mixed particle/solver storage. The broad phase and solver/ISPC contracts require layout checks from S25/S27.
- Animation: `FCompactPose` remains double-backed; native pose is `TArray<FTransform3f>`, and graph/skeletal boundaries synchronize both representations. Global `FTransform` switching can collide with `FTransform3f`; codec fallback and copyback paths require preservation, as reported in S26.
- A direct Chaos or animation switch would not become coherent from a Core switch alone. Physics and animation each need independent opt-in switches and boundary conversions.

## Blockers triggered only by global aliases

These dependencies are direct consequences of changing Core default aliases:

- `UE_DECLARE_LWC_TYPE` component scalar selection.
- UHT `FLargeWorldCoordinatesReal` type/width and `FDoubleProperty` runtime assumption.
- `NoExportTypes.h` float/double/default reflection mirrors and generated C++/UHT definitions.
- Blueprint script pins, native make/break nodes, VM op layout and property serialization.
- Default alias overloads and type-identity collisions.
- Kismet and editor pin handling that assumes `FVector`, `FTransform`, `FQuat`, or matrix aliases are the original double-backed types.
- Archive and network boundaries that store or bulk-copy the default structs, even if explicit float/double storage remains stable.

## Coherent proposed alias-family switch

Use an opt-in family switch, not individual aliases:

1. Keep `UE_FP32_CORE_MATH=0` as the stock/default.
2. Require master `UE_FORCE_FP32=1` and valid master/independent overrides.
3. In Core, define one shared scalar such as `UE::Core::FCoreReal` as `float` or `double`.
4. Make unqualified aliases derive from that scalar:
   - vectors, quaternion, matrix, plane, transform, bounds, rotator and ray families;
   - all LWC macro `COMPONENT_TYPE` selections;
   - reflection and UHT scalar selection must consume the same effective mode.
5. Leave explicit `*f` and `*d` aliases fixed and distinct. In float mode, ensure unqualified aliases do not become textual aliases of `*f`; preserve overload signatures or intentionally remove legacy overloads in one implementation task.
6. Partition physics, animation and Core mode switches: Core float must not silently switch Chaos, native animation, or codec dispatch.
7. Centralize Engine/Chaos/Blueprint/asset conversion at explicit boundaries. No byte reinterpretation or implicit narrowing.

Do not change the current `UE_FP32_CORE_MATH` value in this audit or enable it by default.

## Required implementation blockers and acceptance checks

1. Compile stock and Core-float modes from clean UBT/ISPC dependency sets.
2. Static-assert `sizeof`, `alignof`, and field offsets for the complete default/explicit family:
   - `FVector`, `FVector3f`, `FVector3d`;
   - `FQuat`, `FQuat4f`, `FQuat4d`;
   - `FPlane`, `FPlane4f`, `FPlane4d`;
   - `FMatrix`, `FMatrix44f`, `FMatrix44d`;
   - `FTransform`, `FTransform3f`, `FTransform3d`;
   - `FRotator`, `FRotator3f`, `FRotator3d`;
   - `FBox`, `FBox3f`, `FBox3d`;
   - `FBoxSphereBounds` and both explicit variants.
3. Compile UHT for Core float and verify generated property sizes, pin types and make/break implementations.
4. Load representative existing Blueprints and assets without resaving. Verify default properties, transform/rotation/vector pins and script values round-trip through typed conversion boundaries.
5. Rebuild affected Kismet, Engine, CoreUObject, Chaos and ACL/animation consumers. Reject any duplicate-overload or generated-code fallback.
6. Verify stock, Animation-only, Chaos-only and Default matrix behavior remains unchanged when Core float is disabled.
7. Run a later Core-float smoke test only after the scalar property, generated reflection, Kismet and explicit-family overload checks pass.

## Changed files

- Added: `Engine\Intermediate\FP32Tests\S28-audit.md`
- Updated only the S28 status in: `FP32-Migration.md`

No engine source, configuration, asset, or build output was changed.

## Exact commands and results

The following read-only commands were used:

```powershell
$UE='G:\EpicGames\UnrealEngineFP32'
$S24='5c607b254d3db451bb164f3b8572f3d5d3c61f72'

git -C $UE --no-pager status --short --branch
git -C $UE --no-pager diff --stat
git -C $UE --no-pager diff -- FP32-Migration.md
git -C $UE --no-pager diff --name-only $S24
git -C $UE --no-pager diff --name-only $S24 -- `
  Engine/Source/Runtime/Core `
  Engine/Source/Runtime/CoreUObject `
  Engine/Source/Runtime/Engine `
  Engine/Source/Runtime/Experimental/Chaos `
  Engine/Source/Runtime/Experimental/ChaosCore `
  Engine/Source/Runtime/PhysicsCore `
  Engine/Plugins/Animation/ACLPlugin

rg -n "UE_DECLARE_LWC_TYPE|using FVector|using FTransform|using FQuat|using FMatrix|using FPlane|using FRotator|FLargeWorldCoordinatesReal" `
  $UE\Engine\Source\Runtime\Core\Public `
  $UE\Engine\Source\Runtime\CoreUObject\Public\UObject
```

No build command or engine build script was run.

## Mode and blocker result

Modes exercised: source-level audit only; no binaries were built.

Existing stock/S24 layout assumptions remain unchanged. The Core float mode is not ready:

- **Confirmed:** unqualified Core aliases are currently double and explicit float/double families coexist.
- **Confirmed:** UHT currently maps `FLargeWorldCoordinatesReal` to `double`/`FDoubleProperty`.
- **Confirmed:** default math, NoExport reflection, Kismet/Blueprint make/break and LWC macro component types are coupled.
- **Confirmed:** `FTransform`/`FTransform3f` and `FVector`/`FVector3f` can become duplicate types in float mode.
- **Blocked for implementation:** any global alias switch requires UHT, reflection, Blueprint, generated code, archive and mixed-family overload work before enabling `UE_FP32_CORE_MATH=1`.

## Result

**Done.** The S28 audit maps the global alias family and identifies the separate physics/animation blockers versus blockers introduced only by Core-wide aliases. It proposes one coherent Core alias-family switch and concrete acceptance checks. No source or build output was changed.
