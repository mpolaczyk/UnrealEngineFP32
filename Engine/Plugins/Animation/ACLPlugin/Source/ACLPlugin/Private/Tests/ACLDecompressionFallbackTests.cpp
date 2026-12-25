// Copyright Epic Games, Inc. All Rights Reserved.

#include "ACLDecompressionImpl.h"
#include "AnimBoneCompressionCodec_ACL.h"
#include "AnimBoneCompressionCodec_ACLCustom.h"
#include "AnimBoneCompressionCodec_ACLDatabase.h"
#include "AnimBoneCompressionCodec_ACLSafe.h"
#include "Misc/AutomationTest.h"
#include "Misc/FP32Config.h"

#if WITH_DEV_AUTOMATION_TESTS && UE_FP32_ANIMATION

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FACLDecompressionFallbackTest,
	"System.Animation.ACLDecompressionFallback",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FACLDecompressionFallbackTest::RunTest(const FString& Parameters)
{
	BoneTrackArray NoScalePairs;
	NoScalePairs.Add(BoneTrackPair{ 999, 999 });

	TestTrue(
		TEXT("Unused scale mappings are safe for clips without scale"),
		ValidateTrackToAtomsScalePairs(NoScalePairs, 4, 3, false));

	TestFalse(
		TEXT("Scale mappings are validated for clips with scale"),
		ValidateTrackToAtomsScalePairs(NoScalePairs, 4, 3, true));

	BoneTrackArray InvalidTrackPairs;
	InvalidTrackPairs.Add(BoneTrackPair{ 0, 4 });
	TestFalse(
		TEXT("Track indices outside the compressed clip are rejected"),
		ValidateTrackToAtomsPairs(InvalidTrackPairs, 4, 3));

	BoneTrackArray InvalidAtomPairs;
	InvalidAtomPairs.Add(BoneTrackPair{ 3, 0 });
	TestFalse(
		TEXT("Atom indices outside the output pose are rejected"),
		ValidateTrackToAtomsPairs(InvalidAtomPairs, 4, 3));

	BoneTrackArray ValidPairs;
	ValidPairs.Add(BoneTrackPair{ 2, 0 });
	TestTrue(
		TEXT("Valid track and atom indices pass native mapping validation"),
		ValidateTrackToAtomsPairs(ValidPairs, 4, 3));

	TestTrue(TEXT("ACL codec advertises native AnimBP3f"), NewObject<UAnimBoneCompressionCodec_ACL>()->SupportsPoseFormat(EAnimationPoseFormatType::AnimBP3f));
	TestTrue(TEXT("ACL custom codec advertises native AnimBP3f"), NewObject<UAnimBoneCompressionCodec_ACLCustom>()->SupportsPoseFormat(EAnimationPoseFormatType::AnimBP3f));
	TestTrue(TEXT("ACL database codec advertises native AnimBP3f"), NewObject<UAnimBoneCompressionCodec_ACLDatabase>()->SupportsPoseFormat(EAnimationPoseFormatType::AnimBP3f));
	TestTrue(TEXT("ACL safe codec advertises native AnimBP3f"), NewObject<UAnimBoneCompressionCodec_ACLSafe>()->SupportsPoseFormat(EAnimationPoseFormatType::AnimBP3f));

	TestFalse(TEXT("ACL codec rejects an invalid native format index"), NewObject<UAnimBoneCompressionCodec_ACL>()->SupportsPoseFormat(static_cast<EAnimationPoseFormatType>(255)));

	return true;
}

#endif
