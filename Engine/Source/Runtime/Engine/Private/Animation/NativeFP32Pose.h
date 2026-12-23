// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "BoneIndices.h"
#include "Containers/Array.h"
#include "Containers/ArrayView.h"
#include "Math/Transform.h"

namespace UE::Anim::Private
{

class FNativeFP32Pose
{
public:
	FNativeFP32Pose() = default;

	explicit FNativeFP32Pose(int32 NumTransforms)
	{
		SetNumUninitialized(NumTransforms);
	}

	explicit FNativeFP32Pose(TArray<FTransform3f>&& InTransforms)
		: Transforms(MoveTemp(InTransforms))
	{
	}

	void Reserve(int32 NumTransforms)
	{
		Transforms.Reserve(NumTransforms);
	}

	void SetNumUninitialized(int32 NumTransforms)
	{
		check(NumTransforms >= 0);
		Transforms.SetNumUninitialized(NumTransforms);
	}

	int32 Num() const
	{
		return Transforms.Num();
	}

	TConstArrayView<FTransform3f> GetTransforms() const
	{
		return Transforms;
	}

	TArray<FTransform3f>& GetMutableTransforms()
	{
		return Transforms;
	}

private:
	TArray<FTransform3f> Transforms;
};

void BlendOverwrite(const FNativeFP32Pose& SourcePose, FNativeFP32Pose& ResultPose, float BlendWeight);
void BlendAccumulate(const FNativeFP32Pose& SourcePose, FNativeFP32Pose& ResultPose, float BlendWeight);
void NormalizeRotations(FNativeFP32Pose& Pose);
void Lerp(FNativeFP32Pose& PoseA, const FNativeFP32Pose& PoseB, float Alpha, TConstArrayView<FBoneIndexType> RequiredBones);

} // namespace UE::Anim::Private
