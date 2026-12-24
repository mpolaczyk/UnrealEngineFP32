// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#define EXPLICIT_VECTOR4 1

#include "Misc/FP32Config.h"
#include "Math/Vector.isph"
#include "Math/Transform.isph"

static const uniform struct FVector4d DoubleNegateXVector = { {-1.0d, 1.0d, 1.0d, 1.0d} };
static const uniform struct FVector4d DoubleNegateYVector = { {1.0d, -1.0d, 1.0d, 1.0d} };
static const uniform struct FVector4d DoubleNegateZVector = { {1.0d, 1.0d, -1.0d, 1.0d} };

#define NegateXVector DoubleNegateXVector
#define NegateYVector DoubleNegateYVector
#define NegateZVector DoubleNegateZVector
#define NegateWVector DoubleNegateWVector


inline static void GrowToInclude(uniform FVector4 &Min, uniform FVector4 &Max, const uniform FVector4& V)
{
	Min = VectorMin(Min, V);
	Max = VectorMax(Max, V);
}

inline static void GrowToInclude(uniform FVector4f &Min, uniform FVector4f &Max, const uniform FVector4f& V)
{
	Min.V[0] = min(Min.V[0], V.V[0]);
	Min.V[1] = min(Min.V[1], V.V[1]);
	Min.V[2] = min(Min.V[2], V.V[2]);
	Min.V[3] = min(Min.V[3], V.V[3]);
	Max.V[0] = max(Max.V[0], V.V[0]);
	Max.V[1] = max(Max.V[1], V.V[1]);
	Max.V[2] = max(Max.V[2], V.V[2]);
	Max.V[3] = max(Max.V[3], V.V[3]);
}

static const uniform float FloatUnitRoundoff = 1.0f / 16777216.0f;
static const uniform float FloatGamma22 = (22.0f * FloatUnitRoundoff) / (1.0f - 22.0f * FloatUnitRoundoff);

inline static uniform float NextFloatUp(const uniform float Value)
{
	if (Value == 0.0f)
	{
		return floatbits(1);
	}

	const uniform int Bits = intbits(Value);
	return floatbits(Value > 0.0f ? Bits + 1 : Bits - 1);
}

inline static uniform float NextFloatDown(const uniform float Value)
{
	if (Value == 0.0f)
	{
		return floatbits(FLOAT_SIGN_BIT | 1);
	}

	const uniform int Bits = intbits(Value);
	return floatbits(Value > 0.0f ? Bits - 1 : Bits + 1);
}

inline static uniform FVector4f ConservativeTransformMargin(const uniform FTransform3f &SpaceTransform, const uniform FVector3f &MMin, const uniform FVector3f &MMax)
{
	// Assumes finite inputs and no intermediate overflow. The benchmark uses normalized
	// rotations, but the absolute-value envelope below also tracks the actual quaternion
	// components. FloatGamma22 is gamma(22): twelve dependent roundings cover corner
	// construction plus the transform, and ten cover construction/scaling of this envelope.
	uniform FVector4f InputAbs;
	InputAbs.V[0] = max(abs(MMin.V[0]), abs(MMax.V[0]));
	InputAbs.V[1] = max(abs(MMin.V[1]), abs(MMax.V[1]));
	InputAbs.V[2] = max(abs(MMin.V[2]), abs(MMax.V[2]));
	InputAbs.V[3] = 0.0f;

	uniform FVector4f ScaledAbs;
	ScaledAbs.V[0] = abs(SpaceTransform.Scale3D.V[0]) * InputAbs.V[0];
	ScaledAbs.V[1] = abs(SpaceTransform.Scale3D.V[1]) * InputAbs.V[1];
	ScaledAbs.V[2] = abs(SpaceTransform.Scale3D.V[2]) * InputAbs.V[2];
	ScaledAbs.V[3] = 0.0f;

	const uniform float QX = abs(SpaceTransform.Rotation.V[0]);
	const uniform float QY = abs(SpaceTransform.Rotation.V[1]);
	const uniform float QZ = abs(SpaceTransform.Rotation.V[2]);
	const uniform float QW = abs(SpaceTransform.Rotation.V[3]);

	uniform FVector4f TwiceCrossAbs;
	TwiceCrossAbs.V[0] = 2.0f * (QY * ScaledAbs.V[2] + QZ * ScaledAbs.V[1]);
	TwiceCrossAbs.V[1] = 2.0f * (QZ * ScaledAbs.V[0] + QX * ScaledAbs.V[2]);
	TwiceCrossAbs.V[2] = 2.0f * (QX * ScaledAbs.V[1] + QY * ScaledAbs.V[0]);
	TwiceCrossAbs.V[3] = 0.0f;

	uniform FVector4f RotateAbs;
	RotateAbs.V[0] = ScaledAbs.V[0] + QW * TwiceCrossAbs.V[0] + QY * TwiceCrossAbs.V[2] + QZ * TwiceCrossAbs.V[1];
	RotateAbs.V[1] = ScaledAbs.V[1] + QW * TwiceCrossAbs.V[1] + QZ * TwiceCrossAbs.V[0] + QX * TwiceCrossAbs.V[2];
	RotateAbs.V[2] = ScaledAbs.V[2] + QW * TwiceCrossAbs.V[2] + QX * TwiceCrossAbs.V[1] + QY * TwiceCrossAbs.V[0];
	RotateAbs.V[3] = 0.0f;

	uniform FVector4f Margin;
	Margin.V[0] = NextFloatUp(FloatGamma22 * (abs(SpaceTransform.Translation.V[0]) + RotateAbs.V[0]));
	Margin.V[1] = NextFloatUp(FloatGamma22 * (abs(SpaceTransform.Translation.V[1]) + RotateAbs.V[1]));
	Margin.V[2] = NextFloatUp(FloatGamma22 * (abs(SpaceTransform.Translation.V[2]) + RotateAbs.V[2]));
	Margin.V[3] = 0.0f;
	return Margin;
}

