// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "Animation/AnimationPoseData.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSlotEvaluationPose.h"


FAnimationPoseData::FAnimationPoseData(FPoseContext& InPoseContext)
	: Pose(InPoseContext.Pose), Curve(InPoseContext.Curve), Attributes(InPoseContext.CustomAttributes)
#if UE_FP32_ANIMATION
	, NativePose(&InPoseContext.NativePose)
	, NativeBlendScratch(&InPoseContext.NativeBlendScratch)
#endif
{
}

FAnimationPoseData::FAnimationPoseData(FSlotEvaluationPose& InSlotPoseContext)
	: Pose(InSlotPoseContext.Pose), Curve(InSlotPoseContext.Curve), Attributes(InSlotPoseContext.Attributes)
#if UE_FP32_ANIMATION
	, NativePose(nullptr)
	, NativeBlendScratch(nullptr)
#endif
{
}

FAnimationPoseData::FAnimationPoseData(FCompactPose& InPose, FBlendedCurve& InCurve, UE::Anim::FStackAttributeContainer& InAttributes)
	: Pose(InPose), Curve(InCurve), Attributes(InAttributes)
#if UE_FP32_ANIMATION
	, NativePose(nullptr)
	, NativeBlendScratch(nullptr)
#endif
{
}

FCompactPose& FAnimationPoseData::GetPose()
{
	return Pose;
}

const FCompactPose& FAnimationPoseData::GetPose() const
{
	return Pose;
}

#if UE_FP32_ANIMATION
UE::Anim::Private::FNativeFP32Pose& FAnimationPoseData::GetNativePose()
{
	UE::Anim::Private::FNativeFP32Pose* ValidNativePose = TryGetValidNativePose();
	check(ValidNativePose);
	return *ValidNativePose;
}

const UE::Anim::Private::FNativeFP32Pose& FAnimationPoseData::GetNativePose() const
{
	const UE::Anim::Private::FNativeFP32Pose* ValidNativePose = TryGetValidNativePose();
	check(ValidNativePose);
	return *ValidNativePose;
}

UE::Anim::Private::FNativeFP32Pose* FAnimationPoseData::TryGetNativePose()
{
	if (NativePose && NativePose->Num() == Pose.GetNumBones())
	{
		return NativePose;
	}
	return nullptr;
}

const UE::Anim::Private::FNativeFP32Pose* FAnimationPoseData::TryGetNativePose() const
{
	if (NativePose && NativePose->Num() == Pose.GetNumBones())
	{
		return NativePose;
	}
	return nullptr;
}

UE::Anim::Private::FNativeFP32Pose* FAnimationPoseData::TryGetValidNativePose()
{
	if (NativePose && NativePose->IsValid() && NativePose->Num() == Pose.GetNumBones())
	{
		return NativePose;
	}
	return nullptr;
}

const UE::Anim::Private::FNativeFP32Pose* FAnimationPoseData::TryGetValidNativePose() const
{
	if (NativePose && NativePose->IsValid() && NativePose->Num() == Pose.GetNumBones())
	{
		return NativePose;
	}
	return nullptr;
}

UE::Anim::Private::FNativeFP32Pose* FAnimationPoseData::TryGetNativeBlendScratch()
{
	return NativeBlendScratch;
}
#endif

FBlendedCurve& FAnimationPoseData::GetCurve()
{
	return Curve;
}

const FBlendedCurve& FAnimationPoseData::GetCurve() const
{
	return Curve;
}

UE::Anim::FStackAttributeContainer& FAnimationPoseData::GetAttributes()
{
	return Attributes;
}

const UE::Anim::FStackAttributeContainer& FAnimationPoseData::GetAttributes() const
{
	return Attributes;
}
