# Unreal Engine 5.9 — FP32 migration

**Status as of 2026-12-24:** S01–S24 complete. The switchable animation and selected Chaos paths at `5c607b254d3db451bb164f3b8572f3d5d3c61f72` are the new comparison baseline. Core math and `Chaos::FReal` still default to double. S24 was owner-confirmed; this file contains no measured speedup.

**Start here:** S25–S29 audits are complete. Review the [proposed S30–S43 backlog](S29-audit.md#consolidated-implementation-backlog) before assigning implementation. Prioritize physics and animation before global math. Change default aliases, never the meaning of explicit `*f` or `*d` types. Asset format changes are optional and last.

## Starter prompt (copy into a new session, replace SXX)

```text
Work in G:\EpicGames\UnrealEngineFP32, in the existing checkout. Read root AGENTS.md
first and follow its license notice requirements before using engine code. Then read
FP32-Migration.md, especially the switch contract and task rules.
Your only assignment is SXX. Do not proceed to another task.
Check prerequisites, git status and the relevant historical and working-tree diffs.
If a prerequisite is incomplete, the task is already done, or edits conflict with
someone else's work, stop and report that instead of overwriting anything.
For S25–S29, produce the requested audit report only; do not edit engine code,
configuration or assets. For implementation tasks, perform only the assigned work.
Preserve unrelated changes. Do not
switch branches, revert, stash, commit, push, clean or rebuild the engine.
Run the smallest checks specified for this task. Do not claim untested modes pass.
Update only your task's status in FP32-Migration.md and, for audits, add the
report path next to that status so the next agent can find it.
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

For each implementation task compare both branches with their references, compile affected units in both applicable modes using S03's procedure, and run `git diff --check` on touched paths. Check new files too. Until S20, only the completed paths are expected to switch. Keep intermediate builds viable: gate consumers before removing storage or declarations. Never edit generated files or hide layout failures with casts. If a check cannot run, report why and mark **blocked**, not done. Leave defaults enabled and report the last mode actually built.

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

### Roadmap after S29 — not executable assignments yet

Use the audit findings to size and number these stages before assigning implementation. Keep the four S24 modes reproducible. New switches are proposals, not currently supported settings.

1. **Physics first.** Prepare Chaos overloads and C++/ISPC layouts. Introduce an opt-in `UE_FP32_CHAOS_REAL` defaulting to `0`, requiring both master and Chaos enabled. Select `Chaos::FReal` through `FRealSingle` or `FRealDouble`; keep both explicit types intact. Leave global Core aliases double. Verify particle storage, broad phase, contacts, integration and Engine boundaries against S24.
2. **Animation before global Core.** Use existing native storage and precision-selected internal aliases where supported. Remove avoidable copies in decoding, blending and skeletal evaluation. Preserve required compact-pose synchronization and fallback paths. Measure animation and physics separately and together before expanding scope.
3. **Global Core and required compatibility.** Prepare collisions first, then allow an opt-in `UE_FP32_CORE_MATH=1` in `FP32Config.h` with master enabled. Select a shared default scalar for the whole math family. Keep `FVector3f`, `FVector3d`, `FTransform3f`, `FTransform3d` and all other explicit variants unchanged. Validate reflection, serialization boundaries and networking before loading existing content. Revisit animation immediately once `FTransform` matches native storage; remove redundant buffers only where proven safe.
4. **Remaining engine integration.** Resolve other modules, plugins, rendering and LWC boundaries in small assignments. Profile SIMD and memory traffic. Verify stock and migrated editor/game builds and compare against S24 using the same workload. Do not make new defaults follow the master until compatibility and rollback are demonstrated.
5. **Assets last, only if necessary.** Prefer unchanged on-disk formats indefinitely. Treat format changes, bulk conversion or resaving as a separate owner decision, never a prerequisite for runtime FP32. If existing assets cannot be read safely, block the affected mode and report the issue rather than rewriting content.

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

## Working principles

- Use raw FP32 calculations without conservative precision compensation.
- Avoid FP32 ↔ FP64 conversions inside processing pipelines.
- Preserve existing interfaces until their consumers are migrated.
- Compile individual modules whenever possible.
- Leave changes uncommitted unless explicitly instructed otherwise.
- Measure actual performance before expanding the migration.
- Do not add world-origin-rebasing functionality for now.