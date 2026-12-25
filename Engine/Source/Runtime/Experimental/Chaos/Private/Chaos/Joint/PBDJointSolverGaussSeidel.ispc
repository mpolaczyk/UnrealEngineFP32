// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#define EXPLICIT_VECTOR4 1

#include "Math/Vector.isph"
#include "Math/Quat.isph"
#include "Math/Transform.isph"
#include "Chaos/Matrix33.isph"

static const uniform int32 MaxConstrainedBodies = 2;

struct FPBDJointSolver
{
	// Local-space constraint settings
	FTransform XLs[MaxConstrainedBodies];		// Local-space joint connector transforms
	FVector InvILs[MaxConstrainedBodies];		// Local-space inverse inertias
	FReal InvMs[MaxConstrainedBodies];			// Inverse masses

	// World-space constraint state
	FVector Xs[MaxConstrainedBodies];			// World-space joint connector positions
	FVector4 Rs[MaxConstrainedBodies];			// World-space joint connector rotations

	// World-space body state
	FVector Ps[MaxConstrainedBodies];			// World-space particle CoM positions
	FVector4 Qs[MaxConstrainedBodies];			// World-space particle CoM rotations
	FVector Vs[MaxConstrainedBodies];			// World-space particle CoM velocities
	FVector Ws[MaxConstrainedBodies];			// World-space particle CoM angular velocities
	FMatrix33 InvIs[MaxConstrainedBodies];		// World-space inverse inertias

	// XPBD Previous iteration world-space body state
	FVector InitPs[MaxConstrainedBodies];		// World-space particle positions
	FVector4 InitQs[MaxConstrainedBodies];		// World-space particle rotations
	FVector InitXs[MaxConstrainedBodies];		// World-space joint connector positions
	FVector4 InitRs[MaxConstrainedBodies];		// World-space joint connector rotations

	// Accumulated Impulse and AngularImpulse (Impulse * Dt since they are mass multiplied position corrections)
	FVector NetLinearImpulse;
	FVector NetAngularImpulse;

	FVector LinearHardLambda;
	FVector AngularHardLambda;

	// XPBD Accumulators (net impulse for each soft constraint/drive)
	FReal LinearSoftLambda;
	FReal TwistSoftLambda;
	FReal SwingSoftLambda;
	FVector LinearDriveLambdas;
	FVector RotationDriveLambdas;
	
	// Solver stiffness - increased over iterations for stability
	// @todo(chaos): remove Stiffness from SolverSettings (because it is not a solver constant)
	FReal SolverStiffness;

	// Constraint padding which can act something like a velocity constraint (for restitution)
	FVector LinearConstraintPadding;
	FVector AngularConstraintPadding;

	// Tolerances below which we stop solving
	FReal PositionTolerance;					// Distance error below which we consider a constraint or drive solved
	FReal AngleTolerance;						// Angle error below which we consider a constraint or drive solved

	FVector LastPs[MaxConstrainedBodies];		// Positions at the beginning of the iteration
	FVector4 LastQs[MaxConstrainedBodies];		// Rotations at the beginning of the iteration
	int32 NumActiveConstraints;					// The number of active constraints and drives in the last iteration (-1 initial value)
	bool bIsActive;								// Whether any constraints actually moved any bodies in last iteration
};

export uniform int32 SizeofFPBDJointSolver()
{
	return sizeof(uniform FPBDJointSolver);
}

static inline uniform FMatrix33 ComputeWorldSpaceInertia(const uniform FVector4 &Q, const uniform FVector &I)
{
	const uniform FMatrix33 QM = MakeQuatRotationTranslationMatrix(Q);
	const uniform FMatrix33 L = SetMatrix33(I.V[0], I.V[1], I.V[2]);
	return MultiplyAB(QM, MultiplyABt(L, QM));
}

static inline uniform FMatrix33 ComputeJointFactorMatrix(const uniform FVector& V, const uniform FMatrix33& M, const uniform FReal Im)
{
	// Rigid objects rotational contribution to the impulse.
	// Vx*M*VxT+Im
	const uniform FVector V221 = SetVector(-V.V[2], V.V[2], -V.V[1]);
	const uniform FVector V222 = SetVector(-V.V[2], -V.V[2], -V.V[2]);
	const uniform FVector M544 = SetVector(M.M[5], M.M[4], M.M[4]);
	const uniform FVector V111 = SetVector(V.V[1], V.V[1], V.V[1]);
	const uniform FVector M988 = SetVector(M.M[9], M.M[8], M.M[8]);
	const uniform FVector V100 = SetVector(V.V[1], -V.V[0], V.V[0]);
	const uniform FVector M995 = SetVector(M.M[9], M.M[9], M.M[5]);
	const uniform FVector M10109 = SetVector(M.M[10], M.M[10], M.M[9]);
	const uniform FVector IM = SetVector(Im, 0, 0);

	const uniform FVector R1 = (V221 * (V222 * M544 + V111 * M988)) + (V100 * (V222 * M995 + V111 * M10109)) + IM;

	const uniform FVector V211 = SetVector(V.V[2], -V.V[1], -V.V[1]);
	const uniform FVector V221_2 = SetVector(V.V[2], V.V[2], -V.V[1]);
	const uniform FVector M000 = SetVector(M.M[0], M.M[0], M.M[0]);
	const uniform FVector V000 = SetVector(-V.V[0], -V.V[0], V.V[0]);
	const uniform FVector M884 = SetVector(M.M[8], M.M[8], M.M[4]);
	const uniform FVector V000_2 = SetVector(-V.V[0], V.V[0], V.V[0]);
	const uniform FVector M844 = SetVector(M.M[8], M.M[4], M.M[4]);
	const uniform FVector M1095 = SetVector(M.M[10], M.M[9], M.M[5]);
	const uniform FVector IM_2 = SetVector(Im, 0, Im);

	const uniform FVector R2 = (V211 * (V221_2 * M000 + V000 * M884)) + (V000_2 * (V221_2 * M844 + V000 * M1095)) + IM_2;

	return SetMatrix33(R1.V[0], R1.V[1], R1.V[2], R2.V[0], R2.V[1], R2.V[2]);
}

