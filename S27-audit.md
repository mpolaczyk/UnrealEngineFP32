# S27 - Physics and animation ABI

## Scope and method

Read-only ABI audit for Chaos solver bodies, Chaos AABBs and animation pose kernels. Historical comparison: worktree against S24 (`5c607b254d3db451bb164f3b8572f3d5d3c61f72`). Prior reports read first: `Engine\Intermediate\FP32Tests\S25-audit.md` and `Engine\Intermediate\FP32Tests\S26-audit.md`. No build, source, configuration, asset or intermediate build output was changed for this audit.

## Executive result

The repository has explicit double and float C++/ISPC families, but it does not yet have a proven cross-language ABI contract. The strongest immediate evidence is layout-positive for float/double AABB and animation transform exports: generated headers preserve separate `FTransform`/`FTransform3f` and `FVector`/`FVector3f` declarations. The main blocker is the Chaos solver boundary: `PBDCollisionSolver.ispc` explicitly says that historical ISPC layouts do not match C++ `FSolverBody`, and the ISPC FP32 branch changes the width of fields that remain public double types in C++.

No unsafe reinterpretation was found in the audited conversion helpers. The AABB and animation conversion helpers construct typed values or convert components explicitly. Raw reads or writes of foreign types would be unsafe and must remain prohibited.

## Build policy and generated output

`FP32Config.h:13-47` is the only migration policy header. It defaults `UE_FORCE_FP32` to `1`, supports independent animation and Chaos overrides, requires all overrides to be consistent with master mode, and keeps `UE_FP32_CORE_MATH` fixed at `0`.

This means the four audited states are:

| State | Expected effective defines | ABI effect |
|---|---|---|
| Stock | FORCE=0, ANIMATION=0, CHAOS=0, CORE=0 | Pre-migration C++ and ISPC layouts and dispatch |
| S24/default | FORCE=1, ANIMATION=1, CHAOS=1, CORE=0 | Existing A/B native animation and selected Chaos behavior; Core math remains double |
| Chaos-float-only | FORCE=1, ANIMATION=0, CHAOS=1, CORE=0 | Stock pose ABI plus Chaos float dispatch/layout branch |
| Later Core-float | FORCE=1, ANIMATION=1, CHAOS=1, CORE=1 | Future coherent Core alias switch; not allowed by current config |

The policy must be included with the same effective values in C++, ISPC and UBT/ISPC dependencies. No build or regenerated header was produced for this audit, so the generated headers currently observed are evidence of the existing build output only, not a proof that every mode emits matching layouts.

## Solver body ABI

C++ `FSolverBody::FState` mixes precision domains:

- `DP`, `DQ`, `V`, `W`, `InvILocal`, `InvM`, `CP` and `CQ` use `FSolverVec3`/`FSolverReal`, selected by `CHAOS_CONSTRAINTSOLVER_LOWPRECISION`: `SolverBody.h:34-43,473-522`.
- `InvI` uses `FSolverMatrix33`: `SolverBody.h:488`.
- `RoM`, `R`, `Q` use public `FRotation3`; `CoM`, `X`, `P` use public `FVec3`: `SolverBody.h:490-506`.
- The public accessors then convert or expose public double aliases while internally storing the solver-selected precision: `SolverBody.h:167-184,196-215,249-253`.

The ISPC declaration in `PBDCollisionSolver.ispc:19-76` instead uses float `DP/DQ/V/W/InvI` fields followed by an FP32-only or double-only set of rotations and positions:

- Off branch: `FVector4d` rotations and `FVector3d` positions.
- `UE_FP32_CHAOS` branch: `FVector4f` rotations and `FVector3f` positions.
- This branch is followed by float `InvILocal`, `InvM`, `CP`, `CQ`, and `Level/padding`.

The field sequence is not the same contract as C++ `FState`, and the ISPC source itself flags it: `PBDCollisionSolver.ispc:37-38`. The current C++ generated header found under `Engine\Intermediate\Build\Win64\x64\UnrealEditor\Development\Chaos\PBDCollisionSolver.ispc.generated.h` is a dummy header and exports only `SolvePositionNoFriction`; it does not declare the `FSolverBody` export. That means it cannot prove a live body ABI.