// Double bounds retain the full precision of the incoming transform.
export void TransformedAABB(const uniform FTransform &SpaceTransform, const uniform FVector &MMin, const uniform FVector &MMax, uniform FVector &NewMin, uniform FVector &NewMax)
{
	const uniform FVector4 Min = SetVector4(MMin.V[0], MMin.V[1], MMin.V[2], ZERO);
	const uniform FVector4 Max = SetVector4(MMax.V[0], MMax.V[1], MMax.V[2], ZERO);
	const uniform FVector4 CurrentExtents = Max - Min;

	uniform FVector4 MinToNewSpace = TransformPosition(SpaceTransform, Min);
	uniform FVector4 MaxToNewSpace = MinToNewSpace;
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max));

	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + ForwardVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - ForwardVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + RightVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - RightVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + UpVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - UpVector4 * CurrentExtents));

	NewMin = SetVector(MinToNewSpace);
	NewMax = SetVector(MaxToNewSpace);
}

inline static void TransformFloatCorners(const uniform FTransform3f &SpaceTransform, const uniform FVector3f &MMin, const uniform FVector3f &MMax, uniform FVector4f &MinToNewSpace, uniform FVector4f &MaxToNewSpace)
{
	const uniform FVector4f Min = SetVector4(MMin.V[0], MMin.V[1], MMin.V[2], 0.0f);
	const uniform FVector4f Max = SetVector4(MMax.V[0], MMax.V[1], MMax.V[2], 0.0f);
	const uniform FVector4f CurrentExtents = Max - Min;

	MinToNewSpace = TransformPosition(SpaceTransform, Min);
	MaxToNewSpace = MinToNewSpace;
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max));

	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + FloatForwardVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - FloatForwardVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + FloatRightVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - FloatRightVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + FloatUpVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - FloatUpVector4 * CurrentExtents));
}

export void TransformedAABBFloat(const uniform FTransform3f &SpaceTransform, const uniform FVector3f &MMin, const uniform FVector3f &MMax, uniform FVector3f &NewMin, uniform FVector3f &NewMax)
{
	uniform FVector4f MinToNewSpace, MaxToNewSpace;
	TransformFloatCorners(SpaceTransform, MMin, MMax, MinToNewSpace, MaxToNewSpace);
	NewMin = SetVector(MinToNewSpace);
	NewMax = SetVector(MaxToNewSpace);
}

export void TransformedAABBFloatConservative(const uniform FTransform3f &SpaceTransform, const uniform FVector3f &MMin, const uniform FVector3f &MMax, uniform FVector3f &NewMin, uniform FVector3f &NewMax)
{
	uniform FVector4f MinToNewSpace, MaxToNewSpace;
	TransformFloatCorners(SpaceTransform, MMin, MMax, MinToNewSpace, MaxToNewSpace);

	const uniform FVector4f Margin = ConservativeTransformMargin(SpaceTransform, MMin, MMax);
	NewMin.V[0] = NextFloatDown(MinToNewSpace.V[0] - Margin.V[0]);
	NewMin.V[1] = NextFloatDown(MinToNewSpace.V[1] - Margin.V[1]);
	NewMin.V[2] = NextFloatDown(MinToNewSpace.V[2] - Margin.V[2]);
	NewMax.V[0] = NextFloatUp(MaxToNewSpace.V[0] + Margin.V[0]);
	NewMax.V[1] = NextFloatUp(MaxToNewSpace.V[1] + Margin.V[1]);
	NewMax.V[2] = NextFloatUp(MaxToNewSpace.V[2] + Margin.V[2]);
}