static inline uniform FVector CalculateAngularVelocity(const uniform FVector4 &R0, const uniform FVector4 &R1, const uniform FReal Dt)
{
	const uniform FVector4 R1Shortest = VectorQuaternionEnforceShortestArcWith(R1, R0);

	// W = 2 * dQ/dT * Qinv
	const uniform FVector4 DRDt = (R1Shortest - R0) * (ONE / Dt);
	const uniform FVector4 RInv = QuatInverse(R0);
	const uniform FVector4 W = VectorQuaternionMultiply2(DRDt, RInv) * TWO;

	return SetVector(W);
}

static inline uniform FVector CalculateVelocity(const uniform FVector& P0, const uniform FVector& P1, const uniform FReal Dt)
{
	return (P1 - P0) / Dt;
}

static inline void ApplyPositionDelta(
	uniform FPBDJointSolver * uniform M,
	const uniform int Index,
	const uniform FVector& DP)
{
	M->Ps[Index] = M->Ps[Index] + DP;
}

static inline void ApplyPositionDelta(
	uniform FPBDJointSolver * uniform M,
	const uniform FVector& DP0,
	const uniform FVector& DP1)
{
	M->Ps[0] = M->Ps[0] + DP0;
	M->Ps[1] = M->Ps[1] + DP1;
}

static inline void ApplyRotationDelta(
	uniform FPBDJointSolver * uniform M,
	const uniform int Index,
	const uniform FVector& InDR)
{
	const uniform FVector4 Qs = M->Qs[Index];
	const uniform FVector4 DR = SetVector4(InDR, 0);

	const uniform FVector4 DQ = VectorQuaternionMultiply2(DR, Qs) * ONE_HALF;

	const uniform FVector4 QsNorm = VectorNormalizeQuaternion(Qs + DQ);

	M->Qs[Index] = QsNorm;

	const uniform FVector4 Qs1Shortest = VectorQuaternionEnforceShortestArcWith(M->Qs[1], M->Qs[0]);
	M->Qs[1] = Qs1Shortest;

	M->Xs[Index] = M->Ps[Index] + SetVector(VectorQuaternionRotateVector(M->Qs[Index], M->XLs[Index].Translation));
	M->Rs[Index] = VectorQuaternionMultiply2(M->Qs[Index], M->XLs[Index].Rotation);

	const uniform FVector4 Rs1Shortest = VectorQuaternionEnforceShortestArcWith(M->Rs[1], M->Rs[0]);
	M->Rs[1] = Rs1Shortest;

	M->InvIs[Index] = ComputeWorldSpaceInertia(M->Qs[Index], M->InvILs[Index]);
}

static inline void ApplyRotationDelta(
	uniform FPBDJointSolver * uniform M,
	const uniform FVector& InDR0,
	const uniform FVector& InDR1)
{
	if (M->InvMs[0] > 0)
	{
		const uniform FVector4 Qs0 = M->Qs[0];
		const uniform FVector4 DR0 = SetVector4(InDR0, 0);
		const uniform FVector4 DQ0 = VectorQuaternionMultiply2(DR0, Qs0) * ONE_HALF;
		const uniform FVector4 Q0 = VectorNormalizeQuaternion(Qs0 + DQ0);
		M->Qs[0] = Q0;
		M->Xs[0] = M->Ps[0] + SetVector(VectorQuaternionRotateVector(Q0, M->XLs[0].Translation));
		M->Rs[0] = VectorQuaternionMultiply2(Q0, M->XLs[0].Rotation);
		M->InvIs[0] = ComputeWorldSpaceInertia(Q0, M->InvILs[0]);
	}

	if (M->InvMs[1] > 0)
	{
		const uniform FVector4 Qs1 = M->Qs[1];
		const uniform FVector4 DR1 = SetVector4(InDR1, 0);
		const uniform FVector4 DQ1 = VectorQuaternionMultiply2(DR1, Qs1) * ONE_HALF;
		const uniform FVector4 Q1 = VectorNormalizeQuaternion(Qs1 + DQ1);
		M->Qs[1] = Q1;
		M->Xs[1] = M->Ps[1] + SetVector(VectorQuaternionRotateVector(Q1, M->XLs[1].Translation));
		M->Rs[1] = VectorQuaternionMultiply2(Q1, M->XLs[1].Rotation);
		M->InvIs[1] = ComputeWorldSpaceInertia(Q1, M->InvILs[1]);
	}

	M->Qs[1] = VectorQuaternionEnforceShortestArcWith(M->Qs[1], M->Qs[0]);
	M->Rs[1] = VectorQuaternionEnforceShortestArcWith(M->Rs[1], M->Rs[0]);
}

export void ApplyRotationDelta2(
	uniform FPBDJointSolver * uniform M,
	const uniform FVector& DR0,
	const uniform FVector& DR1)
{
	ApplyRotationDelta(M, DR0, DR1);
}

