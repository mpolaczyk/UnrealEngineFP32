# Unreal Engine 5.9 — FP32 migration

**Status as of 2026-12-24:** S01–S02 complete; `FP32Config.h` passes C++ and ISPC preprocessing probes. The owner reports the current engine builds. Phase A (animation) and B (selected Chaos paths) are implemented at `ab2ee53f2f568427276cded7246904e6f3ea3f7e`. They are not yet switchable. Core math aliases and `Chaos::FReal` still default to double. A successful build does not establish runtime correctness or speedup.

**Start here:** Use only the numbered `S` tasks below for assignments. The historical IDs at the end describe past work, not new tasks. The immediate milestone is **S01–S24**. Do not revert A/B or change default math aliases in this milestone.

## Starter prompt (copy into a new session, replace SXX)

```text
Work in G:\EpicGames\UnrealEngineFP32, in the existing checkout. Read root AGENTS.md
first and follow its license notice requirements before using engine code. Then read
FP32-Migration.md, especially the switch contract and task rules.
Your only assignment is SXX. Do not proceed to another task.
Check prerequisites, git status and the relevant historical and working-tree diffs.
If a prerequisite is incomplete, the task is already done, or edits conflict with
someone else's work, stop and report that instead of overwriting anything.
Perform the assigned work, not just a plan. Preserve unrelated changes. Do not
switch branches, revert, stash, commit, push, clean or rebuild the engine.
Run the smallest checks specified for this task. Do not claim untested modes pass.
Update only your task's status in FP32-Migration.md.
Report changed files, exact commands, modes, results and blockers. Stop.
```

## Switch contract

- One build-time policy, not a console variable or runtime toggle. Add `Engine\Source\Runtime\Core\Public\Misc\FP32Config.h`. Keep it preprocessor-only, usable by C++ and ISPC. Default `UE_FORCE_FP32` to `1` if not defined. Support `0` and `1` only; reject invalid values. Use `#if`, not `#ifdef`, for decisions.
- `UE_FP32_ANIMATION` and `UE_FP32_CHAOS` default to the master value. Allow independent build-wide overrides for isolation with master on. Master off must disable both; reject conflicting overrides. `UE_FP32_CORE_MATH` stays `0` throughout S01–S24. No new LWC setting, global alias change or `Chaos::FReal` switch here.
- All translation units, plugins, generated ISPC headers and objects in a build must agree. Never use per-file defines for a linked build. Verify dependency tracking when switching. Never mix binaries from different modes. Do not assume UBT forwards C++ defines to ISPC or that UHT accepts arbitrary conditionals around reflected declarations.
- **Off** means pre-migration algorithms, type layouts, allocations and fallbacks, including stock code that already used float. **On** means preserve the compiled A/B behavior, not “make every double a float”. Prefer guarding dispatch or storage once over duplicating functions. Additive helpers may remain compiled if inert, layout-neutral and safe. Preserve explicit float/double aliases and benchmark-only exports.

| Mode | FORCE | ANIMATION | CHAOS | CORE_MATH | Expected result at S24 |
|---|---:|---:|---:|---:|---|
| Stock | 0 | 0 | 0 | 0 | Pre-migration behavior |
| Animation only | 1 | 1 | 0 | 0 | Native poses, stock physics |
| Chaos only | 1 | 0 | 1 | 0 | Stock poses, migrated physics |
| Default | 1 | 1 | 1 | 0 | Current A/B behavior |

## Task rules and references

Run **one agent at a time, in order** in this shared checkout. Each task requires the previous task to be done unless explicitly marked as a future milestone. If blocked, finish that task before advancing. Do not edit the frozen references below. Use Git for comparison only, never to restore whole files.

```powershell
$Stock = '57158df66100894d30bfab1ef1050c8ca62b4707'
$First = '01e821067388f02779c9a767951535883185e4d8'
$AB = 'ab2ee53f2f568427276cded7246904e6f3ea3f7e'
git --no-pager status --short
git --no-pager log --oneline "$Stock..$AB"
git --no-pager diff --name-only $Stock $AB
# Replace the example path with each assigned file. The second diff includes uncommitted edits.
$File = 'Engine\Source\Runtime\Experimental\ChaosCore\Private\Chaos\AABB.ispc'
git --no-pager diff $Stock $AB -- $File
git --no-pager diff $AB -- $File
```

