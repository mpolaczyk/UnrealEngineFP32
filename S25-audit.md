# S25 - Physics Alias Map

## Scope and method

Read-only audit of the Chaos alias family and its principal storage, broad-phase, and solver paths. Historical comparison: worktree against S24 (`5c607b254d3db451bb164f3b8572f3d5d3c61f72`). No source, configuration, asset, or intermediate build output was changed for this audit.

## Executive result

The current Chaos implementation is **double by default**: `Chaos::FReal` is explicitly `FRealDouble`, and `FVec3`, `FRotation3`, `FRigidTransform3`, and `FAABB3` derive from it in `Real.h:14-28` and `Core.h:17-25`. Explicit float aliases already exist in `Core.h:27-40`, but they coexist with the double aliases and are not a complete floating-point storage mode.

There are already meaningful float-only and mixed-precision paths. The smallest safe probe is therefore not a global `FReal` switch. It is a deliberately isolated `TAABB<FRealSingle,3>` / `FTransform3f` AABB conversion and ISPC probe with Core aliases left double.

The main blocker to switching `FReal` is structural: explicit double and float specializations, particle layouts, broad-phase types, and solver/ISPC assumptions are coupled. Directly changing `using FReal = FRealDouble` to `FRealSingle` will collide with explicit `TRotation<FRealDouble,3>` and `TRigidTransform<FRealDouble,3>` specializations and may invalidate generated ISPC layouts.

## Alias map

| Alias | Current definition | Actual meaning | Storage/use |
|---|---|---|---|
| `FRealDouble` | `double` | explicit double scalar | public explicit specialization base |
| `FRealSingle` | `float` | explicit float scalar | float aliases and selected particle/solver storage |
| `FReal` | `FRealDouble` | current default scalar | `FVec3`, rotations, transforms, AABBs, APIs |
| `FVec3` | `TVector<FReal,3>` | currently `TVector<double,3>` | public double vector storage and solver state |
| `FVec3f` | `TVector<FRealSingle,3>` | float vector | explicit float storage and conversions |
| `FRotation3` | `TRotation<FReal,3>` | currently explicit double rotation | solver and particle API |
| `FRotation3f` | `TRotation<FRealSingle,3>` | float quaternion specialization | explicit float particle rotation |
| `FRigidTransform3` | `TRigidTransform<FReal,3>` | currently explicit double rigid transform | Engine-to-Chaos and broad-phase transforms |
| `FRigidTransform3f` | `TRigidTransform<FRealSingle,3>` | float rigid transform | explicit float conversion |
| `FAABB3` | `TAABB<FReal,3>` | currently double AABB | broad phase and Engine bounds |
| `FAABB3f` | `TAABB<FRealSingle,3>` | float AABB | explicit float conversion and benchmark |

Evidence: `Real.h:12-28`; `Core.h:17-40`; float/double rotation specializations in `Rotation.h:275-276`; double rigid-transform specialization in `Transform.h:299-300`.

## Particle storage

`TParticles<T,d>` stores positions in `TArrayCollectionArray<TVector<T,d>> MX`, and exposes `GetX`/`SetX` over that array: `Particles.h:205-209`.

For rigid particles, the template position array `MP` remains type `TVector<T,d>`, while the actual quaternion, previous linear velocity, and previous angular velocity arrays are already float: `MQ`, `MPreV`, and `MPreW` use `FRealSingle` at `PBDRigidParticles.h:276-280`. Accessors explicitly convert `Q`, `PreV`, and `PreW` to and from float at `PBDRigidParticles.h:72-92`.

The inverse mass and inverse inertia already use float storage in selected rigid-particle transitions and accessors: `PBDRigidParticles.h:167-183`.

Archive compatibility is boundary conversion, not direct reinterpretation. `Serialize` writes `MQ`, `MPreV`, and `MPreW` float, but for old custom-version data it creates temporary double arrays, serializes them, and converts back to float: `PBDRigidParticles.h:234-270`.

**Conclusion:** particle position remains precision-selected through `T`, but quaternion/previous-velocity arrays are already float independent of the default `FReal`. Switching `FReal` would still require rechecking every `MP`, mixed `MPre*`, solver-body, and archive conversion rather than only changing one alias.