static inline void ApplyDelta(
	uniform FPBDJointSolver * uniform M,
	const uniform int Index,
	const uniform FVector& DP,
	const uniform FVector& DR)
{
	ApplyPositionDelta(M, Index, DP);
	ApplyRotationDelta(M, Index, DR);
}

static inline void ApplyVelocityDelta(
	uniform FPBDJointSolver * uniform M,
	const uniform FVector& DV0,
	const uniform FVector& DW0,
	const uniform FVector& DV1,
	const uniform FVector& DW1)
{
	M->Vs[0] = M->Vs[0] + DV0;
	M->Vs[1] = M->Vs[1] + DV1;
	M->Ws[0] = M->Ws[0] + DW0;
	M->Ws[1] = M->Ws[1] + DW1;
}


static inline void ApplyVelocityDelta(
	uniform FPBDJointSolver * uniform M,
	const uniform int Index,
	const uniform FVector& DV,
	const uniform FVector& DW)
{
	M->Vs[Index] = M->Vs[Index] + DV;
	M->Ws[Index] = M->Ws[Index] + DW;
}

export void ApplyPositionConstraintSoft(
	uniform FPBDJointSolver * uniform M,
	const uniform FReal Dt,
	const uniform FReal JointStiffness,
	const uniform FReal JointDamping,
	const uniform bool bAccelerationMode,
	const uniform FVector& Axis,
	const uniform FReal Delta,
	const uniform FReal TargetVel,
	uniform FReal& Lambda)
{
	// Joint-space inverse mass
	const uniform FVector AngularAxis0 = VectorCross(M->Xs[0] - M->Ps[0], Axis);
	const uniform FVector AngularAxis1 = VectorCross(M->Xs[1] - M->Ps[1], Axis);
	const uniform FVector IA0 = Multiply(M->InvIs[0], AngularAxis0);
	const uniform FVector IA1 = Multiply(M->InvIs[1], AngularAxis1);
	const uniform FReal II0 = VectorDot(AngularAxis0, IA0);
	const uniform FReal II1 = VectorDot(AngularAxis1, IA1);
	const uniform FReal II = (M->InvMs[0] + II0 + M->InvMs[1] + II1);

	uniform FReal VelDt = 0;
	if (JointDamping > KINDA_SMALL_NUMBER)
	{
		const uniform FVector V0Dt = CalculateVelocity(M->InitXs[0], M->Xs[0], ONE);
		const uniform FVector V1Dt = CalculateVelocity(M->InitXs[1], M->Xs[1], ONE);
		VelDt = TargetVel * Dt + VectorDot(V0Dt - V1Dt, Axis);
	}

	const uniform FReal SpringMassScale = (bAccelerationMode) ? ONE / (M->InvMs[0] + M->InvMs[1]) : ONE;
	const uniform FReal S = SpringMassScale * JointStiffness * Dt * Dt;
	const uniform FReal D = SpringMassScale * JointDamping * Dt;
	const uniform FReal Multiplier = ONE / ((S + D) * II + ONE);
	const uniform FReal DLambda = M->SolverStiffness * Multiplier * (S * Delta - D * VelDt - Lambda);
	
	const uniform FVector DP0 = (M->InvMs[0] * DLambda) * Axis;
	const uniform FVector DP1 = (-M->InvMs[1] * DLambda) * Axis;
	const uniform FVector DR0 = DLambda * Multiply(M->InvIs[0], AngularAxis0);
	const uniform FVector DR1 = -DLambda * Multiply(M->InvIs[1], AngularAxis1);

	ApplyPositionDelta(M, DP0, DP1);
	ApplyRotationDelta(M, DR0, DR1);

	Lambda += DLambda;
	M->NetLinearImpulse = M->NetLinearImpulse + DLambda * Axis;
}

// See "XPBD: Position-Based Simulation of Compliant Constrained Dynamics"
export void ApplyRotationConstraintSoftKD(
	uniform FPBDJointSolver * uniform M,
	const uniform int KIndex,
	const uniform int DIndex,
	const uniform FReal Dt,
	const uniform FReal JointStiffness,
	const uniform FReal JointDamping,
	const uniform bool bAccelerationMode,
	const uniform FVector& Axis,
	const uniform FReal Angle,
	const uniform FReal AngVelTarget,
	uniform FReal& Lambda)
{
	// World-space inverse mass
	const uniform FVector IA1 = Multiply(M->InvIs[DIndex], Axis);

	// Joint-space inverse mass
	uniform FReal II1 = VectorDot(Axis, IA1);
	const uniform FReal II = II1;

	// Damping angular velocity
	uniform FReal AngVelDt = 0;
	if (JointDamping > KINDA_SMALL_NUMBER)
	{
		const uniform FVector W0Dt = CalculateAngularVelocity(M->InitRs[KIndex], M->Rs[KIndex], ONE);
		const uniform FVector W1Dt = CalculateAngularVelocity(M->InitRs[DIndex], M->Rs[DIndex], ONE);
		AngVelDt = AngVelTarget * Dt + VectorDot(Axis, W0Dt - W1Dt);
	}

	const uniform FReal SpringMassScale = (bAccelerationMode) ? ONE / II : ONE;
	const uniform FReal S = SpringMassScale * JointStiffness * Dt * Dt;
	const uniform FReal D = SpringMassScale * JointDamping * Dt;
	const uniform FReal Multiplier = ONE / ((S + D) * II + ONE);
	const uniform FReal DLambda = M->SolverStiffness * Multiplier * (S * Angle - D * AngVelDt - Lambda);

	//const FVec3 DR1 = IA1 * -DLambda;
	const uniform FVector DR1 = Axis * -(DLambda * II1);

	ApplyRotationDelta(M, DIndex, DR1);

	Lambda += DLambda;
	M->NetAngularImpulse = M->NetAngularImpulse + (KIndex == 0 ? 1 : -1) * DLambda * Axis;
}

