// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#define EXPLICIT_VECTOR4 1

#include "Math/Transform.isph"
#include "Math/Quat.isph"
#include "RawFloatTransform.isph"

export void NormalizeRotations(uniform FTransform Bones[],
								const uniform int NumBones)
{
	for(uniform int BoneIdx = 0; BoneIdx < NumBones; BoneIdx++)
	{
		const uniform FVector4f Rotation = ConvertVector4NativeTo4f(Bones[BoneIdx].Rotation);
		Bones[BoneIdx].Rotation = ConvertVector4fTo4Native(NormalizeQuaternionFloat(Rotation));
	}
}

export void ResetToAdditiveIdentity(uniform FTransform Bones[],
									const uniform int NumBones)
{
	for(uniform int BoneIdx = 0; BoneIdx < NumBones; BoneIdx++)
	{
		Bones[BoneIdx].Rotation = Vector0001;
		Bones[BoneIdx].Translation = VectorZero;
		Bones[BoneIdx].Scale3D = VectorZero;
	}
}