export void TransformedAABBMixed(const uniform FTransform &SpaceTransform, const uniform FVector3f &MMin, const uniform FVector3f &MMax, uniform FVector3f &NewMin, uniform FVector3f &NewMax)
{
#if UE_FP32_CHAOS
	uniform FTransform3f Transform;
	Transform.Rotation = ConvertVector4NativeTo4f(SpaceTransform.Rotation);
	Transform.Translation = ConvertVector4NativeTo4f(SpaceTransform.Translation);
	Transform.Scale3D = ConvertVector4NativeTo4f(SpaceTransform.Scale3D);
	uniform FVector4f MinToNewSpace, MaxToNewSpace;
	TransformFloatCorners(Transform, MMin, MMax, MinToNewSpace, MaxToNewSpace);
	NewMin = SetVector(MinToNewSpace);
	NewMax = SetVector(MaxToNewSpace);
#else
	const uniform FVector Min3 = ConvertVector3fTo3Native(MMin);
	const uniform FVector Max3 = ConvertVector3fTo3Native(MMax);
	const uniform FVector4 Min = SetVector4(Min3.V[0], Min3.V[1], Min3.V[2], ZERO);
	const uniform FVector4 Max = SetVector4(Max3.V[0], Max3.V[1], Max3.V[2], ZERO);
	const uniform FVector4 CurrentExtents = Max - Min;

	uniform FVector4 MinToNewSpace = TransformPosition(SpaceTransform, Min);
	uniform FVector4 MaxToNewSpace = MinToNewSpace;
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max));

	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + ForwardVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - ForwardVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + RightVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - RightVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Min + UpVector4 * CurrentExtents));
	GrowToInclude(MinToNewSpace, MaxToNewSpace, TransformPosition(SpaceTransform, Max - UpVector4 * CurrentExtents));

	const uniform FVector4f MinToNewSpace4f = ConvertVector4NativeTo4f(MinToNewSpace);
	const uniform FVector4f MaxToNewSpace4f = ConvertVector4NativeTo4f(MaxToNewSpace);

	NewMin = SetVector(MinToNewSpace4f);
	NewMax = SetVector(MaxToNewSpace4f);
#endif
}

export void TransformedAABB2(const uniform FTransform &SpaceTransform, const uniform FVector &MMin, const uniform FVector &MMax, uniform FVector &NewMin, uniform FVector &NewMax)
{
	const uniform FVector4 Min = SetVector4(MMin.V[0], MMin.V[1], MMin.V[2], ZERO);
	const uniform FVector4 Max = SetVector4(MMax.V[0], MMax.V[1], MMax.V[2], ZERO);

	// Center-relative scaled verts
	// NOTE: Scale may be negative, but it does not impact the bounds calculation
	const uniform FVector4 Extent = 0.5 * SpaceTransform.Scale3D * (Max - Min);
	const uniform FVector4 Vert0 = Extent;										// (Extent.V[0],  Extent.V[1],  Extent.V[2])
	const uniform FVector4 Vert1 = Extent * NegateZVector;						// (Extent.V[0],  Extent.V[1], -Extent.V[2])
	const uniform FVector4 Vert2 = Extent * NegateYVector;						// (Extent.V[0], -Extent.V[1],  Extent.V[2])
	const uniform FVector4 Vert3 = Extent * (NegateYVector * NegateZVector);	// (Extent.V[0], -Extent.V[1], -Extent.V[2])

	// Rotated center-relative scaled verts
	const uniform FVector4 RVert0 = VectorQuaternionRotateVector(SpaceTransform.Rotation, Vert0);
	const uniform FVector4 RVert1 = VectorQuaternionRotateVector(SpaceTransform.Rotation, Vert1);
	const uniform FVector4 RVert2 = VectorQuaternionRotateVector(SpaceTransform.Rotation, Vert2);
	const uniform FVector4 RVert3 = VectorQuaternionRotateVector(SpaceTransform.Rotation, Vert3);

	// Max rotated scaled center-relative extent
	uniform FVector4 RExtent = VectorZero;
	RExtent = VectorMax(RExtent, VectorAbs(RVert0));
	RExtent = VectorMax(RExtent, VectorAbs(RVert1));
	RExtent = VectorMax(RExtent, VectorAbs(RVert2));
	RExtent = VectorMax(RExtent, VectorAbs(RVert3));

	// Transformed center
	// NOTE: This is where positive/negative scales matters
	const uniform FVector4 Center = 0.5 * (Min + Max);
	const uniform FVector4 TCenter = SpaceTransform.Translation + VectorQuaternionRotateVector(SpaceTransform.Rotation, (SpaceTransform.Scale3D * Center));

	// Transformed bounds
	NewMin = SetVector(TCenter - RExtent);
	NewMax = SetVector(TCenter + RExtent);
}
