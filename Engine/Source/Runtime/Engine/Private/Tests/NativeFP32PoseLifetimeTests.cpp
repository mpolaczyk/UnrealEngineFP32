// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "Animation/NativeFP32Pose.h"
#include "Misc/AutomationTest.h"
#include "Misc/FP32Config.h"

#if WITH_DEV_AUTOMATION_TESTS && UE_FP32_ANIMATION

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNativeFP32PoseLifetimeTest,
	"System.Animation.NativeFP32PoseLifetime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FNativeFP32PoseLifetimeTest::RunTest(const FString& Parameters)
{
	using UE::Anim::Private::FNativeFP32Pose;
	using UE::Anim::Private::BlendOverwrite;

	FNativeFP32Pose DefaultPose;
	TestFalse(TEXT("A default pose is not initialized"), DefaultPose.IsValid());

	FNativeFP32Pose SizedDestination(4);
	TestEqual(TEXT("Sized destination preserves bone count"), SizedDestination.Num(), 4);
	TestFalse(TEXT("SetNumUninitialized leaves the pose invalid"), SizedDestination.IsValid());

	SizedDestination.ResetToAdditiveIdentity();
	TestTrue(TEXT("Additive initialization marks a full pose valid"), SizedDestination.IsValid());

	SizedDestination.SetNumUninitialized(2);
	TestFalse(TEXT("Bone-count resize invalidates existing native state"), SizedDestination.IsValid());

	SizedDestination.ResetToAdditiveIdentity();
	TestTrue(TEXT("Reset reinitializes a resized additive pose"), SizedDestination.IsValid());

	FNativeFP32Pose CopiedPose;
	CopiedPose = SizedDestination;
	TestTrue(TEXT("Copy assignment preserves initialized native state"), CopiedPose.IsValid());
	TestEqual(TEXT("Copy assignment preserves native bone count"), CopiedPose.Num(), 2);

	FNativeFP32Pose SourcePose(2);
	SourcePose.ResetToAdditiveIdentity();
	FNativeFP32Pose FreshDestination(2);
	TestFalse(TEXT("Fresh destination starts invalid"), FreshDestination.IsValid());
	BlendOverwrite(SourcePose, FreshDestination, 1.0f);
	TestTrue(TEXT("A full blend overwrite marks a fresh destination valid"), FreshDestination.IsValid());

	FNativeFP32Pose ResizedDestination;
	ResizedDestination = CopiedPose;
	ResizedDestination.SetNumUninitialized(5);
	TestFalse(TEXT("A bone-count change invalidates copied native state"), ResizedDestination.IsValid());

	return true;
}

#endif
