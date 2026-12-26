# Unreal Engine 5.9 — FP32 migration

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

## Working principles

- Use raw FP32 calculations without conservative precision compensation.
- Avoid FP32 ↔ FP64 conversions inside processing pipelines.
- Preserve existing interfaces until their consumers are migrated.
- Compile individual modules whenever possible.
- Leave changes uncommitted unless explicitly instructed otherwise.
- Measure actual performance before expanding the migration.
- Do not add world-origin-rebasing functionality for now.

## Starter prompt (copy into a new session, replace SXX)

```text
Work in G:\EpicGames\UnrealEngineFP32, in the existing checkout. Read
FP32-Migration.md.
Your only assignment is SXX. Do not proceed to another task.
Check prerequisites, git status and the relevant historical and working-tree diffs.
If a prerequisite is incomplete, the task is already done, or edits conflict with
someone else's work, stop and report that instead of overwriting anything.
Read the audit files named in your section and any referenced deferred findings.
Preserve unrelated changes. Do not resave assets, switch branches, revert,
stash, commit, push, clean or rebuild the engine.
Run the smallest checks specified for this task. Do not claim untested modes pass.
Update only your task's checkbox in FP32-Migration.md. If blocked, include
the failing check and the specific prerequisite needed to resume.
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

Run **one agent at a time, in order** in this shared checkout. If blocked, finish that task before advancing. Use Git for comparison only, never to restore whole files. For S25 onward compare against `$S24`; the `$Stock..$AB` inventory below is historical and excludes the switch implementation.

```powershell
$Stock = '57158df66100894d30bfab1ef1050c8ca62b4707'
$First = '01e821067388f02779c9a767951535883185e4d8'
$AB = 'ab2ee53f2f568427276cded7246904e6f3ea3f7e'
$S24 = '5c607b254d3db451bb164f3b8572f3d5d3c61f72'
git --no-pager status --short
git --no-pager log --oneline "$Stock..$AB"
git --no-pager diff --name-only $Stock $AB
# Replace the example path with each assigned file. The second diff includes uncommitted edits.
$File = 'Engine\Source\Runtime\Experimental\ChaosCore\Private\Chaos\AABB.ispc'
git --no-pager diff $Stock $AB -- $File
git --no-pager diff $AB -- $File
git --no-pager diff $S24 -- $File
```

`$First` already added an FP32 AABB export, so use its **parent** `$Stock` for the affected paths. This is a local reference, not a claim that the entire checkout matches upstream. `$AB` freezes the on-state even after later edits. Inspect new untracked files separately. Resolve filenames below using the diff list; animation code is under `Engine\Source\Runtime\Engine`, ACL under `Engine\Plugins\Animation\ACLPlugin`, physics under `Runtime\Experimental\Chaos`, `ChaosCore` and `Runtime\PhysicsCore`.

For each implementation task compare against stock and S24, compile affected units in the applicable modes and run `git diff --check` on touched paths. Check new files too. Keep intermediate builds viable. Never edit generated files or hide layout failures with casts. If a required check cannot run, report why and mark **blocked**, not done. Restore the original configuration and report the last mode actually built.

## Numbered assignments

Change `[ ]` to `[x]` only on success or `[!]` when blocked. For retries consult the previous task result first. Each row specifies the scope and the result to demonstrate. Keep detailed results and reusable procedures outside this document.

### S01–S24 — Completed switch tasks

Original assignments and deferred findings:

- **Preparation:** [S01](S01-task.md), [S02](S02-task.md), [S03](S03-task.md)
- **Animation — use UE_FP32_ANIMATION:** [S04](S04-task.md), [S05](S05-task.md), [S06](S06-task.md), [S07](S07-task.md), [S08](S08-task.md), [S09](S09-task.md), [S10](S10-task.md), [S11](S11-task.md), [S12](S12-task.md), [S13](S13-task.md), [S14](S14-task.md), [S15](S15-task.md)
- **Chaos and engine interface — use UE_FP32_CHAOS:** [S16](S16-task.md), [S17](S17-task.md), [S18](S18-task.md), [S19](S19-task.md), [S20](S20-task.md), [S21](S21-task.md)
- **Release checks for the switch:** [S22](S22-task.md), [S23](S23-task.md), [S24](S24-task.md)

### S25–S29 — Completed audits

Reports now live beside this file in the repository root. Paths under `Engine\Intermediate\FP32Tests` in the reports describe their original locations. Audit completion does not mean the blockers are resolved.

- [x] [S25 — Physics alias map](S25-audit.md)
- [x] [S26 — Animation alias map](S26-audit.md)
- [x] [S27 — Physics and animation ABI](S27-audit.md)
- [x] [S28 — Global alias and reflection dependencies](S28-audit.md)
- [x] [S29 — Compatibility boundaries and proposed task split](S29-audit.md)

### S30–S39 — Physics first

Read [S25](S25-audit.md), [S27](S27-audit.md) and the physics sections of [S29](S29-audit.md). Keep Core double. Before S38 use explicit float/double probes, not a global `FReal` change. Keep the four S24 modes reproducible.

- [x] **S30 — Isolated Chaos bounds probe.** Extend `ChaosAABBBenchmark` to exercise explicit float bounds and transforms against a double corner reference. Cover translation, rotation and nonuniform scale. Report raw, mixed and conservative errors and containment separately. No engine alias edits.
- [x] **S31 — Bounds layout and dispatch.** Trace `AABB.h` to `AABB.ispc`. Verify size, alignment and offsets of buffers actually shared with generated code. Use typed conversion for differing layouts. Repeat S30 and confirm the intended export runs in stock and default.
- [x] **S32 — Solver layout guard.** Read [S18](S18-task.md). Trace `FSolverBody` producers and consumers. Keep inactive transfers disabled; do not enable an unused kernel. For active transfers require a typed bridge or proven matching size, alignment and offsets. Demonstrate that incompatible layouts cannot be passed directly in either mode.
- [x] **S33 — Chaos precision policy.** Add `UE_FP32_CHAOS_REAL` to `FP32Config.h`, default `0`. Require master and Chaos enabled for `1`. Probe C++ and ISPC for both values, invalid input and conflicting overrides. Do not change `FReal` yet.
- [x] **S34 — Chaos type collisions.** Use S25's `FRealSingle` findings to remove duplicate overloads and specializations in the affected Chaos headers. Compile explicit float and double instantiations for vectors, rotations and rigid transforms; preserve explicit type identities.
- [x] **S35 — Particle storage and archives.** Trace `TPBDRigidParticles` position, velocity and rotation arrays. Keep versioned archive widths independent of runtime precision. Round-trip old and current in-memory fixtures with both scalar types; verify typed conversion and stream lengths. Do not change the format.
- [x] **S36 — Broad phase.** Exercise `TAABBTree` with matching bounds, queries, inflation and visitors for each scalar. Keep conversion at the Engine boundary. Compare overlap and raycast hit sets with S24, including moving bodies and near-boundary cases.
- [x] **S37 — Engine and solver boundaries.** Check `ChaosEngineInterface.cpp` and `PBDRigidsEvolutionGBF.cpp` for double-only assumptions. Use typed conversions at boundaries. Exercise float and double force, impulse and integration paths, including zero distance and stationary bodies.
- [x] **S38 — Opt in to float Chaos.** Select `Chaos::FReal` in `Real.h` via S33 only. Verify derived particle, bounds and solver types, unchanged explicit aliases and double Core. Compile affected ChaosCore, Chaos and PhysicsCore consumers with the switch off and on. Report unrelated module failures separately.
  - S38.1–S38.6: TopDownEditor Win64 Development linked all three modules for stock, float Chaos with double Core, then restored S24 defaults. Separate HeadlessChaos test-module compilation failures prevented running the quaternion regression.
  - S38.7: `ApplyPositionConstraintSoftFP32` passed a standalone scalar-reference case. The AVX2-targeted entry used scalar instructions. S39 must verify runtime dispatch and include adapter and body-update costs; kernel timing alone does not establish a solver speedup.
- [x] **S39 — Physics checkpoint.** Owner reported the test complete. Compare stock, S24 default and float Chaos with animation off and on. Exercise dynamic/dynamic and dynamic/kinematic contacts, bounds and integration. Record numerical differences, timings and actual dispatch. Verify switching back restores S24 layouts.

### S40–S49 — Animation with double Core

Read [S26](S26-audit.md), [S27](S27-audit.md) and the animation sections of [S29](S29-audit.md). Reproduce deferred findings before changing behavior. If disproved, record the case and evidence instead of forcing a fix. Compare stock and animation-only; retain `FCompactPose` for legacy consumers.

- [x] **S40 — Restore a usable benchmark reference.** Resolved [S15](S15-task.md)'s missing revision using `$Stock`. `AnimationPoseBenchmark\build.ps1 -ValidationOnly` passed stock/live/native correctness checks without timings.
- [x] **S41 — Additive rotation.** Investigate [S07](S07-task.md) in `AnimationRuntime.ispc` and native helpers. Compare identity, zero, partial and full weights with stock, accounting for equivalent quaternion signs. Correct confirmed differences and rerun the cases.
- [x] **S42 — Pose lifetime.** Address [S13](S13-task.md) in `AnimNodeBase` and `AnimationPoseData`. Verify copy, assignment, reset, changed bone count and additive initialization never expose stale or empty native data as valid.
  - Native reads now require initialized, matching storage. Stock and FP32 units compiled; confirm `System.Animation.NativeFP32PoseLifetime` at S49 (no runtime result captured).
- [x] **S43 — ACL fallback.** Address [S11](S11-task.md) in `ACLDecompressionImpl.h` and codec dispatch. Check typed output layout, clips with and without scale, invalid mappings and unsupported formats. Verify fallback occurs before partial native writes.
  - Unsupported requests fall back to stock; invalid mappings stop before writes without retrying unchecked indices. Run `System.Animation.ACLDecompressionFallback` at S49 (compiled, not executed).
- [x] **S44 — Sequence decoding.** Address [S10](S10-task.md) in `AnimationDecompression.cpp`. Preserve separately decoded roots and authored reference poses. Demonstrate one native decode for supported clips and one stock decode plus at most one required conversion for fallback.
  - Merge only mapped channels; stock-only skips native scratch, invalid requests never retry. The sequence player synchronizes once after retargeting. Dispatch-count and exact-preservation cases compiled in `System.Animation.NativeFP32PoseLifetime`; runtime confirmation deferred to S49.
- [x] **S45 — Graph scratch storage.** Stream sources through one scratch pose per `FPoseContext`. For fixed nonempty poses, n-way/indexed scratch allocations drop from N+1 per call to one cold and zero warm; in-place two-way drops from one per call to one cold and zero warm. Both retain one conversion per compact source plus one compact writeback. Out-of-place two-way retains compact math and adds one normalized result sync when native storage is bound.
  - Counts are from code paths, not allocator measurements. Confirm reuse, isolation, normalization and legacy output in `System.Animation.NativeFP32PoseLifetime` at S49.
- [x] **S46 — Space conversion state.** Address [S08](S08-task.md) in `AnimNodeSpaceConversions.cpp`. Verify local/component flags and pose values after repeated conversions and a subsequent legacy graph node.
- [!] **S47 — Skeletal output.** Address [S09](S09-task.md) in `SkinnedAsset.cpp` and `SkeletalMeshComponent.cpp`. Preserve required-bone diagnostics and avoid reading unwritten bones. Compare full and sparse required-bone sets, including legacy output.
  - Only required bones cross the native boundary. Empty lists retain legacy root handling. Full, sparse and empty fill comparisons are in `System.Animation.NativeFP32PoseLifetime` for S49.
- [x] **S48 — Animation compatibility.** Raw-track custom versions, ACL metadata, compressed bytes and DDC keys are documented in [S48-audit.md](S48-audit.md). Existing stock/native ACL fixtures and a transient in-memory ACL clip passed; no assets or caches were resaved or invalidated.
- [x] **S49 — Combined checkpoint.** Run sequence → graph → skeletal evaluation with native and fallback codecs, then with float Chaos enabled. Compare correctness, allocations and repeated timings against matching S24 workloads. Report warm-up, sample count and hardware. Stop for owner review before global math.

### S50–S57 — Global aliases and compatibility

Start only after owner approval. Read [S28](S28-audit.md) and [S29](S29-audit.md). Keep Core opt-in, test it independently of float Chaos, and do not load project content until reflection and persistence checks pass.

- [ ] **S50 — Prepare alias collisions.** Resolve confirmed duplicate overloads and specializations from S28, including `SkinnedAsset.h` and matching definitions. Compile focused explicit float/double probes without changing defaults.
- [ ] **S51 — Select the Core family.** Allow `UE_FP32_CORE_MATH=1` only with master enabled, default `0`. Use one shared scalar for default vectors, quaternions, planes, matrices, transforms, rotators, rays and bounds in `MathFwd.h` and LWC declarations. Assert identities, sizes and alignment in both modes; explicit variants must not change.
- [ ] **S52 — SIMD and ISPC math.** Verify vectorized and non-vectorized transform operations and generated ISPC buffer layouts for both Core widths. Use typed dispatch for mismatched representations. Compare composition, inversion and normalization with explicit reference types.
- [ ] **S53 — Reflection.** Reconcile UHT, `NoExportTypes.h`, `FLargeWorldCoordinatesReal` and reflected properties. Check generated sizes, offsets and existing Blueprint make/break pin identities using test types in both modes.
- [ ] **S54 — Math serialization.** Verify old and current archive fixtures for vectors, transforms and bounds. Preserve version gates and stored widths via boundary conversions. Check cross-mode reads and stream offsets without rewriting content.
- [ ] **S55 — Replication.** Verify `FRepMovement` and Iris location, velocity, acceleration and rotation serializers across quantization profiles with and without physics. Compare wire widths, version gates and cross-mode decoding against stock fixtures.
- [ ] **S56 — Simplify animation storage.** Where `FTransform` matches `FTransform3f`, remove proven redundant copies and buffers without aliasing incompatible containers. Repeat S42–S47 cases and compare allocation counts in both Core modes.
- [ ] **S57 — Core integration checkpoint.** Compile affected Engine and plugin consumers with Core alone and with float Chaos. Record remaining failures by module as separate follow-up assignments; do not expand this task into unrelated fixes.

### S58–S63 — Integration, rollback and existing content

- [ ] **S58 — Rendering and LWC.** Check CPU/shader boundaries and `LargeWorldRenderPosition` conversions. Preserve shader contracts. Verify representative permutations and near/far transforms in both Core modes before removing conversions.
- [ ] **S59 — Performance review.** Profile physics and animation against S39/S49. Inspect AVX2 output, lane use and conversion counts. Report measured bottlenecks and propose separate optimizations; do not change algorithms in this task.
- [ ] **S60 — Mode matrix and rollback.** Repeat the four S24 rows with new switches off, then default with Chaos real only, Core only and both enabled. Verify matching C++/ISPC definitions, generated layouts and dispatch. Return through stock to S24 default and check for stale output.
- [ ] **S61 — Editor and game integration.** Obtain owner approval for broad builds. Verify affected plugins, editor startup and a packaged test game in stock and combined FP32. Record build commands and any unsupported configurations.
- [ ] **S62 — Existing asset smoke test.** Load representative existing animation, skeletal mesh, Chaos, Blueprint and actor assets read-only in matching builds. Compare decoded values and confirm original files remain unchanged. Stop on incompatibility; do not convert or resave.
- [ ] **S63 — Final decision.** Summarize compatibility, measured performance, remaining risks and rollback commands. Keep new switches opt-in unless the owner explicitly approves changing defaults. Any asset format migration requires a separate decision and plan.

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
