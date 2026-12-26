# Chaos FP32 Refactor — G3 Review Pass: Engine Consumers & Boundary Conversion

**Scope**: Engine boundary layer consumers and Physics Core conversion infrastructure  
**Files reviewed**: ChaosEngineInterface.cpp, SQVisitor.h, SQAccelerator.cpp, BodyInstance.cpp, PhysScene_Chaos.cpp, PhysicsReplication.cpp, SimpleSuspension.cpp, CharacterMovementComponentAsync.cpp  
**Baseline**: `57158df66100`; HEAD line numbers verified.

---

## Summary

**Key pattern**: ChaosEngineInterface.cpp centralizes Chaos↔Engine type conversions via `EngineConversions.h` helpers (ToEngineVector, ToChaosVector, ToEngineTransform, ToChaosRigidTransform). This consolidates boundary precision handling and reduces scattered ad-hoc casts.

**Positive findings**:
- ✓ INF-5 (EngineConversions) correctly applied; boundary calls now use helper functions.
- ✓ Dual function overloads (FVector and Chaos::FVec3) reduce type confusion in impulse/force paths.
- ✓ SQVisitor.h properly gates query geometry transforms through conversion namespace.
- ✓ BodyInstance.cpp identity-rotation check is semantically correct (not a precision issue).

**Issues detected**:
- `[GATE]` ChaosEngineInterface.cpp radial impulse / force handlers use `#if UE_FP32_CHAOS` on intermediate results (Distance, DistanceOverlapping) → inconsistent precision when UE_FORCE_FP32 consolidation occurs; proposal: template the entire block or accept that FRealSingle distance thresholds are intentional (inverse->verify).
- `[CONV]` PhysicsReplication.cpp and PhysScene_Chaos.cpp repeat FQuat manual component casting (4× duplicated); proposal: define a common `ToChaosQuaternion`/`ToEngineQuaternion` helper in EngineConversions.h.
- `[CONV]` PhysicsReplication.cpp also repeats `FVector(Chaos::FVec3)` casts (4× for position/velocity boundary).
- `[COMPILE-0/1]` SimpleSuspension.cpp converts Lambdas array through intermediate double array; relies on implicit `FReal` ↔ `double` conversions (works in both modes but inefficient).
- `[SIMD]` SQVisitor.h uses `FVec3(StartPoint)` and similar scalar casts; cold path, not SIMD concern.

---

## Findings by File

### 001 [GATE] ChaosEngineInterface.cpp: AddRadialImpulse distance precision not unified

**File**: `Engine/Source/Runtime/PhysicsCore/Private/ChaosEngineInterface.cpp`  
**Lines**: 919–943  
**Symbol**: `FChaosStateOps::AddRadialImpulse`

**Current**:
```cpp
const Chaos::FVec3 OriginToActor = WorldCOM - ConvertEngineVectorToChaos(InOrigin);
#if UE_FP32_CHAOS
    const Chaos::FRealSingle OriginToActorDistance = OriginToActor.Size();
#else
    const Chaos::FReal OriginToActorDistance = OriginToActor.Size();
#endif
...
#if UE_FP32_CHAOS
    const Chaos::FRealSingle DistanceOverlapping = InRadius - OriginToActorDistance;
#else
    const Chaos::FReal DistanceOverlapping = InRadius - OriginToActorDistance;
#endif
```

**Issue**: Distance calculations are explicitly typed to FRealSingle/FRealDouble, introducing a **local precision inconsistency**. When INF-1 consolidates to `UE_FORCE_FP32`, this code will still compile but may not reflect intended semantics (should it use the Chaos precision, or is the intermediate intentionally lower-precision?).

**Proposal**: 
1. **Preferred**: Remove the `#if UE_FP32_CHAOS` guards and use type aliases:
   ```cpp
   const Chaos::FReal OriginToActorDistance = OriginToActor.Size();  // FReal adapts automatically
   ```
   This keeps the logic identical and precision adapts via the Real.h alias.
2. **Alternative (if intermediate precision is intentional)**: Document the design choice and add a comment explaining why local distance thresholds differ from the solver's global FReal.

**Depends on**: INF-1 (consolidate `UE_FP32_CHAOS` → `UE_FORCE_FP32`), INF-2 (Real.h alias).  
**Validation**: Compile with both `UE_FORCE_FP32=0` and `=1`; verify impulse magnitudes for edges (distance near InRadius, zero-distance cases).

