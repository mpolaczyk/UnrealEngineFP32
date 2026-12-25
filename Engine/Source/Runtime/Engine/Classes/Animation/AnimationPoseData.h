// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CoreMinimal.h"
#include "Misc/FP32Config.h"

struct FCompactPose;
struct FBlendedCurve;
struct FPoseContext;
struct FSlotEvaluationPose;

namespace UE
{
namespace Anim
{
struct FStackAttributeContainer;
namespace Private
{
class FNativeFP32Pose;
}
}
}

/** Structure used for passing around animation pose related data throughout the Animation Runtime */
struct FAnimationPoseData
{
	ENGINE_API FAnimationPoseData(FPoseContext& InPoseContext);
	ENGINE_API FAnimationPoseData(FSlotEvaluationPose& InSlotPoseContext);
	ENGINE_API FAnimationPoseData(FCompactPose& InPose, FBlendedCurve& InCurve, UE::Anim::FStackAttributeContainer& InAttributes);
	
	/** No default constructor, or assignment */
	FAnimationPoseData() = delete;
	FAnimationPoseData& operator=(FAnimationPoseData&& Other) = delete;

	/** Getters for the wrapped structures */
	ENGINE_API const FCompactPose& GetPose() const;
	ENGINE_API FCompactPose& GetPose();
#if UE_FP32_ANIMATION
	ENGINE_API UE::Anim::Private::FNativeFP32Pose& GetNativePose();
	ENGINE_API const UE::Anim::Private::FNativeFP32Pose& GetNativePose() const;
	ENGINE_API UE::Anim::Private::FNativeFP32Pose* TryGetNativePose();
	ENGINE_API const UE::Anim::Private::FNativeFP32Pose* TryGetNativePose() const;
	ENGINE_API UE::Anim::Private::FNativeFP32Pose* TryGetValidNativePose();
	ENGINE_API const UE::Anim::Private::FNativeFP32Pose* TryGetValidNativePose() const;
	ENGINE_API UE::Anim::Private::FNativeFP32Pose* TryGetNativeBlendScratch();
#endif
	ENGINE_API const FBlendedCurve& GetCurve() const;
	ENGINE_API FBlendedCurve& GetCurve();
	ENGINE_API const UE::Anim::FStackAttributeContainer& GetAttributes() const;
	ENGINE_API UE::Anim::FStackAttributeContainer& GetAttributes();

protected:
	FCompactPose& Pose;
	FBlendedCurve& Curve;
	UE::Anim::FStackAttributeContainer& Attributes;
#if UE_FP32_ANIMATION
	UE::Anim::Private::FNativeFP32Pose* NativePose;
	UE::Anim::Private::FNativeFP32Pose* NativeBlendScratch;
#endif
};
