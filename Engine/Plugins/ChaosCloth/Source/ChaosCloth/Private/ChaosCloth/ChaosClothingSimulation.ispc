// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#define EXPLICIT_VECTOR4 1

#include "ChaosCloth/ClothSimulationData.isph"

export void GetClothingSimulationData(uniform FVector3f Positions[],
									  uniform FVector3f Normals[],
									  const uniform FClothSimTransform &ReferenceSpaceTransform,
									  const uniform FClothSimVector &LocalSpaceLocation,
									  const uniform FClothSimReal LocalSpaceScale,
									  const uniform int NumPositions)
{
	const uniform FClothSimVector4 RotationInverse = QuatInverse(ReferenceSpaceTransform.Rotation);
	const uniform FClothSimVector Translation = SetVector(ReferenceSpaceTransform.Translation);
	const uniform FClothSimVector SafeReciprocal = TransformGetSafeScaleReciprocal(SetVector(ReferenceSpaceTransform.Scale3D), CLOTH_SIM_SMALL_NUMBER);

	foreach(i = 0 ... NumPositions)
	{
		const uniform int Index = extract(i, 0);
		const FClothSimVector Position = ClothToSimVector(VectorLoad(&Positions[Index]));
		const FClothSimVector Normal = ClothToSimVector(VectorLoad(&Normals[Index]) * -FLOAT_ONE);
		const FClothSimVector TranslatedPosition = LocalSpaceScale * Position + LocalSpaceLocation - Translation;
		const FClothSimVector OutPosition = VectorQuaternionRotateVector(RotationInverse, TranslatedPosition) * SafeReciprocal;
		const FClothSimVector OutNormal = VectorQuaternionRotateVector(RotationInverse, Normal) * SafeReciprocal;

		VectorStore(&Positions[Index], ClothToFloatVector(OutPosition));
		VectorStore(&Normals[Index], ClothToFloatVector(OutNormal));
	}
}