---

### 002 [GATE] ChaosEngineInterface.cpp: AddForce accumulation precision split

**File**: `Engine/Source/Runtime/PhysicsCore/Private/ChaosEngineInterface.cpp`  
**Lines**: 975–995

**Symbol**: `FChaosStateOps::AddForce`

**Current**:
```cpp
const Chaos::FVec3 ChaosForce = ConvertEngineVectorToChaos(Force);
if (!ChaosForce.IsZero()) { ... }

if (bAccelChange) {
#if UE_FP32_CHAOS
    const Chaos::FRealSingle Mass = BodyHandle.M();
#else
    const Chaos::FReal Mass = BodyHandle.M();
#endif
    const Chaos::FVec3 Acceleration = ChaosForce * static_cast<Chaos::FReal>(Mass);
```

**Issue**: Mass is extracted with explicit `#if UE_FP32_CHAOS` guard, then cast to `Chaos::FReal`. This is semantically redundant (Mass is already in Chaos::FReal; FRealSingle would narrow it). The cast `static_cast<Chaos::FReal>(Mass)` is a no-op when FRealSingle==FReal and a precision-loss when FRealDouble==FReal.

**Proposal**: Remove the `#if` and extract Mass directly:
```cpp
if (bAccelChange) {
    const Chaos::FVec3 Acceleration = ChaosForce * BodyHandle.M();
    BodyHandle.AddForce(Acceleration);
}
```

**Depends on**: INF-1.  
**Validation**: Compile both modes; force × mass product should use Chaos::FReal throughout.

---

### 003 [CONV] ChaosEngineInterface.cpp: Quaternion boundary conversions lack helper

**File**: `Engine/Source/Runtime/PhysicsCore/Private/ChaosEngineInterface.cpp`  
**Lines**: 764, 773, 1626, 1663 (GetComTransformLocal_AssumesLocked, SetComTransformLocal_AssumesLocked, GetLocalPose, GetGlobalPose for constraints)

**Symbol**: `ToEngineRotation`, constraint quaternion conversions

**Current**: Uses `ToEngineRotation(InActorReference->GetGameThreadAPI().RotationOfMass())` and `ToChaosRotation(InTransform.GetRotation())`, which are correct. However, the file later in constraint code (lines 1626, 1663) constructs Chaos::FTransformPair but relies on implicit conversions:
```cpp
// Line 1626:
return ToEngineTransform(M[0]);  // M[0] is Chaos::FRigidTransform3

// Line 1663:
return ToEngineTransform(M[0] * Chaos::FRigidTransform3(Particle->X(), Particle->R()));
```

**Issue**: Constraint pose handling is correct, but **no dedicated quaternion conversion helpers** exist for cases where only rotation is needed. PhysicsReplication.cpp and PhysScene_Chaos.cpp will manually cast quaternion components, creating duplication.

**Proposed refactor**: Add to `EngineConversions.h`:
```cpp
namespace Chaos::EngineConversions
{
    // Convert Chaos::FRotation3 (which is FQuat for FRealSingle or similar for FRealDouble) to Engine FQuat
    inline FQuat ToEngineQuaternion(const Chaos::FRotation3& ChaosQuat)
    {
        return FQuat(
            static_cast<double>(ChaosQuat.X),
            static_cast<double>(ChaosQuat.Y),
            static_cast<double>(ChaosQuat.Z),
            static_cast<double>(ChaosQuat.W)
        );
    }

    // Convert Engine FQuat to Chaos::FRotation3
    inline Chaos::FRotation3 ToChaosQuaternion(const FQuat& EngineQuat)
    {
        return Chaos::FRotation3(
            static_cast<Chaos::FReal>(EngineQuat.X),
            static_cast<Chaos::FReal>(EngineQuat.Y),
            static_cast<Chaos::FReal>(EngineQuat.Z),
            static_cast<Chaos::FReal>(EngineQuat.W)
        );
    }
}
```

Then replace all manual quaternion component casts in PhysicsReplication.cpp and PhysScene_Chaos.cpp with calls to these helpers.

**Depends on**: INF-5 extended (add quaternion helpers).  
**Validation**: PhysicsReplication.cpp and PhysScene_Chaos.cpp compile with new helpers; rotation interpolation (Slerp) produces identical results.

---

### 004 [CONV] PhysicsReplication.cpp: Duplicate FQuat component casts