The producer/consumer chain is C++ collision/container code, not an audited active ISPC transfer:

- `FPBDCollisionConstraint` holds pointers to C++ `FSolverBody`: `PBDCollisionConstraint.h:720-727,1058-1062`.
- Collision container/solver code updates C++ `FSolverBody` and manifold state: `PBDCollisionContainerSolver.cpp:1366-1392`, `PBDCollisionSolver.cpp:103-176`.
- The ISPC file exports solver structures but `PBDCollisionSolver.cpp`/helper `CheckISPC()` paths contain no confirmed body transfer in this audit.

The existing `HeadlessChaosTestSolverBody.cpp` is therefore a required future layout harness location, but this audit did not run it.

**Confirmed blocker:** do not pass C++ `FSolverBody` bytes to the ISPC `FSolverBody` declaration or vice versa until `sizeof`, `alignof` and every offset are equal for the selected mode and every SIMD target. Compilation alone is insufficient.

## Solver required checks

For each build, record:

1. Effective `UE_FORCE_FP32`, `UE_FP32_ANIMATION`, `UE_FP32_CHAOS`, `UE_FP32_CORE_MATH`, `CHAOS_CONSTRAINTSOLVER_LOWPRECISION`, architecture and ISPC target.
2. `sizeof` and `alignof` for C++ `Chaos::FSolverBody`, C++ `FState`, ISPC `FSolverBody`, C++ `FMatrix33`, `FSolverMatrix33`, `FRotation3`, `FVec3`, `FSolverVec3`, `FSolverReal`, and ISPC counterparts.
3. `offsetof` for DP, DQ, V, W, InvI, RoM, R, Q, CoM, X, P, InvILocal, InvM, CP, CQ, Level and padding.
4. Use a C++ static assertion and an ISPC layout assertion for each field's width, offset and alignment. Both sides must use the same scalar branch.
5. Exchange at least one representative dynamic/dynamic and dynamic/kinematic collision, then verify transform, velocity, inverse-mass, inverse-inertia, correction and impulse outputs against the stock reference.
6. Repeat for dummy/SSE4/AVX/AVX2/AVX512 generated headers and object dependencies; never mix headers or objects from different modes.

No exact C++/ISPC solver size can be declared from the source audit alone because the C++ `FState` layout depends on active matrix/vector alignments and `CHAOS_CONSTRAINTSOLVER_LOWPRECISION`. A measured value is required.

## AABB ABI

The C++/ISPC AABB family is explicit and independent:

- ISPC `FTransform` is a 96-byte, 32-byte-aligned shape concept: three `FVector4` fields, each four doubles.
- ISPC `FTransform3f` is three `FVector4f` float fields: 48 bytes with 16-byte float4 components.
- ISPC `FVector` is three doubles (24 bytes); `FVector3f` is three floats (12 bytes).
- Generated declarations match in `AABB.ispc.generated.h`: `FTransform`, `FTransform3f`, `FVector` and `FVector3f` are separate exported structs.
- C++ equivalents remain explicit aliases/specializations in `ChaosCore\Public\Chaos\Core.h`, `Real.h`, `AABB.h`, `Transform.h` and `Vector.h`.

Producer/consumer mapping:

- `AABB.ispc:103-179` exports stock double `TransformedAABB`, float `TransformedAABBFloat`, conservative float `TransformedAABBFloatConservative`, and mixed `TransformedAABBMixed`.
- `TransformedAABBMixed` explicitly converts double transform fields to float when Chaos is on, or converts float bounds to double and back when off: `AABB.ispc:158-205`.
- The Chaos AABB benchmark loads/stores separate ISPC double and float structures and dispatches all paths in `main.cpp:39-47,175-204,297-368`.
- C++ AABB consumers use `FAABB3`/`FReal` and float conversion overloads; S25 identified broad-phase/Engine boundaries as alias-driven.