`$First` already added an FP32 AABB export, so use its **parent** `$Stock` for the affected paths. This is a local reference, not a claim that the entire checkout matches upstream. `$AB` freezes the on-state even after later edits. Inspect new untracked files separately. Resolve filenames below using the diff list; animation code is under `Engine\Source\Runtime\Engine`, ACL under `Engine\Plugins\Animation\ACLPlugin`, physics under `Runtime\Experimental\Chaos`, `ChaosCore` and `Runtime\PhysicsCore`.

For each implementation task compare both branches with their references, compile affected units in both applicable modes using S03's procedure, and run `git diff --check` on touched paths. Check new files too. Until S20, only the completed paths are expected to switch. Keep intermediate builds viable: gate consumers before removing storage or declarations. Never edit generated files or hide layout failures with casts. If a check cannot run, report why and mark **blocked**, not done. Leave defaults enabled and report the last mode actually built.

## Numbered assignments

Change `[ ]` to `[x]` only on success or `[!]` when blocked. For retries consult the previous task result first. Each row specifies the scope and the result to demonstrate. Keep detailed results and reusable procedures outside this document.

### Preparation

- [x] **S01 — Inventory only.** Compare `$Stock..$AB` and current edits. Produce a compact file-to-task index grouping all 44 historical paths (including benchmarks and this file). Identify replaced algorithms, added helpers, changed layouts, and any unassigned hunks. Confirm the first AABB change is included. No source edits.
- [x] **S02 — Define policy.** Add only the shared config header per contract, retaining Epic's source notice convention. Exercise a minimal C++ and ISPC preprocessing probe for each matrix row, default with no defines, invalid values and conflicting overrides. Record effective values and diagnostics. Do not wire runtime paths yet.
- [x] **S03 — Prove mode selection.** Inspect UBT's C++ and ISPC actions and both standalone benchmark scripts. Establish one reproducible way to select each row consistently (prefer shared header defaults if defines are not forwarded). Report exact PowerShell steps, including restoration and how to verify regenerated ISPC output after toggling. Demonstrate default → stock → default with small consumers; do not change global build tooling unnecessarily.

### Animation — use UE_FP32_ANIMATION

- [x] **S04 — Weighted kernels.** Compare `AnimationRuntime.ispc` and `RawFloatTransform.isph` with both references. Restore stock arithmetic for existing overwrite/accumulate exports when off, not just their signatures. Keep native exports available to existing callers. Compile ISPC twice and compare exported signatures and weighted results.
- [x] **S05 — Bone kernels.** In `BonePose.ispc` and shared helpers restore stock normalization and indexed interpolation when off. Preserve native kernels when on. Check zero-length rotations, untouched translation/scale, indices and SIMD tails with the pose benchmark or a focused harness.
- [x] **S06 — Graph blending.** In `AnimationRuntime.cpp` gate native two-pose and n-way blending, normalization and synchronization. Leave additive work for S07. Verify stock fallback for missing native data and unchanged on-path dispatch for valid inputs.
- [x] **S07 — Additive poses.** Trace additive accumulation in `AnimationRuntime.cpp`, `AnimationRuntime.ispc` and `NativeFP32Pose.cpp`. Gate native dispatch and writeback together. Check identity, zero weight and nonzero weight against the corresponding reference; preserve unsupported-mode fallbacks.
  - Deferred: frozen native additive rotation differs from stock, including for identity and partial weights, in a focused kernel probe.
- [x] **S08 — Space conversions.** Gate native local/component conversions in `AnimNodeSpaceConversions.cpp` and related context methods. Verify both directions use the correct source pose and stock mode does not synchronize a second buffer.
  - Deferred: native component-space writeback may leave local-space flags stale; source-level finding, not runtime-reproduced.
- [x] **S09 — Skinned evaluation.** Compare `SkeletalMeshComponent.cpp`, `SkinnedAsset.h` and `SkinnedAsset.cpp`. Restore stock evaluation when off; avoid temporary native arrays there. Verify matching declarations/definitions, required-bone handling and final output type in both modes.
  - Deferred: the on-mode native path may copy unwritten non-required bones and lacks stock required-bone diagnostics. Source-level findings, not runtime-reproduced.
