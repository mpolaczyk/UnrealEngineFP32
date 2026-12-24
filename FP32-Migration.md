# Unreal Engine 5.9 — FP32 migration

**Status as of 2026-12-24:** 13 implementation and benchmark commits since baseline. Native FP32 animation kernels work in isolation. Selective rebuild validation succeeded for `NativeFP32Pose.cpp`; Phase A sequence-evaluation integration is in progress.

**Objective:** Improve CPU performance, memory bandwidth and SIMD utilization by replacing double-precision calculations and storage with native FP32 throughout animation, Chaos physics and eventually core engine math.
Large World Coordinates should use the FP32 flow when disabled.
Decisions made:
- Prioritize raw FP32 performance over precision. Game design will accommodate precision limitations.
- Avoid intermediate FP32/FP64 conversions.
- Use ISPC with AVX2.
- Do not introduce precision compensation or additional world-origin-rebasing functionality.
- Implement incrementally, benchmark and commit each completed step.
- Work in the existing Git repository without creating branches, pull requests, worktrees etc.

## Compilation hints
Unreal Engine is huge. Colmpilation takes a lot of time. Don't compile the whole engine. Try compiling single files or modules.
**Avoid `-Rebuild` and `-Clean` during development.** Let UBT retain existing compilation products and determine which dependencies need recompilation.

$UE = "G:\EpicGames\UnrealEngineFP32\Engine"
$Build = "$UE\Build\BatchFiles\Build.bat"
$Project = "G:\EpicGames\TopDown\TopDown.uproject"
$ISPC = "$UE\Source\ThirdParty\Intel\ISPC\bin\Windows\ispc.exe"
$Runtime = "$UE\Source\Runtime"
$Out = "$UE\Intermediate\FP32Tests"
New-Item -ItemType Directory -Force $Out | Out-Null

### Single c++ file example
& $Build TopDownEditor Win64 Development "-Project=$Project" "-SingleFile=$Runtime\Engine\Private\Animation\NativeFP32Pose.cpp" -WaitMutex

### Single ISPC file example
& $ISPC "$Runtime\Experimental\ChaosCore\Private\Chaos\AABB.ispc" -I "$Runtime\Core\Public" --target=avx2-i32x8 -O2 --emit-obj -h "$Out\AABB_ispc.h" -o "$Out\AABB_ispc.obj"

### Single module example
& $Build TopDownEditor Win64 Development "-Project=$Project" -Module=ChaosCore -WaitMutex

### Full incremental build
& $Build TopDownEditor Win64 Development "-Project=$Project" -WaitMutex

## 1. Completed tasks

| ID | Task | Files |
|---|---|---|
| 01 | Investigate LWC and precision dependencies | `MathFwd.h`, `Real.h` |
| 02 | Implement FP32 Chaos bounding-box transformations | `AABB.ispc` |
| 03 | Benchmark FP32 vs FP64 bounding boxes | `ChaosAABBBenchmark\main.cpp` |
| 04 | Port animation pose blending to FP32 | `AnimationRuntime.ispc` |
| 05 | Port bone interpolation and quaternion normalization | `BonePose.ispc` |
| 06 | Implement shared FP32 transform operations | `RawFloatTransform.isph` |
| 07 | Expose native FP32 ISPC kernels alongside existing kernels | `AnimationRuntime.ispc`, `BonePose.ispc` |
| 08 | Benchmark native FP32 animation operations | `AnimationPoseBenchmark\main.cpp` |
| 09 | Implement native FP32 pose storage | `NativeFP32Pose.h`, `NativeFP32Pose.cpp`, `NativeFP32PoseNormalization.cpp` |
| 10 | Introduce FP32 decompression interface | `AnimEnums.h`, `AnimBoneDecompressionData.h` |
| 11 | Implement direct ACL decompression into FP32 storage | `ACLDecompressionImpl.h`, `AnimBoneCompressionCodec_ACLBase.h`, `AnimBoneCompressionCodec_ACL.cpp`, `AnimBoneCompressionCodec_ACLCustom.cpp`, `AnimBoneCompressionCodec_ACLDatabase.cpp`, `AnimBoneCompressionCodec_ACLSafe.cpp` |

## 2. Remaining tasks