The float exports are layout-independent of a future global Core switch, but `TransformedAABBMixed` is a mode-sensitive boundary: it must not reinterpret a double transform as float or a float bound as double. Component conversion is explicit.

Required checks:

1. Compare `sizeof/alignof/offsetof` for C++ `FTransform`, `FTransform3f`, `FVector`, `FVector3f`, `TAABB`, `TAABB<float,3>` and the generated ISPC structs.
2. Probe four dispatch states using the Chaos AABB benchmark: double reference, raw float, conservative float and mixed. Compare containment and numerical deltas for rotated/scaled/translated inputs, zero scale, negative scale and extreme values.
3. In Chaos-float-only mode, confirm every float producer reaches a float consumer without an implicit double detour and that every double Engine boundary narrows once at the typed boundary.
4. In a later Core-float build, rerun with a selected `FReal/FVec3/FAABB3` but keep `FTransform3f`/`FVector3f` overload identities and expected layouts explicit.

## Animation ABI

The animation kernel side has separate `FTransform` and `FTransform3f` exports:

- `AnimationRuntime.ispc` provides double and float overwrite/accumulate and lerp exports, with float variants ending in `3f`.
- Generated `AnimationRuntime.ispc.generated.h` declares separate 96-byte double transform and 48-byte float transform structures plus separate exported functions.
- `RawFloatTransform.isph:9-43` narrows/writes typed transforms explicitly and never uses byte reinterpretation.
- `BlendTransformOverwrite` switches only the implementation branch when `UE_FP32_ANIMATION`; with animation off it uses the stock double arithmetic; with it on it narrows through float and writes back to the original transform family.
- `FNativeFP32Pose` owns `TArray<FTransform3f>`: `NativeFP32Pose.h:20-69`.

Producer/consumer mapping:

- ACL native decompression writes `FTransform3f*` and format-tagged `AnimBP3f`; sequence fallback copies back to compact pose.
- Graph blending copies `FCompactPose` sources into native arrays and copybacks result to compact storage.
- Skeletal evaluation copies or converts between bone-local/component FTransform arrays and native float arrays.
- ISPC blend, lerp and bone-pose kernels receive typed arrays and must not share a single export between `FTransform` and `FTransform3f`.

Required layout checks:

1. For stock and S24/default, verify `FTransform` remains double-backed and `FTransform3f` remains 48 bytes, with rotation/translation/scale each 16-byte float4.
2. Verify C++ and ISPC `FTransform`/`FTransform3f` offsets: rotation at 0, translation at 48 for float/96 for double layouts if each field remains 16/32 bytes, and scale at 96/192 respectively. The precise C++ values are required from `sizeof/alignof`, not inferred from unrelated compiler output.
3. Verify ACL raw `FTransform3f*`, native TArray backing, and generated ISPC array pointers agree on base alignment and stride.
4. Exercise zero-length rotations, required-bone subsets, blend overwrite/accumulate, additive identity, fallback codec, sequence to graph to skeletal output, and stock S24/default equivalence.
5. In later Core-float mode, preserve explicit `FTransform3d`/`FTransform3f` identities and audit overload resolution for `USkinnedAsset::FillComponentSpaceTransforms` and every raw pointer/TArrayView caller.

## Unsafe reinterpretation findings

No unsafe reinterpretation was found in the audited source helpers:

- AABB mixed dispatch converts component fields explicitly.
- Animation raw helpers call conversion overloads for vector fields and copy each transform field.
- Native pose storage is typed `TArray<FTransform3f>`.

Unsafe only as future actions:

- Never alias `FTransform` bytes as `FTransform3f`, or `FVector` bytes as `FVector3f`.
- Never pass C++ solver storage through an ISPC pointer declared as `FVector4d`/`FVector4f` unless offsets and widths are proven.
- Never reinterpret a float quaternion or matrix as an Engine transform/rotation type.
- Never add a per-file define for ABI-sensitive UBT/ISPC units.

## Mode matrix and dispatch

The mode matrix must be accepted only after all linked units and ISPC dependencies prove the same effective policy:

- **Stock:** stock AABB/solver/pose exports, no native pose allocation.
- **S24/default:** native animation exports and selected Chaos exports; no Core alias switch.
- **Chaos-float-only:** float Chaos exports active, stock/native animation state dictated independently by `UE_FP32_ANIMATION=0`.
- **Later Core-float:** no action is permitted until `UE_FP32_CORE_MATH` policy is enabled as a separate migration task; if it is enabled, rerun this audit with global alias layouts.

No mode was built or runtime-dispatched for S27.

## Confirmed blockers versus hypotheses

### Confirmed blockers

1. C++ `FSolverBody::FState` and ISPC `FSolverBody` do not have a proven shared layout contract.
2. The ISPC solver source explicitly acknowledges historical alignment mismatch and FP32 width mismatch.
3. Public C++ solver rotations/positions and internal solver precision are mixed by public APIs and `FSolverReal`; a future float branch must not assume a one-structure layout.
4. A live generated PBD solver ABI header was not available in the audited build; the found generated header was dummy-only.
5. S27 provides no measured mode matrix evidence; generated-header inspection is not a runtime or build acceptance check.

### Hypotheses requiring implementation/build checks

1. A float-only Chaos solver body can remain layout-stable once public and internal fields are partitioned and the ISPC producer/consumer contract is defined.
2. A float AABB mixed path can avoid unsafe conversion detours if typed boundaries are centralized.
3. Native animation array exports can preserve stock and Core-float compatibility if explicit transform families remain overload-distinct.

## Proposed fixes

1. Define one precision-explicit C++ solver-state layout and a matching ISPC POD layout; use static asserts for size/alignment/offset and do not expose public alias fields through the ISPC POD.
2. Remove or guard any inactive ISPC solver body transfer until it consumes a proven layout. Keep C++ solver container state authoritative.
3. Add AABB and transform layout static assertions beside explicit conversion helpers and generated-header consumers.
4. Add two typed float/double dispatch variants to all animation kernel boundaries; keep stock exports but never overload or reinterpret the same array pointer.
5. Centralize Engine/Chaos/animation typed conversion at component boundaries and prohibit implicit widening/narrowing in ABI-facing structs.

## Verification commands

No build was run for this audit. Exact read-only commands included:

```powershell
$UE='G:\EpicGames\UnrealEngineFP32'
$S24='5c607b254d3db451bb164f3b8572f3d5d3c61f72'

git -C $UE --no-pager status --short --branch
git -C $UE --no-pager diff -- FP32-Migration.md
git -C $UE --no-pager diff --name-only
git -C $UE --no-pager diff --name-only $S24 -- `
  Engine/Source/Runtime/Experimental/ChaosCore `
  Engine/Source/Runtime/Experimental/Chaos `
  Engine/Source/Runtime/Engine `
  Engine/Source/Runtime/PhysicsCore `
  Engine/Plugins/Animation/ACLPlugin `
  Engine/Source/Programs/ChaosAABBBenchmark
```

Future implementation acceptance commands, not run here:

```powershell
$UE='G:\EpicGames\UnrealEngineFP32'
$Build="$UE\Engine\Build\BatchFiles\Build.bat"
$Benchmark="$UE\Engine\Source\Programs\ChaosAABBBenchmark"

# Stock, animation-only, Chaos-only and default builds must be compiled from the same clean
# dependency set and ISPC output must be inspected after each define change.
& $Build UnrealEditor Win64 Development -WaitMutex
& $Benchmark\build.ps1

# Execute layout and dispatch probes:
# - print/assert sizeof/alignof/offsetof for C++ and ISPC solver, AABB and pose structs
# - run AABB double/raw_float/conservative/mixed paths
# - run animation BlendTransformOverwrite/Accumulate/Lerp and normalize in stock/default
# - run a representative Chaos collision before/after in each Chaos state
# - repeat Core-float only after the policy is allowed by FP32Config.h
```

## Result

**Blocked.** The requested report is complete, but it identifies required layout and generated-output evidence that was not and is prohibited from being measured with builds for S27. No source or output was changed. The report marks the unsafe reinterpretation boundary and the exact static layout and dispatch checks needed before any implementation task widens this ABI.