export void ApplyRotationConstraintSoftDD(
	uniform FPBDJointSolver * uniform M,
	const uniform FReal Dt,
	const uniform FReal JointStiffness,
	const uniform FReal JointDamping,
	const uniform bool bAccelerationMode,
	const uniform FVector& Axis,
	const uniform FReal Angle,
	const uniform FReal AngVelTarget,
	uniform FReal& Lambda)
{
	// World-space inverse mass
	const uniform FVector IA0 = Multiply(M->InvIs[0], Axis);
	const uniform FVector IA1 = Multiply(M->InvIs[1], Axis);

	// Joint-space inverse mass
	uniform FReal II0 = VectorDot(Axis, IA0);
	uniform FReal II1 = VectorDot(Axis, IA1);
	const uniform FReal II = (II0 + II1);

	// Damping angular velocity
	uniform FReal AngVelDt = 0;
	if (JointDamping > KINDA_SMALL_NUMBER)
	{
		const uniform FVector W0Dt = CalculateAngularVelocity(M->InitRs[0], M->Rs[0], ONE);
		const uniform FVector W1Dt = CalculateAngularVelocity(M->InitRs[1], M->Rs[1], ONE);
		AngVelDt = AngVelTarget * Dt + VectorDot(Axis, W0Dt - W1Dt);
	}

	const uniform FReal SpringMassScale = (bAccelerationMode) ? ONE / II : ONE;
	const uniform FReal S = SpringMassScale * JointStiffness * Dt * Dt;
	const uniform FReal D = SpringMassScale * JointDamping * Dt;
	const uniform FReal Multiplier = ONE / ((S + D) * II + ONE);
	const uniform FReal DLambda = M->SolverStiffness * Multiplier * (S * Angle - D * AngVelDt - Lambda);

	//const FVec3 DR0 = IA0 * DLambda;
	//const FVec3 DR1 = IA1 * -DLambda;
	const uniform FVector DR0 = Axis * (DLambda * II0);
	const uniform FVector DR1 = Axis * -(DLambda * II1);

	ApplyRotationDelta(M, DR0, DR1);

	Lambda += DLambda;
	M->NetAngularImpulse = M->NetAngularImpulse + DLambda * Axis;
}


export void ApplyPointPositionConstraintKD(
	uniform FPBDJointSolver * uniform M,
	const uniform int KIndex,
	const uniform int DIndex,
	const uniform FVector &CX,
	const uniform FReal InStiffness)
{
	// Calculate constraint correction
	const uniform FMatrix33 M1 = ComputeJointFactorMatrix(M->Xs[DIndex] - M->Ps[DIndex], M->InvIs[DIndex], M->InvMs[DIndex]);
	const uniform FMatrix33 MI = MatrixInverse(M1);
	const uniform FVector DX = InStiffness * Multiply(MI, CX);

	// Apply constraint correction
	const uniform FVector DP1 = (DX * -M->InvMs[DIndex]);
	const uniform FVector DR1 = Multiply(M->InvIs[DIndex], VectorCross(M->Xs[DIndex] - M->Ps[DIndex], VectorNegate(DX)));

	ApplyDelta(M, DIndex, DP1, DR1);

	M->NetLinearImpulse = M->NetLinearImpulse + ((KIndex == 0) ? DX : VectorNegate(DX));
}

export void ApplyPointPositionConstraintDD(
	uniform FPBDJointSolver * uniform M,
	const uniform FVector &CX,
	const uniform FReal InStiffness)
{
	// Calculate constraint correction
	const uniform FMatrix33 M0 = ComputeJointFactorMatrix(M->Xs[0] - M->Ps[0], M->InvIs[0], M->InvMs[0]);
	const uniform FMatrix33 M1 = ComputeJointFactorMatrix(M->Xs[1] - M->Ps[1], M->InvIs[1], M->InvMs[1]);
	const uniform FMatrix33 MI = MatrixInverse(AddAB(M0, M1));
	const uniform FVector DX = InStiffness * Multiply(MI, CX);

	// Apply constraint correction
	const uniform FVector DP0 = (DX * M->InvMs[0]);
	const uniform FVector DP1 = (DX * -M->InvMs[1]);
	const uniform FVector DR0 = Multiply(M->InvIs[0], VectorCross(M->Xs[0] - M->Ps[0], DX));
	const uniform FVector DR1 = Multiply(M->InvIs[1], VectorCross(M->Xs[1] - M->Ps[1], VectorNegate(DX)));

	ApplyPositionDelta(M, DP0, DP1);
	ApplyRotationDelta(M, DR0, DR1);

	M->NetLinearImpulse = M->NetLinearImpulse + DX;
}

struct FJointSolverStateFP32
{
	FVector3f Ps[MaxConstrainedBodies];
	FVector4f Qs[MaxConstrainedBodies];
	FVector3f Xs[MaxConstrainedBodies];
	FVector4f Rs[MaxConstrainedBodies];
	FVector3f InitXs[MaxConstrainedBodies];
	FVector4f InitRs[MaxConstrainedBodies];
	FVector3f LocalXs[MaxConstrainedBodies];
	FVector4f LocalRs[MaxConstrainedBodies];
	FMatrix33f InvIs[MaxConstrainedBodies];
	float InvMs[MaxConstrainedBodies];
	float SolverStiffness;
	bool bUpdateDerived[MaxConstrainedBodies];
};

