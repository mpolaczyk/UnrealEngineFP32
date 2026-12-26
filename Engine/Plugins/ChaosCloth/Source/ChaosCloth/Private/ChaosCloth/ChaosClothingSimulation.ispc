// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#define EXPLICIT_VECTOR4 1

#include "Math/Vector.isph"
#include "Math/Quat.isph"
#include "Math/Transform.isph"

export void GetClothingSimulationData(uniform FVector3f Positions[],
									uniform FVector3f Normals[],
									const uniform FTransform3f &ReferenceSpaceTransform,
									const uniform FVector3f &LocalSpaceLocation,
									const uniform float LocalSpaceScale,
									const uniform int NumPositions)
{
	const uniform FVector4f RotationInverse = QuatInverse(ReferenceSpaceTransform.Rotation);
	const uniform FVector3f Translation = SetVector(ReferenceSpaceTransform.Translation);
	const uniform FVector3f SafeReciprocal = TransformGetSafeScaleReciprocal(SetVector(ReferenceSpaceTransform.Scale3D), FLOAT_SMALL_NUMBER);

	foreach(i = 0 ... NumPositions)
	{
		const uniform int Index = extract(i, 0);
		const FVector3f PositionFloat = VectorLoad(&Positions[Index]);
		const FVector3f NormalFloat = VectorLoad(&Normals[Index]);

		const FVector3f InputPositionVector = LocalSpaceScale * PositionFloat + LocalSpaceLocation;

		const FVector3f InputNormalVectorFloat = NormalFloat * -FLOAT_ONE;

		const FVector3f TranslatedPosition = InputPositionVector - Translation;

		const FVector3f VRPosition = VectorQuaternionRotateVector(RotationInverse, TranslatedPosition);
		const FVector3f VRNormal = VectorQuaternionRotateVector(RotationInverse, InputNormalVectorFloat);

		const FVector3f OutPosition = VRPosition * SafeReciprocal;
		const FVector3f OutNormal = VRNormal * SafeReciprocal;

		VectorStore(&Positions[Index], OutPosition);
		VectorStore(&Normals[Index], OutNormal);
	}
}
