// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/NativeFP32Pose.h"

#include "AutoRTFM.h"

#if INTEL_ISPC
#include "BonePose.ispc.generated.h"

static_assert(sizeof(ispc::FTransform3f) == sizeof(FTransform3f), "ISPC and C++ FTransform3f sizes must match");
static_assert(alignof(FTransform3f) >= alignof(ispc::FTransform3f), "C++ FTransform3f must satisfy ISPC alignment");
static_assert(sizeof(ispc::FVector4f) == sizeof(FQuat4f), "ISPC FVector4f and C++ FQuat4f sizes must match");
#endif

namespace UE::Anim::Private
{

void NormalizeRotations(FNativeFP32Pose& Pose)
{
	if (!ensureMsgf(Pose.IsValid(), TEXT("Cannot normalize an uninitialized native FP32 pose")))
	{
		return;
	}

	TArray<FTransform3f>& Transforms = Pose.GetMutableTransforms();
	if (Transforms.Num() == 0)
	{
		return;
	}

#if INTEL_ISPC
	UE_AUTORTFM_OPEN_NO_VALIDATION
	{
		AutoRTFM::RecordOpenWrite(Transforms.GetData(), Transforms.Num() * sizeof(FTransform3f));
		ispc::NormalizeRotations3f(
			reinterpret_cast<ispc::FTransform3f*>(Transforms.GetData()),
			Transforms.Num());
	};
#else
	for (FTransform3f& Transform : Transforms)
	{
		Transform.NormalizeRotation();
	}
#endif
}

} // namespace UE::Anim::Private