- [x] **S10 — Sequence evaluation.** Trace `AnimNode_SequencePlayer.cpp` through `AnimationDecompression.cpp`. Gate native pose binding, initialization, `AnimBP3f` selection and writeback. Verify off never requests native decoding; on retains supported and unsupported codec paths, reference and additive poses.
  - Deferred: native decoding may overwrite the separately decoded root or an authored reference pose with its initialized value. Source-level findings, not runtime-reproduced.
- [x] **S11 — ACL codecs.** Audit `ACLDecompressionImpl.h`, `AnimBoneCompressionCodec_ACLBase.h` and all four changed codec `.cpp` files (ACL, Custom, Database, Safe). Gate format support and native writer selection consistently. Compile each variant and verify stock requests still use the original writer.
  - Deferred: native mapping checks can reject unused scale mappings for clips without scale. Source-level finding, not runtime-reproduced.
- [x] **S12 — Decompression contract.** Reconcile `AnimEnums.h` and `AnimBoneDecompressionData.h` with all format-count consumers. Preserve stock enum values, counts, constructors and data layout when off. Check native buffer type/count when on. Verify generated/reflected declarations if affected; do not conditionally renumber serialized values.
- [x] **S13 — Pose storage.** Audit `AnimNodeBase.h/.cpp`, `AnimationPoseData.h/.cpp` and `BoneContainer.h`. Remove migrated members, allocations, resets and copies from off mode, guarding remaining references together. Compare context size/alignment with stock and verify on-mode pose lifetime, copy and reset behavior.
  - Deferred: native context copy, assignment and reset paths can leave storage empty or stale. Source-level findings, not runtime-reproduced.
- [x] **S14 — Native helper audit.** Review `NativeFP32Pose.h/.cpp`, `NativeFP32PoseNormalization.cpp` and `RawFloatTransform.isph`. Check all callers after S04–S13. Resolve orphan references, missing includes or disabled-mode work without removing needed benchmark exports. Compile helper units and check for unresolved symbols in affected modules.
- [x] **S15 — Animation checkpoint.** Run `Engine\Source\Programs\AnimationPoseBenchmark\build.ps1` per its README. Verify which Git revision it actually compares, distinguish live vs explicit native exports, and check stock/default results. Exercise sequence → graph → skeletal output with ACL and a fallback case in a matching build. Record correctness separately from timings; a kernel benchmark alone does not test graph integration.
  - Deferred: the frozen benchmark script references unavailable revision `9327eb956` in this checkout; the S15 checkpoint was owner-confirmed without supplied case details.

### Chaos and engine interface — use UE_FP32_CHAOS

- [x] **S16 — Bounds kernels.** In `ChaosCore\Private\Chaos\AABB.ispc` compare the first experiment and later mixed transforms. Restore stock arithmetic for original exports when off; keep raw on-mode behavior and standalone benchmark exports. Compile both modes and compare transformed bounds for rotated/scaled inputs.
- [x] **S17 — Physics types.** Audit `ChaosCore` headers `Real.h`, `Core.h`, `AABB.h` and Chaos headers `DynamicParticles.h`, `PBDParticles.h`, `RigidParticles.h`, `AABBTree.h`. Trace aliases and conversion consumers. Gate actual changed choices, not comments or inert aliases. Verify default `FReal` remains double and stock container layouts do not change.
- [x] **S18 — Solver layout.** Trace `PBDCollisionSolver.ispc` exported `FSolverBody` to its C++ producers and consumers. Select the correct rotation and position field types per reference. Verify size, alignment and field offsets across the boundary in both modes plus a representative collision. Stop on mismatch; compilation alone is insufficient.
  - Deferred by owner: measured ISPC and C++ solver layouts differ; no active ISPC body transfer was identified. See S18 results before adding a consumer.
- [x] **S19 — Integration bounds.** In `PBDRigidsEvolutionGBF.cpp` cover both the original migration and follow-up cast fix. Gate bounds and velocity inflation arithmetic as a unit. Check stationary and moving bodies against each reference, including the precision of intermediates.
- [x] **S20 — Physics interface.** In `PhysicsCore\Private\ChaosEngineInterface.cpp` restore stock radial force and impulse intermediates when off. Preserve migrated arithmetic when on. Check both operations, including zero distance and falloff behavior.
- [x] **S21 — Chaos checkpoint.** Run `Engine\Source\Programs\ChaosAABBBenchmark\build.ps1` and the executable per README. Identify which exports actually exercise the switch. Check numerical deltas and containment against the reference, and run a matching Chaos simulation smoke test. Record raw FP32 deviations; do not add compensation.