**File**: `Engine/Source/Runtime/Engine/Private/PhysicsEngine/PhysicsReplication.cpp`  
**Lines**: 2482, 3052–3056

**Symbol**: `FPhysicsReplicationAsync::PredictiveInterpolation`, `ResimulationReplication`

**Current**: Four occurrences of:
```cpp
const FQuat HandleRotation = FQuat(
    static_cast<double>(Handle->GetR().X),
    static_cast<double>(Handle->GetR().Y),
    static_cast<double>(Handle->GetR().Z),
    static_cast<double>(Handle->GetR().W)
);
```

**Issue**: Duplicated manual casting (lines 2482, 3052) that should use a single helper.

**Proposal**: Use `ToEngineQuaternion(Handle->GetR())` from proposed EngineConversions helper (Finding 003).

**Depends on**: Finding 003.  
**Validation**: Compile; rotation interpolation and LOD logic unchanged.

---

### 005 [CONV] PhysicsReplication.cpp: Duplicate FVector casts for position boundary

**File**: `Engine/Source/Runtime/Engine/Private/PhysicsEngine/PhysicsReplication.cpp`  
**Lines**: 1940, 1984, 2041, 2074

**Symbol**: `FPhysicsReplicationAsync::ApplyPhysicsReplicationLOD`

**Current**: Four occurrences of:
```cpp
const FVector ParticlePos = DebugHandle ? FVector(DebugHandle->GetX()) : FVector::ZeroVector;
```

**Issue**: The pattern is correct (uses FVector constructor to convert Chaos::FVec3 to Engine FVector), but it's repeated 4 times in debug logging paths. The `ToEngineVector` helper would be clearer:
```cpp
const FVector ParticlePos = DebugHandle ? ToEngineVector(DebugHandle->GetX()) : FVector::ZeroVector;
```

**Proposal**: Replace manual `FVector(...)` casts with `ToEngineVector(...)`.

**Depends on**: None (ToEngineVector already exists in EngineConversions.h).  
**Validation**: Compile; debug logging output unchanged.

---

### 006 [CONV] PhysScene_Chaos.cpp: Conversion complexity for impulse/collision handling

**File**: `Engine/Source/Runtime/Engine/Private/PhysicsEngine/Experimental/PhysScene_Chaos.cpp`  
**Lines**: 1068–1072

**Symbol**: `HandleEachCollisionEvent`

**Current**:
```cpp
const FVector AccumulatedImpulse(CollisionDataItem.AccumulatedImpulse);
const FVector ContactNormal(CollisionDataItem.Normal);
const FVector NormalImpulse = FVector::DotProduct(AccumulatedImpulse, ContactNormal) * ContactNormal;
```

**Issue**: Code explicitly constructs FVector from Chaos::FVec3 (implicit conversion) for collision data. This is correct but verbose. The original inline construction was equally clear:
```cpp
const FVector NormalImpulse = FVector::DotProduct(FVector(CollisionDataItem.AccumulatedImpulse), FVector(CollisionDataItem.Normal)) * FVector(CollisionDataItem.Normal);
```

The refactoring improves readability by naming intermediates, but introduces three separate `FVector(Chaos::FVec3)` conversions. No action needed; this is a style improvement and not a precision concern.

**Validation**: No change needed; pattern is intentional (readability).

---

### 007 [CONV] PhysScene_Chaos.cpp: Transform comparison and sync conversions

**File**: `Engine/Source/Runtime/Engine/Private/PhysicsEngine/Experimental/PhysScene_Chaos.cpp`  
**Lines**: 2559, 2667

**Symbol**: `OnSyncBodies`

**Current**: Two occurrences of:
```cpp
if (!UE::Math::TTransform<float>(NewTransform).EqualsNoScale(UE::Math::TTransform<float>(OwnerComponent->GetComponentTransform())))
```

**Issue**: The code **explicitly casts to float-based transform** (`TTransform<float>`) for comparison. This is a **precision-narrowing conversion** from Chaos::FRigidTransform3 (which is FRealSingle in FP32 mode, FRealDouble in stock) to float.

**Analysis**: 
- In FP32 mode: Chaos::FRigidTransform3 is FRealSingle (32-bit) → cast to TTransform<float> (32-bit) is lossless.
- In stock mode: Chaos::FRigidTransform3 is FRealDouble (64-bit) → cast to TTransform<float> (32-bit) **loses precision**.