struct FJointSolverResultFP32
{
	FVector3f DP[MaxConstrainedBodies];
	FVector3f DR[MaxConstrainedBodies];
	FVector3f DX;
	FVector3f Xs[MaxConstrainedBodies];
	FVector4f Rs[MaxConstrainedBodies];
	float DLambda;
};

static inline uniform FVector4f EnforceShortestArcFP32(const uniform FVector4f& A, const uniform FVector4f& B)
{
	const uniform float DotResult = A.V[0] * B.V[0] + A.V[1] * B.V[1] + A.V[2] * B.V[2] + A.V[3] * B.V[3];
	const uniform float Bias = (DotResult >= 0.0f) ? 1.0f : -1.0f;
	return SetVector4(A.V[0] * Bias, A.V[1] * Bias, A.V[2] * Bias, A.V[3] * Bias);
}

static inline uniform FVector3f CrossFP32(const uniform FVector3f& A, const uniform FVector3f& B)
{
	return SetVector(
		A.V[1] * B.V[2] - A.V[2] * B.V[1],
		A.V[2] * B.V[0] - A.V[0] * B.V[2],
		A.V[0] * B.V[1] - A.V[1] * B.V[0]);
}

static inline uniform FVector3f ScaleFP32(const uniform FVector3f& V, const uniform float Scale)
{
	return SetVector(V.V[0] * Scale, V.V[1] * Scale, V.V[2] * Scale);
}

static inline uniform FVector3f NegateFP32(const uniform FVector3f& V)
{
	return SetVector(-V.V[0], -V.V[1], -V.V[2]);
}

static inline uniform FVector4f MultiplyQuaternionFP32(const uniform FVector4f& A, const uniform FVector4f& B)
{
	return SetVector4(
		A.V[3] * B.V[0] + A.V[0] * B.V[3] + A.V[1] * B.V[2] - A.V[2] * B.V[1],
		A.V[3] * B.V[1] - A.V[0] * B.V[2] + A.V[1] * B.V[3] + A.V[2] * B.V[0],
		A.V[3] * B.V[2] + A.V[0] * B.V[1] - A.V[1] * B.V[0] + A.V[2] * B.V[3],
		A.V[3] * B.V[3] - A.V[0] * B.V[0] - A.V[1] * B.V[1] - A.V[2] * B.V[2]);
}

static inline uniform FVector3f RotateVectorFP32(const uniform FVector4f& Q, const uniform FVector3f& V)
{
	const uniform FVector3f QVector = SetVector(Q.V[0], Q.V[1], Q.V[2]);
	const uniform FVector3f T = SetVector(
		2.0f * (QVector.V[1] * V.V[2] - QVector.V[2] * V.V[1]),
		2.0f * (QVector.V[2] * V.V[0] - QVector.V[0] * V.V[2]),
		2.0f * (QVector.V[0] * V.V[1] - QVector.V[1] * V.V[0]));
	const uniform FVector3f Cross = CrossFP32(QVector, T);
	return SetVector(
		V.V[0] + Q.V[3] * T.V[0] + Cross.V[0],
		V.V[1] + Q.V[3] * T.V[1] + Cross.V[1],
		V.V[2] + Q.V[3] * T.V[2] + Cross.V[2]);
}

static inline uniform FMatrix33f SetMatrix33FP32(
	const uniform float x00, const uniform float x10, const uniform float x20,
	const uniform float x01, const uniform float x11, const uniform float x21,
	const uniform float x02, const uniform float x12, const uniform float x22)
{
	const uniform FVector4f R0 = SetVector4(x00, x01, x02, 0.0f);
	const uniform FVector4f R1 = SetVector4(x10, x11, x12, 0.0f);
	const uniform FVector4f R2 = SetVector4(x20, x21, x22, 0.0f);
	return SetMatrix(R0, R1, R2, Float0001);
}

static inline uniform FMatrix33f SetSymmetricMatrix33FP32(
	const uniform float x00, const uniform float x10, const uniform float x20,
	const uniform float x11, const uniform float x21, const uniform float x22)
{
	return SetMatrix33FP32(x00, x10, x20, x10, x11, x21, x20, x21, x22);
}

static inline uniform FVector3f MultiplyMatrixVectorFP32(const uniform FMatrix33f& M, const uniform FVector3f& V)
{
	return SetVector(
		M.M[0] * V.V[0] + M.M[1] * V.V[1] + M.M[2] * V.V[2],
		M.M[4] * V.V[0] + M.M[5] * V.V[1] + M.M[6] * V.V[2],
		M.M[8] * V.V[0] + M.M[9] * V.V[1] + M.M[10] * V.V[2]);
}

static inline uniform FMatrix33f AddMatrixFP32(const uniform FMatrix33f& A, const uniform FMatrix33f& B)
{
	return SetMatrix33FP32(
		A.M[0] + B.M[0], A.M[4] + B.M[4], A.M[8] + B.M[8],
		A.M[1] + B.M[1], A.M[5] + B.M[5], A.M[9] + B.M[9],
		A.M[2] + B.M[2], A.M[6] + B.M[6], A.M[10] + B.M[10]);
}

