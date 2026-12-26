// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#define EXPLICIT_VECTOR4 1

#include "ChaosCloth/ClothSimulationData.isph"

inline bool VectorIsFinite(const FVector3f& Vec)
{
	return (intbits(Vec.V[0]) & 0x7f800000) != 0x7f800000
		&& (intbits(Vec.V[1]) & 0x7f800000) != 0x7f800000
		&& (intbits(Vec.V[2]) & 0x7f800000) != 0x7f800000;
}

inline uniform bool TransformClothSimulDataImpl(uniform FVector3f Positions[],
											   uniform FVector3f Normals[],
											   const uniform FClothSimTransform &ReferenceSpaceTransform,
											   const uniform FClothSimReal LocalSpaceScale,
											   const uniform int NumPositions,
											   const uniform bool bCheckFinite)
{
	const uniform FClothSimVector4 RotationInverse = QuatInverse(ReferenceSpaceTransform.Rotation);
	const uniform FClothSimVector Translation = SetVector(ReferenceSpaceTransform.Translation);
	const uniform FClothSimVector SafeReciprocal = TransformGetSafeScaleReciprocal(SetVector(ReferenceSpaceTransform.Scale3D), CLOTH_SIM_SMALL_NUMBER);

	varying bool bIsFinite = true;
	foreach(i = 0 ... NumPositions)
	{
		const uniform int Index = extract(i, 0);
		const FClothSimVector Position = ClothToSimVector(VectorLoad(&Positions[Index]));
		const FClothSimVector Normal = ClothToSimVector(VectorLoad(&Normals[Index]) * -FLOAT_ONE);
		const FClothSimVector TranslatedPosition = Position * LocalSpaceScale - Translation;
		const FVector3f OutPosition = ClothToFloatVector(VectorQuaternionRotateVector(RotationInverse, TranslatedPosition) * SafeReciprocal);
		const FVector3f OutNormal = ClothToFloatVector(VectorQuaternionRotateVector(RotationInverse, Normal) * SafeReciprocal);

		if (bCheckFinite)
		{
			bIsFinite = bIsFinite && VectorIsFinite(OutPosition) && VectorIsFinite(OutNormal);
		}
		VectorStore(&Positions[Index], OutPosition);
		VectorStore(&Normals[Index], OutNormal);
	}
	return all(bIsFinite);
}

export void TransformClothSimulData(uniform FVector3f Positions[],
								   uniform FVector3f Normals[],
								   const uniform FClothSimTransform &ReferenceSpaceTransform,
								   const uniform FClothSimReal LocalSpaceScale,
								   const uniform int NumPositions)
{
	TransformClothSimulDataImpl(Positions, Normals, ReferenceSpaceTransform, LocalSpaceScale, NumPositions, false);
}

export uniform bool TransformClothSimulDataAndCheckFinite(uniform FVector3f Positions[],
														 uniform FVector3f Normals[],
														 const uniform FClothSimTransform &ReferenceSpaceTransform,
														 const uniform FClothSimReal LocalSpaceScale,
														 const uniform int NumPositions)
{
	return TransformClothSimulDataImpl(Positions, Normals, ReferenceSpaceTransform, LocalSpaceScale, NumPositions, true);
}