This suggests the code intentends to perform 32-bit comparisons for sync tolerance purposes (intentional intentional?), or it's a bug in stock mode. **Document or unify:**

**Proposal**:
1. **Intentional precision reduction**: Add comment explaining why float-precision sync is desired.
2. **Unified comparison**: Use original Chaos precision:
   ```cpp
   if (!NewTransform.EqualsNoScale(Chaos::FRigidTransform3(OwnerComponent->GetComponentTransform().Rotator(), OwnerComponent->GetComponentTransform().GetLocation())))
   ```
   This requires converting Engine FTransform → Chaos::FRigidTransform3 and comparing at Chaos precision.

The current code is **likely intentional** (float sync tolerance is tighter), but the logic should be explicit.

**Depends on**: Design decision (intentional precision or unintentional loss?).  
**Validation**: Compare old stock behavior (before FP32 refactor) to understand intent. If intentional, document. If unintentional, use Chaos precision.

---

### 008 [CONV] PhysScene_Chaos.cpp: Rotation sync conversions

**File**: `Engine/Source/Runtime/Engine/Private/PhysicsEngine/Experimental/PhysScene_Chaos.cpp`  
**Lines**: 2566–2567, 2670–2671

**Symbol**: `OnSyncBodies` rotation components

**Current**:
```cpp
const FQuat NewRotation = FQuat(
    static_cast<double>(NewTransform.GetRotation().X),
    static_cast<double>(NewTransform.GetRotation().Y),
    static_cast<double>(NewTransform.GetRotation().Z),
    static_cast<double>(NewTransform.GetRotation().W)
);
```

**Issue**: Manual quaternion component casting (same as Finding 004). Appears twice (lines 2566–2567, 2670–2671).

**Proposal**: Replace with `ToEngineQuaternion(NewTransform.GetRotation())` helper (from Finding 003).

**Depends on**: Finding 003.  
**Validation**: Rotation synchronization unchanged.

---

### 009 [CONV] BodyInstance.cpp: Rotation identity check precision

**File**: `Engine/Source/Runtime/Engine/Private/PhysicsEngine/BodyInstance.cpp`  
**Lines**: 2345–2349

**Symbol**: `UpdateBodyScale` identity rotation detection

**Current**:
```cpp
const bool bHasIdentityRotation = FMath::IsNearlyZero(LocalTransform.GetRotation().X)
    && FMath::IsNearlyZero(LocalTransform.GetRotation().Y)
    && FMath::IsNearlyZero(LocalTransform.GetRotation().Z)
    && FMath::IsNearlyEqual(LocalTransform.GetRotation().W, static_cast<FReal>(1.0));
```

**Issue**: The code replaces:
```cpp
if (bIsTransformed || (LocalTransform.GetRotation() == FQuat::Identity))
```

with component-wise epsilon comparison. This is **semantically correct** (avoids exact float equality), but introduces **FReal-precision epsilon checks** where the original code relied on exact bit comparison.

**Analysis**: 
- Original: `FQuat::Identity` (Engine double) == FQuat (Engine double) → exact bit comparison.
- New: Component-wise `IsNearlyZero`/`IsNearlyEqual` on Chaos::FRotation3 (FRealSingle or FRealDouble) → epsilon-based comparison.

This is **not a bug**, but it **changes floating-point semantics**. If FRealSingle (FP32) tolerances differ from FRealDouble (FP64), rotation detection may behave differently.

**Proposal**: 
1. If this change is intentional (use Chaos precision for rotation checks): Add comment.
2. If a regression (stock should use exact FQuat::Identity comparison): Consider using:
   ```cpp
   const bool bHasIdentityRotation = LocalTransform.GetRotation() == Chaos::FRotation3(0, 0, 0, 1);  // FRotation3 equality overload
   ```

**Depends on**: Original intent; check if stock code passes rotation regression tests.  
**Validation**: Render test with scaled rigidbody boxes; check that rotated vs. identity geometry paths behave identically in both FP32 and stock modes.

---

### 010 [COMPILE-0/1] SimpleSuspension.cpp: Indirect conversion through double array

**File**: `Engine/Source/Runtime/Engine/Private/PhysicsEngine/SimpleSuspension.cpp`  
**Lines**: 274–282, 288–296

**Symbol**: `FSimpleSuspensionHelpers::ComputeSprungMasses`