static inline uniform FMatrix33f ComputeJointFactorMatrixFP32(
	const uniform FVector3f& V,
	const uniform FMatrix33f& M,
	const uniform float Im)
{
	const uniform FVector3f V221 = SetVector(-V.V[2], V.V[2], -V.V[1]);
	const uniform FVector3f V222 = SetVector(-V.V[2], -V.V[2], -V.V[2]);
	const uniform FVector3f M544 = SetVector(M.M[5], M.M[4], M.M[4]);
	const uniform FVector3f V111 = SetVector(V.V[1], V.V[1], V.V[1]);
	const uniform FVector3f M988 = SetVector(M.M[9], M.M[8], M.M[8]);
	const uniform FVector3f V100 = SetVector(V.V[1], -V.V[0], V.V[0]);
	const uniform FVector3f M995 = SetVector(M.M[9], M.M[9], M.M[5]);
	const uniform FVector3f M10109 = SetVector(M.M[10], M.M[10], M.M[9]);
	const uniform FVector3f IM = SetVector(Im, 0.0f, 0.0f);
	const uniform FVector3f R1 = (V221 * (V222 * M544 + V111 * M988)) + (V100 * (V222 * M995 + V111 * M10109)) + IM;

	const uniform FVector3f V211 = SetVector(V.V[2], -V.V[1], -V.V[1]);
	const uniform FVector3f V221_2 = SetVector(V.V[2], V.V[2], -V.V[1]);
	const uniform FVector3f M000 = SetVector(M.M[0], M.M[0], M.M[0]);
	const uniform FVector3f V000 = SetVector(-V.V[0], -V.V[0], V.V[0]);
	const uniform FVector3f M884 = SetVector(M.M[8], M.M[8], M.M[4]);
	const uniform FVector3f V000_2 = SetVector(-V.V[0], V.V[0], V.V[0]);
	const uniform FVector3f M844 = SetVector(M.M[8], M.M[4], M.M[4]);
	const uniform FVector3f M1095 = SetVector(M.M[10], M.M[9], M.M[5]);
	const uniform FVector3f IM_2 = SetVector(Im, 0.0f, Im);
	const uniform FVector3f R2 = (V211 * (V221_2 * M000 + V000 * M884)) + (V000_2 * (V221_2 * M844 + V000 * M1095)) + IM_2;

	return SetSymmetricMatrix33FP32(R1.V[0], R1.V[1], R1.V[2], R2.V[0], R2.V[1], R2.V[2]);
}

static inline uniform FVector3f CalculateAngularVelocityFP32(
	const uniform FVector4f& R0,
	const uniform FVector4f& R1,
	const uniform float Dt)
{
	const uniform FVector4f R1Shortest = EnforceShortestArcFP32(R1, R0);
	const uniform FVector4f DRDt = SetVector4(
		(R1Shortest.V[0] - R0.V[0]) / Dt,
		(R1Shortest.V[1] - R0.V[1]) / Dt,
		(R1Shortest.V[2] - R0.V[2]) / Dt,
		(R1Shortest.V[3] - R0.V[3]) / Dt);
	const uniform FVector4f RInv = SetVector4(-R0.V[0], -R0.V[1], -R0.V[2], R0.V[3]);
	const uniform FVector4f W = MultiplyQuaternionFP32(DRDt, RInv);
	return SetVector(2.0f * W.V[0], 2.0f * W.V[1], 2.0f * W.V[2]);
}

export void UpdateJointDerivedStateFP32(
	const uniform FJointSolverStateFP32& State,
	uniform FJointSolverResultFP32& Result)
{
	for (uniform int BodyIndex = 0; BodyIndex < MaxConstrainedBodies; ++BodyIndex)
	{
		Result.Xs[BodyIndex] = State.Xs[BodyIndex];
		Result.Rs[BodyIndex] = State.Rs[BodyIndex];
		if (State.bUpdateDerived[BodyIndex])
		{
			const uniform FVector3f RotatedLocalX = RotateVectorFP32(State.Qs[BodyIndex], State.LocalXs[BodyIndex]);
			Result.Xs[BodyIndex] = SetVector(
				State.Ps[BodyIndex].V[0] + RotatedLocalX.V[0],
				State.Ps[BodyIndex].V[1] + RotatedLocalX.V[1],
				State.Ps[BodyIndex].V[2] + RotatedLocalX.V[2]);
			Result.Rs[BodyIndex] = MultiplyQuaternionFP32(State.Qs[BodyIndex], State.LocalRs[BodyIndex]);
		}
	}
	Result.Rs[1] = EnforceShortestArcFP32(Result.Rs[1], Result.Rs[0]);
}

