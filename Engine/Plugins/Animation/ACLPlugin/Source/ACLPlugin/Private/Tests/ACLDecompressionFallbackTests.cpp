// Copyright Epic Games, Inc. All Rights Reserved.

#include "ACLDecompressionImpl.h"
#include "AnimBoneCompressionCodec_ACL.h"
#include "AnimBoneCompressionCodec_ACLCustom.h"
#include "AnimBoneCompressionCodec_ACLDatabase.h"
#include "AnimBoneCompressionCodec_ACLSafe.h"
#include "AnimBoneCompressionCodec_ACL.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimBoneCompressionSettings.h"
#include "Animation/AnimCompressionTypes.h"
#include "AnimationUtils.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Misc/AutomationTest.h"
#include "Misc/FP32Config.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTransientACLClipTest,
	"System.Animation.NativeFP32Clip.TransientACL",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTransientACLClipTest::RunTest(const FString& Parameters)
{
	UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	if (!TestNotNull(TEXT("Transient ACL animation fixture"), Sequence)
		|| !TestNotNull(TEXT("Transient ACL fixture skeleton"), Sequence->GetSkeleton()))
	{
		return false;
	}
	Sequence->WaitOnExistingCompression();
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	if (!TestNotNull(TEXT("Transient ACL raw model"), Model))
	{
		return false;
	}

	TArray<FName> TrackNames;
	Model->GetBoneTrackNames(TrackNames);
	if (!TestTrue(TEXT("Transient ACL raw tracks exist"), !TrackNames.IsEmpty()))
	{
		return false;
	}

	const ITargetPlatform* Platform = GetTargetPlatformManagerRef().GetRunningTargetPlatform();
	UAnimBoneCompressionSettings* Settings = NewObject<UAnimBoneCompressionSettings>(GetTransientPackage());
	UAnimBoneCompressionCodec_ACL* Codec = NewObject<UAnimBoneCompressionCodec_ACL>(Settings);
	Settings->Codecs.Add(Codec);

	FCompressibleAnimData Compressible(
		Settings,
		nullptr,
		Sequence->GetSkeleton(),
		Sequence->Interpolation,
		Sequence->GetPlayLength(),
		1,
		Platform);
	Compressible.FullName = Sequence->GetPathName();
	Compressible.AnimFName = Sequence->GetFName();
	Compressible.SampledFrameRate = Sequence->GetSamplingFrameRate();
	Compressible.bIsValidAdditive = Sequence->IsValidAdditive();

	int32 MaxKeys = 1;
	for (const FName& TrackName : TrackNames)
	{
		TArray<FTransform> Keys;
		Model->GetBoneTrackTransforms(TrackName, Keys);
		MaxKeys = FMath::Max(MaxKeys, Keys.Num());

		FRawAnimSequenceTrack RawTrack;
		for (const FTransform& Key : Keys)
		{
			RawTrack.PosKeys.Emplace(Key.GetTranslation());
			RawTrack.RotKeys.Emplace(Key.GetRotation());
			RawTrack.ScaleKeys.Emplace(Key.GetScale3D());
		}
		Compressible.RawAnimationData.Add(MoveTemp(RawTrack));

		FTrackToSkeletonMap TrackMap;
		TrackMap.BoneTreeIndex = Sequence->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(TrackName);
		Compressible.TrackToSkeletonMapTable.Add(TrackMap);
	}
	Compressible.NumberOfKeys = MaxKeys;

	FCompressibleAnimDataResult CompressionResult;
	if (!TestTrue(TEXT("Transient ACL compression succeeds"), FAnimationUtils::CompressAnimBones(Compressible, CompressionResult))
		|| !CompressionResult.AnimData
		|| !CompressionResult.Codec
		|| !CompressionResult.Codec->GetClass()->GetName().StartsWith(TEXT("AnimBoneCompressionCodec_ACL")))
	{
		return false;
	}

	FCompressedAnimSequence Compressed;
	Compressible.Update(Compressed);
	Compressed.CompressedByteStream = MoveTemp(CompressionResult.CompressedByteStream);
	Compressed.CompressedDataStructure = MoveTemp(CompressionResult.AnimData);
	Compressed.BoneCompressionCodec = CompressionResult.Codec;

	const auto& Tracks = Compressed.CompressedTrackToSkeletonMapTable;
	if (!TestTrue(TEXT("Transient ACL has compressed tracks"), !Tracks.IsEmpty())
		|| !TestTrue(TEXT("Transient ACL has compressed bytes"), !Compressed.CompressedByteStream.IsEmpty()))
	{
		return false;
	}

	const TArray<uint8> BeforeBytes(Compressed.CompressedByteStream.GetData(), Compressed.CompressedByteStream.Num());
	const FIoHash BeforeKey = Sequence->GetDerivedDataKeyHash(Platform);
	const FReferenceSkeleton& RefSkeleton = Sequence->GetSkeleton()->GetReferenceSkeleton();
	const TArray<FTransform>& RefPose = Sequence->GetSkeleton()->GetRefLocalPoses();
	const FFrameRate Rate = Sequence->GetSamplingFrameRate();
	const double Duration = Sequence->GetPlayLength();

	BoneTrackArray Pairs;
	for (int32 Track = 0; Track < Tracks.Num(); ++Track)
	{
		const int32 Bone = Tracks[Track].BoneTreeIndex;
		if (!TestTrue(TEXT("Transient ACL track maps to a skeleton bone"), RefPose.IsValidIndex(Bone)))
		{
			return false;
		}
		Pairs.Add(BoneTrackPair(Bone, Track));
	}

	FMemMark Mark(FMemStack::Get());

	FAnimSequenceDecompressionContext Context(
		Rate,
		Rate.AsFrameTime(Duration).RoundToFrame().Value,
		Sequence->Interpolation,
		Sequence->GetFName(),
		*Compressed.CompressedDataStructure,
		RefPose,
		Tracks,
		Sequence->GetSkeleton(),
		Sequence->IsValidAdditive(),
		Sequence->AdditiveAnimType);

	for (double Time : { 0.0, Duration * 0.5, Duration })
	{
		TArray<FTransform> Stock = RefPose;
		TArray<FTransform3f> Native;
		Native.Reserve(Stock.Num());
		for (const FTransform& Atom : Stock)
		{
			Native.Emplace(Atom);
		}

		Context.Seek(Time);
		TArrayView<FTransform> StockView = MakeArrayView(Stock);
		Compressed.BoneCompressionCodec->DecompressPose(Context, Pairs, Pairs, Pairs, StockView);
		Context.Seek(Time);
		const UE::Anim::FAnimPoseDecompressionData Request(Pairs, Pairs, Pairs, MakeArrayView(Native));
		if (!TestTrue(TEXT("Transient ACL native decode succeeds"),
			Compressed.BoneCompressionCodec->TryDecompressPose3f(Context, Request) == UE::Anim::ENativePoseDecompressionResult::Succeeded))
		{
			return false;
		}

		for (const BoneTrackPair& Pair : Pairs)
		{
			if (!Stock[Pair.AtomIndex].Equals(FTransform(Native[Pair.AtomIndex]), UE_KINDA_SMALL_NUMBER))
			{
				AddError(FString::Printf(TEXT("Transient ACL mismatch at time %f bone %d"), Time, Pair.AtomIndex));
				return false;
			}
		}
	}

	TestTrue(TEXT("Transient ACL bytes unchanged"),
		BeforeBytes.Num() == Compressed.CompressedByteStream.Num()
		&& FMemory::Memcmp(BeforeBytes.GetData(), Compressed.CompressedByteStream.GetData(), BeforeBytes.Num()) == 0);
	TestTrue(TEXT("Transient ACL DDC key unchanged"), BeforeKey == Sequence->GetDerivedDataKeyHash(Platform));
	AddInfo(FString::Printf(TEXT("Transient ACL codec=%s tracks=%d bytes=%d CRC=%08x key=%s keys=%d raw=%d"),
		*Compressed.BoneCompressionCodec->GetClass()->GetName(),
		Tracks.Num(),
		BeforeBytes.Num(),
		FCrc::MemCrc32(BeforeBytes.GetData(), BeforeBytes.Num()),
		*LexToString(BeforeKey),
		MaxKeys,
		FRawAnimSequenceTrack::SingleKeySize));
	return true;
}

#endif
