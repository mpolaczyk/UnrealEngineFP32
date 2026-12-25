// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/NativeFP32Pose.h"

#include "Animation/AnimBoneCompressionCodec.h"
#include "Animation/AnimBoneDecompressionData.h"
#include "Animation/Skeleton.h"
#include "AutoRTFM.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Math/ScalarRegister.h"

#if INTEL_ISPC
#include "AnimationRuntime.ispc.generated.h"

static_assert(sizeof(ispc::FTransform3f) == sizeof(FTransform3f), "ISPC and C++ FTransform3f sizes must match");
static_assert(alignof(FTransform3f) >= alignof(ispc::FTransform3f), "C++ FTransform3f must satisfy ISPC alignment");
static_assert(sizeof(ispc::FVector4f) == sizeof(FQuat4f), "ISPC FVector4f and C++ FQuat4f sizes must match");
#endif

namespace UE::Anim::Private
{

namespace
{

bool ValidateMatchingPoseSizes(const FNativeFP32Pose& SourcePose, const FNativeFP32Pose& ResultPose)
{
	return ensureMsgf(
		SourcePose.Num() == ResultPose.Num(),
		TEXT("Native FP32 pose sizes must match: source=%d result=%d"),
		SourcePose.Num(),
		ResultPose.Num());
}

} // namespace

void FNativeFP32Pose::ResetToRefPose(const FBoneContainer& RequiredBones)
{
	RequiredBones.FillWithCompactRefPose(Transforms);
	bInitialized = !Transforms.IsEmpty();

	// Retargeting-disabled debug/editor poses may use the skeleton ref-pose array directly.
	if (bInitialized && RequiredBones.GetDisableRetargeting() && RequiredBones.GetSkeletalMeshAsset())
	{
		checkSlow(RequiredBones.IsValid());
		const TArray<FTransform>& SkeletonRefPose = RequiredBones.GetSkeletonAsset()->GetRefLocalPoses();

		for (int32 CompactBoneIndex = 0; CompactBoneIndex < Transforms.Num(); ++CompactBoneIndex)
		{
			const int32 SkeletonBoneIndex = RequiredBones.GetSkeletonIndex(FCompactPoseBoneIndex(CompactBoneIndex));
			if (ensure(SkeletonBoneIndex != INDEX_NONE))
			{
				Transforms[CompactBoneIndex] = FTransform3f(SkeletonRefPose[SkeletonBoneIndex]);
			}
		}
	}
}

void FNativeFP32Pose::ResetToAdditiveIdentity()
{
	for (FTransform3f& Transform : Transforms)
	{
		Transform.SetIdentityZeroScale();
	}
	bInitialized = !Transforms.IsEmpty();
}

void FNativeFP32Pose::CopyFromCompactPose(const FCompactPose& Pose)
{
	const int32 NumBones = Pose.GetNumBones();
	if (Transforms.Num() != NumBones)
	{
		Transforms.SetNumUninitialized(NumBones);
	}

	for (FCompactPoseBoneIndex BoneIndex : Pose.ForEachBoneIndex())
	{
		Transforms[BoneIndex.GetInt()] = FTransform3f(Pose[BoneIndex]);
	}
	bInitialized = !Transforms.IsEmpty();
}

void FNativeFP32Pose::CopyToCompactPose(FCompactPose& Pose) const
{
	if (!ensure(IsValid() && Pose.GetNumBones() == Transforms.Num()))
	{
		return;
	}

	TArrayView<FTransform> CompactTransforms = Pose.GetMutableBones();
	for (int32 BoneIndex = 0; BoneIndex < Transforms.Num(); ++BoneIndex)
	{
		CompactTransforms[BoneIndex] = FTransform(Transforms[BoneIndex]);
	}
}

void FNativeFP32Pose::ConvertToComponentSpace(const FBoneContainer& RequiredBones)
{
	for (int32 BoneIndex = 1; BoneIndex < Transforms.Num(); ++BoneIndex)
	{
		const int32 ParentIndex = RequiredBones.GetParentBoneIndex(FCompactPoseBoneIndex(BoneIndex)).GetInt();
		if (ParentIndex != INDEX_NONE)
		{
			Transforms[BoneIndex] = Transforms[BoneIndex] * Transforms[ParentIndex];
			Transforms[BoneIndex].NormalizeRotation();
		}
	}
}

void FNativeFP32Pose::ConvertToLocalSpace(const FBoneContainer& RequiredBones)
{
	for (int32 BoneIndex = Transforms.Num() - 1; BoneIndex > 0; --BoneIndex)
	{
		const int32 ParentIndex = RequiredBones.GetParentBoneIndex(FCompactPoseBoneIndex(BoneIndex)).GetInt();
		if (ParentIndex != INDEX_NONE)
		{
			Transforms[BoneIndex].SetToRelativeTransform(Transforms[ParentIndex]);
			Transforms[BoneIndex].NormalizeRotation();
		}
	}
}

void FNativeFP32Pose::CopyToComponentSpacePose(FCSPose<FCompactPose>& Pose) const
{
	if (!ensure(IsValid() && Pose.GetPose().GetNumBones() == Transforms.Num()))
	{
		return;
	}
	for (int32 BoneIndex = 0; BoneIndex < Transforms.Num(); ++BoneIndex)
	{
		Pose.SetComponentSpaceTransform(FCompactPoseBoneIndex(BoneIndex), FTransform(Transforms[BoneIndex]));
	}
}

#if UE_FP32_ANIMATION
UE::Anim::ENativePoseDecompressionResult DecompressPose3f(const UAnimBoneCompressionCodec& Codec, FAnimSequenceDecompressionContext& Context,
	const BoneTrackArray& RotationPairs, const BoneTrackArray& TranslationPairs, const BoneTrackArray& ScalePairs,
	FNativeFP32Pose& OutPose)
{
	if (RotationPairs.IsEmpty() && TranslationPairs.IsEmpty() && ScalePairs.IsEmpty())
	{
		return UE::Anim::ENativePoseDecompressionResult::Succeeded;
	}

	if (!ensureMsgf(Codec.SupportsPoseFormat(EAnimationPoseFormatType::AnimBP3f),
		TEXT("Bone codec does not support native FP32 pose decompression")))
	{
		return UE::Anim::ENativePoseDecompressionResult::Unsupported;
	}

	if (!ensureMsgf(OutPose.IsValid() && OutPose.Num() > 0,
		TEXT("Native FP32 pose decompression requires an initialized non-empty output pose")))
	{
		return UE::Anim::ENativePoseDecompressionResult::Invalid;
	}

	const FAnimPoseDecompressionData Data(RotationPairs, TranslationPairs, ScalePairs, MakeArrayView(OutPose.GetMutableTransforms()));
	return Codec.TryDecompressPose3f(Context, Data);
}
#endif

void BlendOverwrite(const FNativeFP32Pose& SourcePose, FNativeFP32Pose& ResultPose, float BlendWeight)
{
	if (!ensureMsgf(SourcePose.IsValid(), TEXT("Cannot read from an uninitialized native FP32 source pose")) ||
		!ValidateMatchingPoseSizes(SourcePose, ResultPose) ||
		SourcePose.Num() == 0)
	{
		return;
	}

	const TConstArrayView<FTransform3f> SourceTransforms = SourcePose.GetTransforms();
	TArray<FTransform3f>& ResultTransforms = ResultPose.GetMutableTransforms();

#if INTEL_ISPC
	UE_AUTORTFM_OPEN_NO_VALIDATION
	{
		AutoRTFM::RecordOpenWrite(ResultTransforms.GetData(), ResultTransforms.Num() * sizeof(FTransform3f));
		ispc::BlendTransformOverwrite3f(
			reinterpret_cast<const ispc::FTransform3f*>(SourceTransforms.GetData()),
			reinterpret_cast<ispc::FTransform3f*>(ResultTransforms.GetData()),
			BlendWeight,
			SourceTransforms.Num());
	};
#else
	const ScalarRegister Weight(BlendWeight);
	for (int32 TransformIndex = 0; TransformIndex < SourceTransforms.Num(); ++TransformIndex)
	{
		const FTransform3f SourceTransform = SourceTransforms[TransformIndex];
		ResultTransforms[TransformIndex] = SourceTransform * Weight;
	}
#endif
	ResultPose.MarkInitialized();
}

void BlendAccumulate(const FNativeFP32Pose& SourcePose, FNativeFP32Pose& ResultPose, float BlendWeight)
{
	if (!ensureMsgf(SourcePose.IsValid(), TEXT("Cannot read from an uninitialized native FP32 source pose")) ||
		!ensureMsgf(ResultPose.IsValid(), TEXT("Cannot read or write to an uninitialized native FP32 result pose")) ||
		!ValidateMatchingPoseSizes(SourcePose, ResultPose) ||
		SourcePose.Num() == 0)
	{
		return;
	}

	const TConstArrayView<FTransform3f> SourceTransforms = SourcePose.GetTransforms();
	TArray<FTransform3f>& ResultTransforms = ResultPose.GetMutableTransforms();

#if INTEL_ISPC
	UE_AUTORTFM_OPEN_NO_VALIDATION
	{
		AutoRTFM::RecordOpenWrite(ResultTransforms.GetData(), ResultTransforms.Num() * sizeof(FTransform3f));
		ispc::BlendTransformAccumulate3f(
			reinterpret_cast<const ispc::FTransform3f*>(SourceTransforms.GetData()),
			reinterpret_cast<ispc::FTransform3f*>(ResultTransforms.GetData()),
			BlendWeight,
			SourceTransforms.Num());
	};
#else
	const ScalarRegister Weight(BlendWeight);
	for (int32 TransformIndex = 0; TransformIndex < SourceTransforms.Num(); ++TransformIndex)
	{
		const FTransform3f SourceTransform = SourceTransforms[TransformIndex];
		ResultTransforms[TransformIndex].AccumulateWithShortestRotation(SourceTransform, Weight);
	}
#endif
}

void Lerp(
	FNativeFP32Pose& PoseA,
	const FNativeFP32Pose& PoseB,
	float Alpha,
	TConstArrayView<FBoneIndexType> RequiredBones)
{
	if (!ensureMsgf(PoseA.IsValid(), TEXT("Cannot write to an uninitialized native FP32 result pose")) ||
		!ensureMsgf(PoseB.IsValid(), TEXT("Cannot read from an uninitialized native FP32 source pose")) ||
		!ValidateMatchingPoseSizes(PoseB, PoseA) ||
		RequiredBones.Num() == 0)
	{
		return;
	}

	for (FBoneIndexType BoneIndex : RequiredBones)
	{
		if (!ensureMsgf(PoseA.GetTransforms().IsValidIndex(BoneIndex), TEXT("Native FP32 pose bone index %u is out of range"), BoneIndex))
		{
			return;
		}
	}

	TArray<FTransform3f>& ATransforms = PoseA.GetMutableTransforms();
	const TConstArrayView<FTransform3f> BTransforms = PoseB.GetTransforms();

#if INTEL_ISPC
	UE_AUTORTFM_OPEN_NO_VALIDATION
	{
		AutoRTFM::RecordOpenWrite(ATransforms.GetData(), ATransforms.Num() * sizeof(FTransform3f));
		ispc::LerpBoneTransforms3f(
			reinterpret_cast<ispc::FTransform3f*>(ATransforms.GetData()),
			reinterpret_cast<const ispc::FTransform3f*>(BTransforms.GetData()),
			Alpha,
			RequiredBones.GetData(),
			RequiredBones.Num());
	};
#else
	const ScalarRegister OneMinusAlpha(1.0f - Alpha);
	const ScalarRegister BlendAlpha(Alpha);

	for (FBoneIndexType BoneIndex : RequiredBones)
	{
		FTransform3f ATransform = ATransforms[BoneIndex];
		const FTransform3f BTransform = BTransforms[BoneIndex];
		ATransform *= OneMinusAlpha;
		ATransform.AccumulateWithShortestRotation(BTransform, BlendAlpha);
		ATransform.NormalizeRotation();
		ATransforms[BoneIndex] = ATransform;
	}
#endif
}

} // namespace UE::Anim::Private