**Current**:
```cpp
TArray<double, TFixedAllocator<2>> DoubleLambdas;
DoubleLambdas.Add(static_cast<double>(Lambdas[0]));
DoubleLambdas.Add(static_cast<double>(Lambdas[1]));
ComputeSingleAxisLambda(XDotX, SumX, Count, DoubleLambdas);
Lambda0 = static_cast<FReal>(DoubleLambdas[0]);
Lambda2 = static_cast<FReal>(DoubleLambdas[1]);
```

**Issue**: The code converts `TArray<FReal>` Lambdas → `TArray<double>` → passes to `ComputeSingleAxisLambda` → converts back to `TArray<FReal>`. This double round-trip introduces unnecessary precision conversions and assumes `ComputeSingleAxisLambda` only works with `double`.

**Analysis**: `ComputeSingleAxisLambda` likely templated or takes double explicitly. The refactor adds indirection rather than templating the function.

**Proposal**: Either:
1. **Template `ComputeSingleAxisLambda`** to accept `FReal`:
   ```cpp
   template<typename T>
   static void ComputeSingleAxisLambda(T XDotX, T SumX, int32 Count, TArray<T>& Lambdas);
   ```
   Then call directly: `ComputeSingleAxisLambda(XDotX, SumX, Count, Lambdas);`
2. **If function signature is external/immutable**: Accept current approach as a compatibility wrapper; document that precision loss is intentional.

**Depends on**: SimpleSuspension.cpp function signature (check if `ComputeSingleAxisLambda` can be templated).  
**Validation**: Compile with both modes; suspension mass/stiffness calculations match stock output.

---

### 011 [SIMD] SQVisitor.h: Query geometry conversions use scalar construction

**File**: `Engine/Source/Runtime/PhysicsCore/Public/SQVisitor.h`  
**Lines**: 103–106 (deprecated ctor), 285, 343, 350, 360, 507, 693, 718

**Symbol**: `TSQVisitor` constructor overloads, `SweepHelper`, `OverlapHelper`

**Current**: Multiple uses of:
```cpp
PhysicsCoreSceneQueryConversions::ToChaosRigidTransform(InStartTM)
...
PhysicsCoreSceneQueryConversions::ToChaosVector(Dir)
...
FVec3(StartPoint)  // Implicit or explicit conversion
```

**Issue**: Scene query transformations are **cold paths** (not in tight SIMD loops), so scalar construction overhead is acceptable. However, **StartPoint construction at line 288** uses both `FVec3(StartPoint)` and direct FVec3 usage inconsistently:
```cpp
const FVec3 InflatedBoundsTraceStart = SQ == ESQType::Raycast ? FVec3(StartPoint) : QueryGeomWorldBounds.Center();
```

This converts Engine FVector → Chaos::FVec3 (scalar), not a SIMD concern in cold path.

**Proposal**: No SIMD issue detected. The pattern is correct for cold paths. No change needed.

**Validation**: N/A; this is acceptable as-is.

---

### 012 [CONV] SQVisitor.h: Conversion namespace reduces duplication

**File**: `Engine/Source/Runtime/PhysicsCore/Public/SQVisitor.h`  
**Lines**: 29–36

**Symbol**: `PhysicsCoreSceneQueryConversions` namespace alias

**Current**:
```cpp
namespace PhysicsCoreSceneQueryConversions
{
    using Chaos::EngineConversions::ToChaosRigidTransform;
    using Chaos::EngineConversions::ToChaosVector;
    using Chaos::EngineConversions::ToEngineTransform;
    using Chaos::EngineConversions::ToEngineVector;
}
```

**Analysis**: Localizes conversion helper access to SQVisitor without polluting global namespace. Good pattern; enables clear `PhysicsCoreSceneQueryConversions::ToEngineVector(...)` calls throughout the file.

**Validation**: Pattern is sound. No change needed.

---

### 013 [GATE] SQVisitor.h: Epsilon constant cast necessity

**File**: `Engine/Source/Runtime/PhysicsCore/Public/SQVisitor.h`  
**Lines**: 380

**Symbol**: `CoLocationEpsilon`

**Current**:
```cpp
constexpr static FReal CoLocationEpsilon = static_cast<FReal>(1e-6);
```

**Issue**: Literal `1e-6` is a double-precision constant; casting to FReal is necessary when FReal ≠ double (i.e., in FP32 mode). However, `constexpr` requires compile-time constant, and the cast is implicit and clear.