## Bounds and broad phase

`TAABB<T,d>` owns `MMin`/`MMax` as `TVector<T,d>` and provides explicit double, float, and rigid-transform conversion overloads: `AABB.h:45-110`, `AABB.h:815-820`.

The broad phase predominantly uses `FAABB3`, `FReal`, and `FVec3`, so it follows the default alias: `AABBTree.h:173-211`, `AABBTree.h:2820-2854`, `AABBTree.h:3133-3166`, and `AABBTree.h:4021-4023`. The float AABB tree alias `TAABBTreef` exists, but it is explicitly templated with `FRealSingle`; it does not make the existing broad phase float.

`SpatialAccelerationBroadPhase.h:809-810` demonstrates a real broad-phase producer/consumer: `Particle1->WorldSpaceInflatedBounds()` is converted through `const FAABB3` and participates in overlap processing. The broad phase must agree with particle bounds and inflation types before any `FReal` switch.

## Solver bodies

`FSolverBody` keeps public/state `FVec3`, `FRotation3`, and `FRigidTransform3` aliases, while internal solver scalars and vectors may switch through `CHAOS_CONSTRAINTSOLVER_LOWPRECISION`: `SolverBody.h:34-43`, `SolverBody.h:490-506`.

With low precision disabled, `FSolverReal = FReal`; with it enabled, `FSolverReal = FRealSingle` and `SolverVectorRegister = VectorRegister4Float`. The class still mixes public double aliases and solver float aliases: e.g. `SetInvM` accepts `FReal` then stores `FSolverReal`, while velocity/W storage uses `FSolverVec3` but setters accept public vectors: `SolverBody.h:147-162`, `SolverBody.h:232-249`.

This is a confirmed mixed-mode pattern, not a hypothetical one. It must be made layout-explicit before switching `FReal`.

## Rigid transform and collisions

Double and float rigid transforms have separate specializations. `FRigidTransform3` is the selected double transform today, but `FRigidTransform3f` and `FRigidTransformRealSingle3` are explicit float types: `Core.h:23-40`; `Transform.h:299-300`, `Transform.h:418-444`.

Engine boundary code constructs `Chaos::FRigidTransform3` from Engine actor state and transforms Engine `FBox` bounds: `ChaosEngineInterface.cpp:585-587`, `ChaosEngineInterface.cpp:807-810`. PhysicsCore also performs explicit float tensor storage at `ChaosEngineInterface.cpp:1294-1297`.

The selected float path in `PBDRigidsEvolutionGBF.cpp:878-879` casts bounds expansion to `FRealSingle` only in `UE_FP32_CHAOS`, while public solver APIs remain `FReal`. This is local guarding, not a default alias switch.

## `FRealSingle` collisions and conversions

Confirmed:

- `FRotation3f` and `FRotation<FRealDouble,3>` are explicit separate template specializations, but the float/double specialization sets are large and may be ambiguous where generic code relies on `TRotation<FReal,d>`.
- `FRigidTransform3f` and `TRigidTransform<FRealDouble,3>` are explicit separate specializations. Generic transforms, matrix constructors, and vector-register constructors need mode-specific overload checks.
- `FRealSingle` is already used for shape margins/radii, inverse inertia, pre-velocity, and archive compatibility, so overload collisions are more likely in convenience constructors than in storage declarations.
- Existing float/double conversion constructors in `TVector` explicitly convert from both `FVector3f` and `FVector3d`; these constructors are a boundary collision/ambiguity risk if global aliases change: `Vector.h:82-108`.
- Particle rigid-particle set/access functions convert between `T` and `FRealSingle`, so incorrect overload selection can silently narrow or widen a value.
- Engine boundaries mix `FVector`/`FTransform` and Chaos aliases without uniform conversion helpers. `ChaosEngineInterface.cpp:585-587`, `ChaosEngineInterface.cpp:807-810`, and `ChaosEngineInterface.cpp:1294-1297` require type-by-type conversion verification.

## ISPC and benchmark evidence