export void ApplyPositionConstraintSoftFP32(
	const uniform FJointSolverStateFP32& State,
	const uniform FVector3f& Axis,
	const uniform float Dt,
	const uniform float JointStiffness,
	const uniform float JointDamping,
	const uniform bool bAccelerationMode,
	const uniform float Delta,
	const uniform float TargetVel,
	const uniform float Lambda,
	const uniform float LambdaLimit,
	const uniform bool bHasDamping,
	const uniform bool bLimitLambda,
	uniform FJointSolverResultFP32& Result)
{
	const uniform FVector3f AngularAxis0 = CrossFP32(SetVector(State.Xs[0].V[0] - State.Ps[0].V[0], State.Xs[0].V[1] - State.Ps[0].V[1], State.Xs[0].V[2] - State.Ps[0].V[2]), Axis);
	const uniform FVector3f AngularAxis1 = CrossFP32(SetVector(State.Xs[1].V[0] - State.Ps[1].V[0], State.Xs[1].V[1] - State.Ps[1].V[1], State.Xs[1].V[2] - State.Ps[1].V[2]), Axis);
	const uniform FVector3f IA0 = MultiplyMatrixVectorFP32(State.InvIs[0], AngularAxis0);
	const uniform FVector3f IA1 = MultiplyMatrixVectorFP32(State.InvIs[1], AngularAxis1);
	const uniform float II0 = AngularAxis0.V[0] * IA0.V[0] + AngularAxis0.V[1] * IA0.V[1] + AngularAxis0.V[2] * IA0.V[2];
	const uniform float II1 = AngularAxis1.V[0] * IA1.V[0] + AngularAxis1.V[1] * IA1.V[1] + AngularAxis1.V[2] * IA1.V[2];
	const uniform float II = State.InvMs[0] + II0 + State.InvMs[1] + II1;

	uniform float VelDt = 0.0f;
	if (bHasDamping)
	{
		const uniform FVector3f V0Dt = SetVector(State.Xs[0].V[0] - State.InitXs[0].V[0], State.Xs[0].V[1] - State.InitXs[0].V[1], State.Xs[0].V[2] - State.InitXs[0].V[2]);
		const uniform FVector3f V1Dt = SetVector(State.Xs[1].V[0] - State.InitXs[1].V[0], State.Xs[1].V[1] - State.InitXs[1].V[1], State.Xs[1].V[2] - State.InitXs[1].V[2]);
		VelDt = TargetVel * Dt + (V0Dt.V[0] - V1Dt.V[0]) * Axis.V[0] + (V0Dt.V[1] - V1Dt.V[1]) * Axis.V[1] + (V0Dt.V[2] - V1Dt.V[2]) * Axis.V[2];
	}

	const uniform float SpringMassScale = bAccelerationMode ? 1.0f / (State.InvMs[0] + State.InvMs[1]) : 1.0f;
	const uniform float S = SpringMassScale * JointStiffness * Dt * Dt;
	const uniform float D = SpringMassScale * JointDamping * Dt;
	const uniform float Multiplier = 1.0f / ((S + D) * II + 1.0f);
	uniform float DLambda = State.SolverStiffness * Multiplier * (S * Delta - D * VelDt - Lambda);
	if (bLimitLambda)
	{
		const uniform float MinDelta = -LambdaLimit - Lambda;
		const uniform float MaxDelta = LambdaLimit - Lambda;
		DLambda = min(max(DLambda, MinDelta), MaxDelta);
	}

	Result.DP[0] = ScaleFP32(Axis, State.InvMs[0] * DLambda);
	Result.DP[1] = ScaleFP32(Axis, -State.InvMs[1] * DLambda);
	Result.DR[0] = ScaleFP32(IA0, DLambda);
	Result.DR[1] = ScaleFP32(IA1, -DLambda);
	Result.DLambda = DLambda;
}

export void ApplyRotationConstraintSoftKDFP32(
	const uniform FJointSolverStateFP32& State,
	const uniform int KIndex,
	const uniform int DIndex,
	const uniform FVector3f& Axis,
	const uniform float Dt,
	const uniform float JointStiffness,
	const uniform float JointDamping,
	const uniform bool bAccelerationMode,
	const uniform float Angle,
	const uniform float AngVelTarget,
	const uniform float Lambda,
	const uniform float LambdaLimit,
	const uniform bool bHasDamping,
	const uniform bool bLimitLambda,
	uniform FJointSolverResultFP32& Result)
{
	const uniform FVector3f IA1 = MultiplyMatrixVectorFP32(State.InvIs[DIndex], Axis);
	const uniform float II1 = Axis.V[0] * IA1.V[0] + Axis.V[1] * IA1.V[1] + Axis.V[2] * IA1.V[2];
	const uniform float II = II1;

	uniform float AngVelDt = 0.0f;
	if (bHasDamping)
	{
		const uniform FVector3f W0Dt = CalculateAngularVelocityFP32(State.InitRs[KIndex], State.Rs[KIndex], 1.0f);
		const uniform FVector3f W1Dt = CalculateAngularVelocityFP32(State.InitRs[DIndex], State.Rs[DIndex], 1.0f);
		AngVelDt = AngVelTarget * Dt
			+ Axis.V[0] * (W0Dt.V[0] - W1Dt.V[0])
			+ Axis.V[1] * (W0Dt.V[1] - W1Dt.V[1])
			+ Axis.V[2] * (W0Dt.V[2] - W1Dt.V[2]);
	}

	const uniform float SpringMassScale = bAccelerationMode ? 1.0f / II : 1.0f;
	const uniform float S = SpringMassScale * JointStiffness * Dt * Dt;
	const uniform float D = SpringMassScale * JointDamping * Dt;
	const uniform float Multiplier = 1.0f / ((S + D) * II + 1.0f);
	uniform float DLambda = State.SolverStiffness * Multiplier * (S * Angle - D * AngVelDt - Lambda);
	if (bLimitLambda)
	{
		const uniform float MinDelta = -LambdaLimit - Lambda;
		const uniform float MaxDelta = LambdaLimit - Lambda;
		DLambda = min(max(DLambda, MinDelta), MaxDelta);
	}

	Result.DR[DIndex] = ScaleFP32(Axis, -(DLambda * II1));
	Result.DLambda = DLambda;
}