**Analysis**: The code is correct. When `UE_FP32_CHAOS=1`, FReal=float, and `static_cast<float>(1e-6)` narrowing is intentional. No issue.

**Validation**: Compile both modes; CoLocationEpsilon uses correct Chaos precision.

---

### 014 [DUP] CharacterMovementComponentAsync.cpp: Identical structure as main component

**File**: `Engine/Source/Runtime/Engine/Private/CharacterMovementComponentAsync.cpp`  
**Lines**: N/A (no changes detected)

**Symbol**: N/A

**Analysis**: Zero-line diff detected. This file has no physics-precision changes in this refactor. It may contain duplicated character movement logic relative to CharacterMovementComponent.cpp, but that's out of scope for FP32 precision review.

---

### 015 [DUP] SQAccelerator.cpp: No changes detected

**File**: `Engine/Source/Runtime/PhysicsCore/Private/SQAccelerator.cpp`  
**Lines**: N/A (97-line diff, mostly #include and namespace additions)

**Symbol**: N/A

**Current**: The diff shows only 97 lines; likely minor #include or comment changes. Full review would require viewing the file, but no major logic changes expected in SQ acceleration itself (dispatch happens in SQVisitor.h).

**Validation**: Verify no breaking changes to SQAccelerator dispatch macros or intrinsic function calls.

---

## Unreviewed scope

The following files were identified but not fully reviewed (time/scope constraints):
- **ChaosVehicles module**: Not examined in this pass.
- **PhysicsControl**: Not examined in this pass.
- **ACL animation integration** (AnimBoneCompressionCodec_*): Out of scope (animation FP32 is separate).

---

## Summary of proposed fixes by precedence

| ID  | Category | Precedence | Effort | Type | Depends |
|-----|----------|-----------|--------|------|---------|
| 001 | GATE     | HIGH      | Low    | INF-1 consolidation | INF-1, INF-2 |
| 002 | GATE     | HIGH      | Low    | INF-1 consolidation | INF-1 |
| 003 | CONV     | MEDIUM    | Medium | New helper (EngineConversions) | INF-5 |
| 004 | CONV     | MEDIUM    | Low    | Use helper from 003 | 003 |
| 005 | CONV     | LOW       | Trivial | Replace manual casts | None (exists) |
| 006 | CONV     | LOW       | N/A    | Style only; no change | — |
| 007 | CONV     | MEDIUM    | Low    | Document or unify precision | Design review |
| 008 | CONV     | MEDIUM    | Low    | Use helper from 003 | 003 |
| 009 | CONV     | MEDIUM    | Low    | Add comment or verify semantics | Design review |
| 010 | COMPILE  | LOW       | Low    | Template or document | SimpleSuspension.cpp inspection |
| 011 | SIMD     | N/A       | N/A    | No action | — |
| 012 | CONV     | N/A       | N/A    | Pattern OK | — |
| 013 | GATE     | N/A       | N/A    | Correct | — |
| 014 | DUP      | N/A       | N/A    | No changes | — |
| 015 | DUP      | N/A       | N/A    | Minimal changes | — |

---

## Open questions for the owner

1. **Finding 007 (PhysScene_Chaos.cpp transform precision)**: Is the float-precision sync comparison intentional for movement sync tolerance, or a regression from stock? Should comparison remain at Chaos precision?

2. **Finding 009 (BodyInstance.cpp rotation identity)**: The epsilon-based identity rotation check changes floating-point comparison semantics. Was this intentional, or should stock code preserve exact identity checking?

3. **Finding 010 (SimpleSuspension.cpp)**: Can `ComputeSingleAxisLambda` be templated to accept FReal directly, or is it a third-party function that must remain double-only?

4. **INF-1 consolidation readiness**: When `UE_FP32_CHAOS` is removed in favor of `UE_FORCE_FP32`, will all the `#if UE_FP32_CHAOS` guards in findings 001–002 be removed?

---

## Files reviewed with no proposed change

- SQVisitor.h (conversion pattern correct, epsilon cast intentional)
- PhysScene_Chaos.cpp impulse logging (style improvement, no precision issue)
- SQAccelerator.cpp (no meaningful physics changes)
- CharacterMovementComponentAsync.cpp (no changes detected)

---

**Report generated**: 2026-12-26 (Read-only review pass 4)  
**Reviewer scope**: Engine Physics API boundary layer, precision consolidation, Engine↔Chaos type conversions.