The existing `ChaosAABBBenchmark` already has the strongest independent float probe. It exercises:

- double AABB;
- raw float AABB;
- conservative float AABB;
- mixed double-transform/float-bounds AABB.

The benchmark's path enum and float/double cases are in `ChaosAABBBenchmark/main.cpp:16-44` and `main.cpp:132-160`. `AABB.ispc:103-179` exports `TransformedAABBFloat`, `TransformedAABBFloatConservative`, and `TransformedAABBMixed`, including `UE_FP32_CHAOS` dispatch.

This is the smallest independent probe for a future `UE_FP32_CHAOS_REAL` switch: run it with Core math and `FReal` left double, and first gate only an explicit float AABB/transform family. It requires no asset or global Core change.

## Confirmed blockers

1. Direct `FReal` switch is not layout-neutral because explicit double and float specializations coexist.
2. Particle storage mixes type-template positions with float quaternion/previous-velocity arrays.
3. Broad-phase types and Engine bounds are alias-driven through `FAABB3`; float and double trees cannot be mixed without producer/consumer conversion.
4. Solver state mixes public `FReal` aliases with `FSolverReal` and SIMD registers.
5. C++/ISPC layout declarations are not a proven ABI contract; `PBDCollisionSolver.ispc:37-38` already notes historical layout mismatch and FP32 field-width concerns.
6. `PBDCollisionSolver.ispc` contains guarded float dispatch, but no repository-side check in this audit proves all solver-body offsets match C++ at runtime.

## Hypotheses, not yet verified

- Changing only `FReal` will expose duplicate overload or specialization failures in generic transform, matrix, AABB, or particle code.
- A float broad-phase tree can avoid double allocations, but only if all bounds, inflation, query, and narrow-phase types are converted once at each interface.
- Low-precision solver storage can be enabled independently of a global `FReal` switch.

No build or runtime verification was performed, as prohibited for S25.

## Small proposed fixes

1. Add `UE_FP32_CHAOS_REAL=0` rather than changing `FReal` directly. Require master and Chaos enabled and preserve explicit float/double aliases.
2. First add a float-only AABB/transform probe using `TAABB<FRealSingle,3>`, `FRigidTransform3f`, and `AABB.ispc` exports.
3. Introduce explicit typed conversion boundaries for particle positions, rotations, and AABBs; do not add implicit reinterpret casts.
4. Partition particle storage conversion from solver state conversion. Verify `sizeof`, `alignof`, offsets, and serialized custom-version compatibility before broadening.
5. Gate `TAABBTreef` or a precision-selected alias family at the broad-phase root, with all children, queries, and visitors compiled at the same scalar.
6. Add C++ static assertions and ISPC layout assertions beside solver-body declarations and generated headers before enabling float solver storage.

## Verification commands

No build was run for this audit.

```powershell
$UE='G:\EpicGames\UnrealEngineFP32'
$Build="$UE\Engine\Build\BatchFiles\Build.bat"
$Out="$UE\Engine\Intermediate\FP32Tests"

# Compare the implementation against the S24 baseline.
git -C $UE --no-pager diff 5c607b254d3db451bb164f3b8572f3d5d3c61f72 -- `
  Engine/Source/Runtime/Experimental/ChaosCore `
  Engine/Source/Runtime/Experimental/Chaos `
  Engine/Source/Runtime/PhysicsCore

# S26+ can use the existing AABB probe as the smallest float C++/ISPC target.
$Benchmark = "$UE\Engine\Source\Programs\ChaosAABBBenchmark"
& $Build ChaosAABBBenchmark Win64 Development -WaitMutex

# Required implementation acceptance checks:
# - compile stock, animation-only, Chaos-only, and default modes with all binaries rebuilt;
# - static_assert sizeof/alignof and field-offset parity for FReal, FVec3, FRotation3,
#   FRigidTransform3, FAABB3, particle SOA arrays, and FSolverBody;
# - run AABB raw_float, conservative, and mixed paths against the double reference;
# - run a targeted rigid-body collision/overlap sample in Chaos-float-only mode;
# - compare existing asset loads and old archive custom versions without resaving assets.
```