export void ApplyRotationConstraintSoftDDFP32(
	const uniform FJointSolverStateFP32& State,
	const uniform FVector3f& Axis,
	const uniform float Dt,
	const uniform float JointStiffness,
	const uniform float JointDamping,
	const uniform bool bAccelerationMode,
	const uniform float Angle,
	const uniform float AngVelTarget,
	const uniform float Lambda,
	const uniform float LambdaLimit,
	const uniform bool bHasDamping,
	const uniform bool bLimitLambda,
	uniform FJointSolverResultFP32& Result)
{
	const uniform FVector3f IA0 = MultiplyMatrixVectorFP32(State.InvIs[0], Axis);
	const uniform FVector3f IA1 = MultiplyMatrixVectorFP32(State.InvIs[1], Axis);
	const uniform float II0 = Axis.V[0] * IA0.V[0] + Axis.V[1] * IA0.V[1] + Axis.V[2] * IA0.V[2];
	const uniform float II1 = Axis.V[0] * IA1.V[0] + Axis.V[1] * IA1.V[1] + Axis.V[2] * IA1.V[2];
	const uniform float II = II0 + II1;

	uniform float AngVelDt = 0.0f;
	if (bHasDamping)
	{
		const uniform FVector3f W0Dt = CalculateAngularVelocityFP32(State.InitRs[0], State.Rs[0], 1.0f);
		const uniform FVector3f W1Dt = CalculateAngularVelocityFP32(State.InitRs[1], State.Rs[1], 1.0f);
		AngVelDt = AngVelTarget * Dt
			+ Axis.V[0] * (W0Dt.V[0] - W1Dt.V[0])
			+ Axis.V[1] * (W0Dt.V[1] - W1Dt.V[1])
			+ Axis.V[2] * (W0Dt.V[2] - W1Dt.V[2]);
	}

	const uniform float SpringMassScale = bAccelerationMode ? 1.0f / II : 1.0f;
	const uniform float S = SpringMassScale * JointStiffness * Dt * Dt;
	const uniform float D = SpringMassScale * JointDamping * Dt;
	const uniform float Multiplier = 1.0f / ((S + D) * II + 1.0f);
	uniform float DLambda = State.SolverStiffness * Multiplier * (S * Angle - D * AngVelDt - Lambda);
	if (bLimitLambda)
	{
		const uniform float MinDelta = -LambdaLimit - Lambda;
		const uniform float MaxDelta = LambdaLimit - Lambda;
		DLambda = min(max(DLambda, MinDelta), MaxDelta);
	}

	Result.DR[0] = ScaleFP32(Axis, DLambda * II0);
	Result.DR[1] = ScaleFP32(Axis, -(DLambda * II1));
	Result.DLambda = DLambda;
}

export void ApplyPointPositionConstraintKDFP32(
	const uniform FJointSolverStateFP32& State,
	const uniform int KIndex,
	const uniform int DIndex,
	const uniform FVector3f& CX,
	const uniform float InStiffness,
	uniform FJointSolverResultFP32& Result)
{
	const uniform FVector3f R = SetVector(
		State.Xs[DIndex].V[0] - State.Ps[DIndex].V[0],
		State.Xs[DIndex].V[1] - State.Ps[DIndex].V[1],
		State.Xs[DIndex].V[2] - State.Ps[DIndex].V[2]);
	const uniform FMatrix33f M = ComputeJointFactorMatrixFP32(R, State.InvIs[DIndex], State.InvMs[DIndex]);
	const uniform FMatrix33f MI = MatrixInverse(M);
	const uniform FVector3f DX = ScaleFP32(MultiplyMatrixVectorFP32(MI, CX), InStiffness);

	Result.DX = DX;
	Result.DP[DIndex] = ScaleFP32(DX, -State.InvMs[DIndex]);
	Result.DR[DIndex] = MultiplyMatrixVectorFP32(State.InvIs[DIndex], CrossFP32(R, NegateFP32(DX)));
}

export void ApplyPointPositionConstraintDDFP32(
	const uniform FJointSolverStateFP32& State,
	const uniform FVector3f& CX,
	const uniform float InStiffness,
	uniform FJointSolverResultFP32& Result)
{
	const uniform FVector3f R0 = SetVector(State.Xs[0].V[0] - State.Ps[0].V[0], State.Xs[0].V[1] - State.Ps[0].V[1], State.Xs[0].V[2] - State.Ps[0].V[2]);
	const uniform FVector3f R1 = SetVector(State.Xs[1].V[0] - State.Ps[1].V[0], State.Xs[1].V[1] - State.Ps[1].V[1], State.Xs[1].V[2] - State.Ps[1].V[2]);
	const uniform FMatrix33f M0 = ComputeJointFactorMatrixFP32(R0, State.InvIs[0], State.InvMs[0]);
	const uniform FMatrix33f M1 = ComputeJointFactorMatrixFP32(R1, State.InvIs[1], State.InvMs[1]);
	const uniform FMatrix33f MI = MatrixInverse(AddMatrixFP32(M0, M1));
	const uniform FVector3f DX = ScaleFP32(MultiplyMatrixVectorFP32(MI, CX), InStiffness);

	Result.DX = DX;
	Result.DP[0] = ScaleFP32(DX, State.InvMs[0]);
	Result.DP[1] = ScaleFP32(DX, -State.InvMs[1]);
	Result.DR[0] = MultiplyMatrixVectorFP32(State.InvIs[0], CrossFP32(R0, DX));
	Result.DR[1] = MultiplyMatrixVectorFP32(State.InvIs[1], CrossFP32(R1, NegateFP32(DX)));
}