Files below are starting points for investigation, not a verified list of required edits.

### Phase A — Complete native FP32 animation pipeline

**High priority.** The native pose buffer and ACL writer exist, but normal sequence evaluation still uses `FCompactPose` with double-precision transforms. Standalone ACL runtime validation remains paused.

| ID | Task | Files |
|---|---|---|
| B1 | Connect animation sequence evaluation to FP32 decompression | `AnimSequence.cpp`, `AnimationDecompression.cpp` |
| B2 | Initialize reference poses directly in FP32 | `BonePose.h`, `BonePose.cpp`, `NativeFP32Pose.cpp` |
| B3 | Preserve FP32 storage between animation graph nodes | `AnimNodeBase.h`, `AnimationPoseData.h`, `BonePose.h` |
| B4 | Connect sequence players to native FP32 poses | `AnimNode_SequencePlayer.cpp` |
| B5 | Connect graph blending to native FP32 kernels | `AnimNode_BlendListBase.cpp`, `AnimationRuntime.cpp` |
| B6 | Port additive animation and accumulation | `AnimationRuntime.cpp`, `AnimationRuntime.ispc` |
| B7 | Port component-space bone transformations | `BonePose.h`, `AnimationRuntime.cpp` |
| B8 | Port skeletal mesh bone evaluation | `SkeletalMeshComponent.cpp`, `SkinnedMeshComponent.cpp` |
| B9 | Eliminate remaining intermediate precision conversions | `NativeFP32Pose.cpp`, `AnimationDecompression.cpp` |
| B10 | Benchmark complete animation evaluation in-game | `BenchmarkSuite`, `TopDown.uproject` |

**Progress:** B1 sequence decompression now selects native `AnimBP3f` decoding when available. B2 adds direct FP32 reference-pose and additive-identity initialization helpers. B3 preserves native FP32 pose storage alongside `FCompactPose` in animation evaluation contexts and exposes it through `FAnimationPoseData`. B4 connects sequence-player evaluation to the native graph-context pose. B5 routes n-way and two-pose graph blending through native FP32 overwrite, accumulate, and normalization kernels. B6 adds native FP32 local-space additive accumulation with an AVX2 ISPC kernel and compact-pose synchronization. B7 carries native FP32 storage through component-space conversion and converts it directly between component and local space. B8 adds native FP32 local-to-component skinned-asset evaluation and synchronizes the result to render/physics-compatible transforms. B9 removes explicit FP32 decompression prefill loops and initializes native poses directly from reference/additive state.

Target architecture (green indicates implemented building blocks, not completed runtime integration):

```mermaid
flowchart LR
    A[ACL compressed data] --> B[FP32 decompression]
    B --> C[FP32 pose storage]
    C --> D[FP32 blending]
    D --> E[FP32 normalization]
    E --> F[FP32 bone transforms]
    F --> G[Rendering]
    style B fill:#247a45,color:#fff
    style C fill:#247a45,color:#fff
    style D fill:#247a45,color:#fff
    style E fill:#247a45,color:#fff
    style F fill:#9a6818,color:#fff
```

### Phase B — Complete Chaos FP32 physics

**High priority.** `Chaos::FReal` still defaults to double. Retain solver paths that already use FP32.

**Progress:** C1 established that a direct `Chaos::FReal` switch to float is blocked by existing
`FRealSingle` duplicate specializations and ISPC layout assertions.
C2 exposes explicit native-FP32 dynamic, PBD, and rigid particle container aliases without changing
the engine-wide default.
C3 adds an explicit native-FP32 rigid-transform conversion helper.
C4 adds an explicit native-FP32 AABB conversion helper beside the existing float AABB alias and ISPC path.
C5 exposes a native-FP32 AABB-tree template alias for broad-phase consumers.
C6 ports collision-solver quaternion and rotation-of-mass storage to native FP32.
C7 removes remaining double position storage from the collision-solver ISPC body.
C8 ports rigid-evolution bounding and velocity inflation values to FP32.
C9 removes selected double intermediates in radial impulse and force conversion paths.