### Release checks for the switch

- [x] **S22 — Coverage review.** Revisit S01's index against the current tree. Account for every hunk as gated, inert, benchmark-only or documentation. Search for unguarded allocations, narrowing in stock exports and mismatched declarations. Resolve omissions in their original task before advancing.
- [x] **S23 — Matrix validation.** Exercise all four rows with targeted UBT builds for affected Engine, ACLPlugin, ChaosCore, Chaos and PhysicsCore consumers and their ISPC dependencies. Verify actual dispatch and layouts, not just macro values. Repeat default after stock to catch stale generated output. Record commands and failures per row; request owner-run builds if a full target is required.
- [ ] **S24 — Runtime comparison and handoff.** With matching binaries compare stock and default on the same TopDown scene, settings and workload. Record hardware, sample counts, warm-up, repeated animation/physics timings and correctness observations. Distinguish unavailable data from measured results. Restore default settings, update status, list remaining risks and stop. Do not start global precision work.

### Future milestones — not authorized by S01–S24

Require explicit owner approval and a new scoped assignment before starting these. Keep the stock build available throughout. Split large compatibility fixes by failing module before assigning them.

- [ ] **S25 — Core dependency audit only.** Map `MathFwd.h`, `LargeWorldCoordinates.h`, scalar defaults, overload collisions, ISPC layouts, reflection and archive assumptions. Define compatibility checks and a rollback-by-switch strategy before editing types.
- [ ] **S26 — Core alias family.** Introduce one conditional default scalar for vectors, rotation, planes, transforms, matrices and bounds together. Preserve explicit float/double aliases. Check type identity, size and alignment in both modes.
- [ ] **S27 — Math compatibility.** Resolve duplicate specializations, overloaded APIs and SIMD assumptions, including migrated `FTransform3f` overloads. Check vectorized and non-vectorized math and ISPC contracts.
- [ ] **S28 — Reflection.** Reconcile UHT, `NoExportTypes.h`, properties and Blueprint pins. Verify generated code and representative Blueprint loading in both builds.
- [ ] **S29 — Persistence.** Audit serialization, versioning and network boundaries. Verify existing assets load and round-trip without modifying original assets. Document incompatible formats before changing them.
- [ ] **S30 — Rendering and LWC.** Audit CPU/shader precision boundaries and large-world conversions. Validate representative scenes and shader permutations before removing conversions.
- [ ] **S31 — Chaos defaults.** Independently address `FRealSingle` collisions and ISPC layouts before switching `Chaos::FReal`. Verify particle, broad-phase and solver paths with physics tests.
- [ ] **S32 — Simplify animation.** Remove redundant dual storage and conversions only where default transforms now match native storage. Recheck graph, ACL and skeletal output and allocations in both modes.
- [ ] **S33 — SIMD optimization.** Profile before changing AVX2 batching, lane utilization or storage. Compare kernels and end-to-end performance against S24; keep only measured improvements.
- [ ] **S34 — Final integration.** After compatibility checks, make Core follow the master switch. Obtain approval for broad editor/plugin and packaged-game builds. Validate both modes, assets and performance; publish results in this file.

## Project goals

**Objective:** Improve CPU performance, memory bandwidth and SIMD utilization by replacing double-precision calculations and storage with native FP32 throughout animation, Chaos physics and eventually core engine math.
Large World Coordinates should use the FP32 flow when disabled.
Decisions made:
- Prioritize raw FP32 performance over precision. Game design will accommodate precision limitations.
- Avoid intermediate FP32/FP64 conversions.
- Use ISPC with AVX2.
- Do not introduce precision compensation or additional world-origin-rebasing functionality.
- Implement incrementally and benchmark. Commit only when explicitly requested by the owner.
- Work in the existing Git repository without creating branches, pull requests, worktrees etc.

## Compilation hints
Use PowerShell from the repository root. Do not compile the whole engine without explicit permission. Prefer single files or modules.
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

### Full incremental build (owner approval only)
& $Build TopDownEditor Win64 Development "-Project=$Project" -WaitMutex

