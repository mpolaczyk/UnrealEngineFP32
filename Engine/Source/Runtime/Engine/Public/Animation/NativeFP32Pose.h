// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AnimEncoding.h"
#include "Animation/AnimBoneCompressionCodec.h"
#include "BoneIndices.h"
#include "Containers/Array.h"
#include "Containers/ArrayView.h"
#include "Math/Transform.h"

class UAnimBoneCompressionCodec;
struct FAnimSequenceDecompressionContext;
struct FBoneContainer;
struct FCompactPoseBoneIndex;
struct FCompactPose;
template<class PoseType> struct FCSPose;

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
		bInitialized = !Transforms.IsEmpty();
	}

	void Reserve(int32 NumTransforms)
	{
		Transforms.Reserve(NumTransforms);
	}

	void SetNumUninitialized(int32 NumTransforms)
	{
		check(NumTransforms >= 0);
		Transforms.SetNumUninitialized(NumTransforms);
		bInitialized = false;
	}

	int32 Num() const
	{
		return Transforms.Num();
	}

	bool IsValid() const
	{
		return bInitialized && !Transforms.IsEmpty();
	}

	void MarkInitialized()
	{
		bInitialized = !Transforms.IsEmpty();
	}

	TConstArrayView<FTransform3f> GetTransforms() const
	{
		return Transforms;
	}

	TArray<FTransform3f>& GetMutableTransforms()
	{
		return Transforms;
	}

	ENGINE_API void ResetToRefPose(const FBoneContainer& RequiredBones);
	ENGINE_API void ResetToAdditiveIdentity();
	void CopyFromCompactPose(const FCompactPose& Pose);
	void CopyToCompactPose(FCompactPose& Pose) const;
	void ConvertToComponentSpace(const FBoneContainer& RequiredBones);
	void ConvertToLocalSpace(const FBoneContainer& RequiredBones);
	void CopyToComponentSpacePose(FCSPose<FCompactPose>& Pose) const;

private:
	TArray<FTransform3f> Transforms;
	bool bInitialized = false;
};

// Pre-fill the pose with reference or additive defaults. Unmapped channels retain those values.
#if UE_FP32_ANIMATION
UE::Anim::ENativePoseDecompressionResult DecompressPose3f(const UAnimBoneCompressionCodec& Codec, FAnimSequenceDecompressionContext& Context,
	const BoneTrackArray& RotationPairs, const BoneTrackArray& TranslationPairs, const BoneTrackArray& ScalePairs,
	FNativeFP32Pose& OutPose);
#endif

void BlendOverwrite(const FNativeFP32Pose& SourcePose, FNativeFP32Pose& ResultPose, float BlendWeight);
void BlendAccumulate(const FNativeFP32Pose& SourcePose, FNativeFP32Pose& ResultPose, float BlendWeight);
void NormalizeRotations(FNativeFP32Pose& Pose);
void Lerp(FNativeFP32Pose& PoseA, const FNativeFP32Pose& PoseB, float Alpha, TConstArrayView<FBoneIndexType> RequiredBones);

} // namespace UE::Anim::Private
