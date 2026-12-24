# Unreal Engine 5.9 — FP32 migration

**Status as of 2026-12-23:** 13 implementation and benchmark commits since baseline. Native FP32 animation kernels work in isolation. The engine still defaults to double precision, and the modified engine has not been built end-to-end.

**Objective:** Reduce memory bandwidth, increase SIMD utilization and eliminate unnecessary double-precision calculations across physics, animation and world transforms.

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

### Performance results

Standalone animation benchmark, 256 bones, AVX2, median timings:

| Implementation | Time | Relative performance |
|---|---:|---:|
| Original FP64 | 3,258 ns | 1.00× |
| FP32 arithmetic, FP64 storage | 3,672 ns | 0.89× |
| Native FP32 arithmetic and storage | 1,912 ns | **1.70×** |

Changing arithmetic alone was insufficient. Converting between FP32 and FP64 cost about 3,248 ns in the standalone conversion benchmark. Keep data in FP32 throughout the pipeline. The kernel speedup is not a gameplay measurement.

World-origin rebasing cost **32–37 ms** synchronously on the game thread in the existing benchmark, enough to cause visible stuttering.

## 2. Remaining tasks

Files below are starting points for investigation, not a verified list of required edits.

### Phase A — Establish engine compilation

**Critical.** `Engine\Build\InstalledBuild.txt` is present. The successful TopDown build reused precompiled engine binaries rather than rebuilding the modified modules.

| ID | Task | Files |
|---|---|---|
| A1 | Investigate selective engine module recompilation | `InstalledBuild.txt`, `UEBuildModuleCPP.cs`, `UEBuildTarget.cs` |
| A2 | Verify completeness of engine sources and build dependencies | `Build.version`, `Build.bat`, `Setup.bat` |
| A3 | Establish a source-engine build environment if required | `UnrealEditor.Target.cs`, `GenerateProjectFiles.bat` |
| A4 | Compile modified ChaosCore module | `ChaosCore.Build.cs`, `AABB.ispc` |
| A5 | Compile modified Engine animation code | `Engine.Build.cs`, `NativeFP32Pose.cpp`, `BonePose.ispc` |
| A6 | Compile modified ACL plugin | `ACLPlugin.Build.cs`, `ACLDecompressionImpl.h` |
| A7 | Verify AVX2 target selection for actual engine ISPC compilation | `UEBuildModuleCPP.cs`, `VCToolChain.cs` |
| A8 | Build TopDown against modified engine binaries | `TopDown.uproject`, `TopDownEditor.Target.cs` |

### Phase B — Complete native FP32 animation pipeline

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

### Phase C — Complete Chaos FP32 physics

**High priority.** `Chaos::FReal` still defaults to double. Retain solver paths that already use FP32.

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

### Phase D — Core math and LWC disabling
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

### Phase E — SIMD optimization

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

**Next task: A1 — establish whether the existing installation can selectively rebuild modified engine modules.**