## Historical reference only — not the assignment list

The following tables preserve earlier investigation notes. Their IDs overlap and some file suggestions differ from the actual implementation. Use the S01 index and Git diff for current paths.

### Initial implementation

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

### Phase A — Native FP32 animation pipeline

Native storage coexists with double-precision `FCompactPose`. Runtime validation and benchmarks are tracked in S15 and S24.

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

### Phase B — Selected Chaos FP32 paths

`Chaos::FReal` still defaults to double. Retain solver paths that already use FP32.

**Progress:** B1 established that a direct `Chaos::FReal` switch to float is blocked by existing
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
| B1 | Investigate switching Chaos default `FReal` to float | `ChaosCore\Public\Chaos\Real.h` |
| B2 | Port particle position and velocity storage | `Particles.h`, `ParticleHandle.h` |
| B3 | Port rigid-body transformations | `RigidTransform.h`, `Rotation.h` |
| B4 | Complete native FP32 AABB storage and processing | `AABB.h`, `AABB.ispc` |
| B5 | Port broad-phase collision processing | `AABBTree.h`, `SpatialAcceleration.h` |
| B6 | Port narrow-phase collision calculations | `Collision\*.cpp`, `Collision\*.ispc` |
| B7 | Remove remaining double-precision solver operations | `PBDCollisionSolver.cpp`, `PBDCollisionSolver.ispc` |
| B8 | Port rigid-body integration | `PBDRigidsEvolutionGBF.cpp` |
| B9 | Remove unnecessary engine-to-Chaos conversions | `ChaosEngineInterface.cpp`, `PhysicsInterfaceUtils.cpp` |
| B10 | Run existing Chaos performance benchmark | `BenchmarkSuite` |

### Phase C — Core math and LWC disabling
The goal is to have FP32 pipeline working when large world coordinates are turned off.
**Later.** Changing fundamental engine types carries the highest compatibility and recompilation risk. Measure isolated animation and physics improvements first.

| ID | Task | Files |
|---|---|---|
| C1 | Change default vector precision | `MathFwd.h`, `Vector.h` |
| C2 | Change default quaternion and rotation precision | `Quat.h`, `Rotator.h` |
| C3 | Change default transform precision | `Transform.h`, `TransformVectorized.h`, `TransformNonVectorized.h` |
| C4 | Change default matrix precision | `Matrix.h`, `MathFwd.h` |
| C5 | Change bounding-volume precision | `Box.h`, `Sphere.h`, `BoxSphereBounds.h` |
| C6 | Resolve float/double overload and template conflicts | `UnrealMathUtility.h`, `VectorRegister.h` |
| C7 | Resolve reflection and Blueprint type compatibility | `NoExportTypes.h`, `UnrealType.h` |
| C8 | Preserve existing asset serialization compatibility | `Archive.h`, math serialization operators |
| C9 | Remove unnecessary LWC rendering conversions | `LargeWorldRenderPosition.h`, `DoubleFloat.ush`, `LargeWorldCoordinates.ush` |
| C10 | Compile all affected engine modules and plugins | Engine source tree |

### Phase D — SIMD optimization

**After native FP32 data flow is established.** AVX2 provides eight FP32 lanes versus four FP64 lanes per 256-bit register. Actual gains depend on occupancy, memory layout and workload.

| ID | Task | Files |
|---|---|---|
| D1 | Verify generated AVX2 instructions | Generated ISPC object files |
| D2 | Batch multiple AABB transformations | `AABB.ispc`, `AABB.h` |
| D3 | Improve SIMD lane occupancy in animation kernels | `AnimationRuntime.ispc`, `BonePose.ispc` |
| D4 | Investigate structure-of-arrays layouts | `NativeFP32Pose.h`, Chaos particle storage |
| D5 | Remove redundant loads, stores and conversions | `RawFloatTransform.isph`, affected `.ispc` files |

## Working principles

- Use raw FP32 calculations without conservative precision compensation.
- Avoid FP32 ↔ FP64 conversions inside processing pipelines.
- Preserve existing interfaces until their consumers are migrated.
- Compile individual modules whenever possible.
- Leave changes uncommitted unless explicitly instructed otherwise.
- Measure actual performance before expanding the migration.
- Do not add world-origin-rebasing functionality for now.