| ID | Task | Files |
|---|---|---|
| C1 | Investigate switching Chaos default `FReal` to float | `ChaosCore\Public\Chaos\Real.h` |
| C2 | Port particle position and velocity storage | `Particles.h`, `ParticleHandle.h` |
| C3 | Port rigid-body transformations | `RigidTransform.h`, `Rotation.h` |
| C4 | Complete native FP32 AABB storage and processing | `AABB.h`, `AABB.ispc` |
| C5 | Port broad-phase collision processing | `AABBTree.h`, `SpatialAcceleration.h` |
| C6 | Port narrow-phase collision calculations | `Collision\*.cpp`, `Collision\*.ispc` |
| C7 | Remove remaining double-precision solver operations | `PBDCollisionSolver.cpp`, `PBDCollisionSolver.ispc` |
| C8 | Port rigid-body integration | `PBDRigidsEvolutionGBF.cpp` |
| C9 | Remove unnecessary engine-to-Chaos conversions | `ChaosEngineInterface.cpp`, `PhysicsInterfaceUtils.cpp` |
| C10 | Run existing Chaos performance benchmark | `BenchmarkSuite` |

### Phase C — Core math and LWC disabling
The goal is to have FP32 pipeline working when large world coordinates are turned off.
**Later.** Changing fundamental engine types carries the highest compatibility and recompilation risk. Measure isolated animation and physics improvements first.

| ID | Task | Files |
|---|---|---|
| D1 | Change default vector precision | `MathFwd.h`, `Vector.h` |
| D2 | Change default quaternion and rotation precision | `Quat.h`, `Rotator.h` |
| D3 | Change default transform precision | `Transform.h`, `TransformVectorized.h`, `TransformNonVectorized.h` |
| D4 | Change default matrix precision | `Matrix.h`, `MathFwd.h` |
| D5 | Change bounding-volume precision | `Box.h`, `Sphere.h`, `BoxSphereBounds.h` |
| D6 | Resolve float/double overload and template conflicts | `UnrealMathUtility.h`, `VectorRegister.h` |
| D7 | Resolve reflection and Blueprint type compatibility | `NoExportTypes.h`, `UnrealType.h` |
| D8 | Preserve existing asset serialization compatibility | `Archive.h`, math serialization operators |
| D9 | Remove unnecessary LWC rendering conversions | `LargeWorldRenderPosition.h`, `DoubleFloat.ush`, `LargeWorldCoordinates.ush` |
| D10 | Compile all affected engine modules and plugins | Engine source tree |

### Phase D — SIMD optimization

**After native FP32 data flow is established.** AVX2 provides eight FP32 lanes versus four FP64 lanes per 256-bit register. Actual gains depend on occupancy, memory layout and workload.

| ID | Task | Files |
|---|---|---|
| E1 | Verify generated AVX2 instructions | Generated ISPC object files |
| E2 | Batch multiple AABB transformations | `AABB.ispc`, `AABB.h` |
| E3 | Improve SIMD lane occupancy in animation kernels | `AnimationRuntime.ispc`, `BonePose.ispc` |
| E4 | Investigate structure-of-arrays layouts | `NativeFP32Pose.h`, Chaos particle storage |
| E5 | Remove redundant loads, stores and conversions | `RawFloatTransform.isph`, affected `.ispc` files |

## 3. Recommended execution order

| Order | Phase | Expected effort | Risk |
|---|---|---|---|
| 1 | A — Engine compilation | Medium–High | Medium |
| 2 | B — Animation integration | High | Medium |
| 3 | Animation runtime benchmark | Low–Medium | Low |
| 4 | C — Chaos FP32 migration | Very high | High |
| 5 | Physics runtime benchmark | Low | Low |
| 6 | E — SIMD optimization | Medium–High | Medium |
| 7 | D — Global FP32 defaults and LWC removal | Very high | Very high |
| 8 | Full packaged-game benchmark | Medium | Medium |

## 4. Working principles

- Use raw FP32 calculations without conservative precision compensation.
- Avoid FP32 ↔ FP64 conversions inside processing pipelines.
- Preserve existing interfaces until their consumers are migrated.
- Compile individual modules whenever possible.
- Commit each completed implementation step separately.
- Measure actual performance before expanding the migration.
- Do not add world-origin-rebasing functionality for now.

**Next task: B1 — complete native FP32 sequence-evaluation integration and selective rebuild validation.**
