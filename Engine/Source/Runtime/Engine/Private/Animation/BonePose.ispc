// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#define EXPLICIT_VECTOR4 1

#include "Math/Transform.isph"
#include "Math/Quat.isph"
#include "RawFloatTransform.isph"

template<typename PoseTransform>
inline void NormalizeRotationsKernel(uniform PoseTransform Bones[],
									 const uniform int NumBones)
{
	for(uniform int BoneIdx = 0; BoneIdx < NumBones; BoneIdx++)
	{
		const uniform FVector4f Rotation = NarrowPoseVectorToFloat(Bones[BoneIdx].Rotation);
		StoreRotationFromFloat(Bones[BoneIdx].Rotation, NormalizeQuaternionFloat(Rotation));
	}
}

export void NormalizeRotations(uniform FTransform Bones[],
								const uniform int NumBones)
{
	NormalizeRotationsKernel(Bones, NumBones);
}

export void NormalizeRotations3f(uniform FTransform3f Bones[],
								 const uniform int NumBones)
{
	NormalizeRotationsKernel(Bones, NumBones);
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