// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "Animation/NativeFP32Pose.h"
#include "Animation/AnimBoneDecompressionData.h"
#include "Animation/SequenceDecompressionDispatch.h"
#include "Misc/AutomationTest.h"
#include "Misc/FP32Config.h"

#if UE_FP32_ANIMATION
static_assert(sizeof(FTransform3f) == 48, "Native FP32 pose atom layout must remain 48 bytes");
static_assert(alignof(FTransform3f) >= 16, "Native FP32 pose atom alignment must support float4 fields");
#endif

#if WITH_DEV_AUTOMATION_TESTS && UE_FP32_ANIMATION

#if WITH_EDITOR
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceDecompressionContext.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "Engine/SkeletalMesh.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Misc/CommandLine.h"
#include "ReferenceSkeleton.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNativeFP32ClipTest, "System.Animation.NativeFP32Clip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNativeFP32ClipTest::RunTest(const FString& Parameters)
{
	FString AssetPath;
	if (!FParse::Value(FCommandLine::Get(), TEXT("FP32Clip="), AssetPath))
	{
		AddInfo(TEXT("Skipped: supply -FP32Clip=<animation object path> to compare codec outputs."));
		return true;
	}
	UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *AssetPath);
	if (!TestNotNull(TEXT("Animation fixture"), Sequence) || !TestNotNull(TEXT("Fixture skeleton"), Sequence->GetSkeleton()))
	{
		return false;
	}
	Sequence->WaitOnExistingCompression();
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	if (!TestNotNull(TEXT("Raw animation model"), Model))
	{
		return false;
	}
	TArray<FName> TrackNames;
	Model->GetBoneTrackNames(TrackNames);
	if (!TestTrue(TEXT("Raw bone tracks available"), !TrackNames.IsEmpty()))
	{
		return false;
	}
	TArray<FTransform> Keys;
	Model->GetBoneTrackTransforms(TrackNames[0], Keys);
	FRawAnimSequenceTrack Raw;
	for (const FTransform& Key : Keys)
	{
		Raw.PosKeys.Emplace(Key.GetTranslation());
		Raw.RotKeys.Emplace(Key.GetRotation());
		Raw.ScaleKeys.Emplace(Key.GetScale3D());
	}
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	constexpr int32 BulkVersion = FUE5ReleaseStreamObjectVersion::RawAnimSequenceTrackSerializer;
	const FGuid& VersionGuid = FUE5ReleaseStreamObjectVersion::GUID;
	if (!TestTrue(TEXT("Bulk track serialized"), !Keys.IsEmpty() && Raw.Serialize(Writer) && !Writer.IsError() && !Bytes.IsEmpty()))
	{
		return false;
	}
	FRawAnimSequenceTrack Loaded;
	FMemoryReader Reader(Bytes);
	Reader.SetCustomVersion(VersionGuid, BulkVersion - 1, NAME_None);
	TestTrue(TEXT("Pre-bulk version delegates without consuming bytes"), !Loaded.Serialize(Reader) && Reader.Tell() == 0);
	Reader.SetCustomVersion(VersionGuid, BulkVersion, NAME_None);
	TestTrue(TEXT("Bulk track round trip"), Loaded.Serialize(Reader) && !Reader.IsError() && Reader.AtEnd() &&
		Loaded.PosKeys == Raw.PosKeys && Loaded.RotKeys == Raw.RotKeys && Loaded.ScaleKeys == Raw.ScaleKeys);
	AddInfo(FString::Printf(TEXT("Raw version=%d bulk threshold=%d keys=%d bytes=%d"), Writer.CustomVer(VersionGuid), BulkVersion, Keys.Num(), Bytes.Num()));
	const ITargetPlatform* Platform = GetTargetPlatformManagerRef().GetRunningTargetPlatform();
	const FIoHash BeforeKey = Sequence->GetDerivedDataKeyHash(Platform);
	const FFrameRate Rate = Sequence->GetSamplingFrameRate();
	const double Duration = Sequence->GetPlayLength();
	const auto& RefPose = Sequence->GetSkeleton()->GetRefLocalPoses();
	{
		auto ScopedData = Sequence->GetCompressedData();
		const FCompressedAnimSequence& Data = ScopedData.Get();
		const auto& Tracks = Data.CompressedTrackToSkeletonMapTable;
		if (!Data.BoneCompressionCodec || !Data.CompressedDataStructure || Tracks.IsEmpty() || Data.CompressedByteStream.IsEmpty())
		{
			AddError(TEXT("Fixture must contain compressed bone tracks"));
			return false;
		}
		const TArray<uint8> BeforeBytes(Data.CompressedByteStream.GetData(), Data.CompressedByteStream.Num());
		if (!TestTrue(TEXT("Fixture uses ACL"), Data.BoneCompressionCodec->GetClass()->GetName().StartsWith(TEXT("AnimBoneCompressionCodec_ACL"))))
		{
			return false;
		}
		AddInfo(FString::Printf(TEXT("Codec=%s tracks=%d bytes=%d CRC=%08x key=%s"), *Data.BoneCompressionCodec->GetClass()->GetName(),
			Tracks.Num(), BeforeBytes.Num(), FCrc::MemCrc32(BeforeBytes.GetData(), BeforeBytes.Num()), *LexToString(BeforeKey)));
		FMemMark Mark(FMemStack::Get());
		BoneTrackArray Pairs;
		for (int32 Track = 0; Track < Tracks.Num(); ++Track)
		{
			const int32 Bone = Tracks[Track].BoneTreeIndex;
			if (!TestTrue(TEXT("Track maps to a skeleton bone"), RefPose.IsValidIndex(Bone)))
			{
				return false;
			}
			Pairs.Add(BoneTrackPair(Bone, Track));
		}
		FAnimSequenceDecompressionContext Context(Rate, Rate.AsFrameTime(Duration).RoundToFrame().Value,
			Sequence->Interpolation, Sequence->GetFName(), *Data.CompressedDataStructure, RefPose, Tracks,
			Sequence->GetSkeleton(), Sequence->IsValidAdditive(), Sequence->AdditiveAnimType);
		for (double Time : { 0.0, Duration * 0.5, Duration })
		{
			TArray<FTransform> Stock = RefPose;
			if (Sequence->IsValidAdditive())
			{
				for (FTransform& Atom : Stock)
				{
					Atom.SetIdentityZeroScale();
				}
			}
			TArray<FTransform3f> Native;
			Native.Reserve(Stock.Num());
			for (const FTransform& Atom : Stock)
			{
				Native.Emplace(Atom);
			}
			auto StockView = MakeArrayView(Stock);
			Context.Seek(Time);
			Data.BoneCompressionCodec->DecompressPose(Context, Pairs, Pairs, Pairs, StockView);
			Context.Seek(Time);
			const UE::Anim::FAnimPoseDecompressionData Request(Pairs, Pairs, Pairs, MakeArrayView(Native));
			if (!TestTrue(TEXT("Native decode succeeded"), Data.BoneCompressionCodec->TryDecompressPose3f(Context, Request) == UE::Anim::ENativePoseDecompressionResult::Succeeded))
			{
				return false;
			}
			for (const BoneTrackPair& Pair : Pairs)
			{
				if (!Stock[Pair.AtomIndex].Equals(FTransform(Native[Pair.AtomIndex]), UE_KINDA_SMALL_NUMBER))
				{
					AddError(FString::Printf(TEXT("Codec mismatch at time %f bone %d"), Time, Pair.AtomIndex));
					return false;
				}
			}
		}
		TestTrue(TEXT("Compressed bytes unchanged"), BeforeBytes.Num() == Data.CompressedByteStream.Num() &&
			FMemory::Memcmp(BeforeBytes.GetData(), Data.CompressedByteStream.GetData(), BeforeBytes.Num()) == 0);
	}
	TestTrue(TEXT("Derived data key unchanged"), BeforeKey == Sequence->GetDerivedDataKeyHash(Platform));
	return true;
}
#endif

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

#if WITH_EDITOR
	FMemMark Mark(FMemStack::Get());
	USkeleton* Skeleton = NewObject<USkeleton>();
	{
		FReferenceSkeletonModifier Modifier(Skeleton);
		Modifier.Add(FMeshBoneInfo(TEXT("root"), TEXT("root"), INDEX_NONE), FTransform::Identity);
	}
	const FBoneIndexType Bones[] = { 0 };
	FBoneContainer RequiredBones(Bones, UE::Anim::FCurveFilterSettings(), *Skeleton);
	FPoseContext Output(RequiredBones), Other(RequiredBones);
	FAnimationPoseData OutputData(Output), OtherData(Other);
	const FCompactPoseBoneIndex Root(0);
	FCompactPose Sources[3];
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Sources[Index].SetBoneContainer(&RequiredBones);
		Sources[Index][Root] = FTransform(FQuat(FVector::UpVector, Index * 0.4), FVector(Index * 4.0, 0, 0));
	}
	const float Weights[] = { 0.25f, 0.25f, 0.5f };
	const int32 Indices[] = { 2, 1, 0 };
	auto CheckOutput = [&](double ExpectedX)
	{
		TestTrue(TEXT("Normalized compact output"), Output.Pose[Root].GetRotation().IsNormalized());
		TestEqual(TEXT("Weighted translation"), Output.Pose[Root].GetTranslation().X, ExpectedX);
		TestTrue(TEXT("Legacy and native outputs agree"), Output.NativePose.IsValid() &&
			FTransform3f(Output.Pose[Root]).Equals(Output.NativePose.GetTransforms()[0]));
	};
	const TConstArrayView<const UE::Anim::FStackAttributeContainer*> NoAttributes;
	FAnimationRuntime::BlendPosesTogether(Sources, {}, NoAttributes, Weights, OutputData);
	CheckOutput(5.0);
	const auto* Scratch = Output.NativeBlendScratch.GetTransforms().GetData();
	TestNotNull(TEXT("Blend uses context scratch"), Scratch);
	FAnimationRuntime::BlendPosesTogether(Sources, {}, NoAttributes, Weights, Indices, OutputData);
	CheckOutput(3.0);
	TestTrue(TEXT("Indexed blend reuses scratch"), Scratch == Output.NativeBlendScratch.GetTransforms().GetData());
	FAnimationRuntime::BlendPosesTogether(Sources, {}, NoAttributes, Weights, OtherData);
	TestTrue(TEXT("Independent context storage"), Scratch != Other.NativeBlendScratch.GetTransforms().GetData());
	FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputData, OtherData, 0.5f);
	CheckOutput(4.0);
	TestTrue(TEXT("Two-way blend reuses scratch"), Scratch == Output.NativeBlendScratch.GetTransforms().GetData());
	FPoseContext Third(RequiredBones);
	Third.ResetToRefPose();
	FAnimationPoseData ThirdData(Third);
	FAnimationRuntime::BlendTwoPosesTogether(OtherData, ThirdData, 0.5f, OutputData);
	CheckOutput(2.5);

	USkeleton* ConversionSkeleton = NewObject<USkeleton>();
	{
		FReferenceSkeletonModifier Modifier(ConversionSkeleton);
		Modifier.Add(FMeshBoneInfo(TEXT("root"), TEXT("root"), INDEX_NONE), FTransform::Identity);
		Modifier.Add(FMeshBoneInfo(TEXT("child"), TEXT("child"), 0), FTransform(FQuat::Identity, FVector(10.0, 0.0, 0.0)));
		Modifier.Add(FMeshBoneInfo(TEXT("grandchild"), TEXT("grandchild"), 1), FTransform(FQuat::Identity, FVector(20.0, 0.0, 0.0)));
	}
	const FBoneIndexType ConversionBones[] = { 0, 1, 2 };
	FBoneContainer ConversionRequiredBones(ConversionBones, UE::Anim::FCurveFilterSettings(), *ConversionSkeleton);
	FNativeFP32Pose LocalPose(3);
	LocalPose.ResetToRefPose(ConversionRequiredBones);

	FCSPose<FCompactPose> ConversionPose;
	ConversionPose.InitPose(&ConversionRequiredBones);
	LocalPose.ConvertToComponentSpace(ConversionRequiredBones);
	TestTrue(TEXT("Repeated component conversion produces child translation"), LocalPose.GetTransforms()[1].GetTranslation().X == 10.0f);
	TestTrue(TEXT("Repeated component conversion produces grandchild translation"), LocalPose.GetTransforms()[2].GetTranslation().X == 30.0f);

	LocalPose.ConvertToLocalSpace(ConversionRequiredBones);
	TestTrue(TEXT("Repeated local conversion restores child translation"), LocalPose.GetTransforms()[1].GetTranslation().X == 10.0f);
	TestTrue(TEXT("Repeated local conversion restores grandchild translation"), LocalPose.GetTransforms()[2].GetTranslation().X == 20.0f);

	for (int32 Repeat = 0; Repeat < 20; ++Repeat)
	{
		LocalPose.ConvertToComponentSpace(ConversionRequiredBones);
		LocalPose.ConvertToLocalSpace(ConversionRequiredBones);
	}
	TestTrue(TEXT("Repeated native local/component round trips remain valid"), LocalPose.IsValid());
	TestTrue(TEXT("Repeated round trip restores child pose"), LocalPose.GetTransforms()[1].GetTranslation().X == 10.0f);
	TestTrue(TEXT("Repeated round trip restores grandchild pose"), LocalPose.GetTransforms()[2].GetTranslation().X == 20.0f);

	FCompactPose LegacyPose;
	LegacyPose.SetBoneContainer(&ConversionRequiredBones);
	LocalPose.CopyToCompactPose(LegacyPose);
	TestTrue(TEXT("Native output is usable by a subsequent legacy graph pose"), LegacyPose[FCompactPoseBoneIndex(1)].GetTranslation().X == 10.0);
	TestTrue(TEXT("Legacy graph receives exact grandchild local pose"), LegacyPose[FCompactPoseBoneIndex(2)].GetTranslation().X == 20.0);

	LocalPose.ConvertToComponentSpace(ConversionRequiredBones);
	LocalPose.CopyToComponentSpacePose(ConversionPose);
	TestTrue(TEXT("Local-to-component handoff marks root component"), ConversionPose.GetComponentSpaceFlags()[FCompactPoseBoneIndex(0)] == 1);
	TestTrue(TEXT("Local-to-component handoff marks children component"), ConversionPose.GetComponentSpaceFlags()[FCompactPoseBoneIndex(2)] == 1);
	const FCompactPoseBoneIndex Tip(2);
	TestEqual(TEXT("Legacy read does not reapply parent"), ConversionPose.GetComponentSpaceTransform(Tip).GetTranslation().X, 30.0);
	ConversionPose.SetComponentSpaceTransform(Tip, FTransform(FVector(35.0, 0.0, 0.0)));
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(ConversionPose), LegacyPose);
	LocalPose.CopyFromCompactPose(LegacyPose);
	TestEqual(TEXT("Legacy edit reaches local native pose"), LocalPose.GetTransforms()[2].GetTranslation().X, 25.0f);

	USkeletalMesh* Mesh = NewObject<USkeletalMesh>();
	Mesh->SetSkeleton(ConversionSkeleton);
	Mesh->SetRefSkeleton(ConversionSkeleton->GetReferenceSkeleton());
	const TArray<FTransform>& LocalBones = Mesh->GetRefSkeleton().GetRefBonePose();
	const FTransform Sentinel(FVector(-123.0, 0.0, 0.0));
	for (const TArray<FBoneIndexType>& Required : { TArray<FBoneIndexType>{0, 1, 2}, TArray<FBoneIndexType>{0, 1}, TArray<FBoneIndexType>{} })
	{
		TArray<FTransform> LegacyOutput;
		LegacyOutput.Init(Sentinel, 3);
		TArray<FTransform3f> NativeInput, NativeOutput;
		NativeInput.SetNumUninitialized(3);
		NativeInput[0] = FTransform3f(LocalBones[0]);
		for (FBoneIndexType Index : Required)
		{
			NativeInput[Index] = FTransform3f(LocalBones[Index]);
		}
		NativeOutput.Init(FTransform3f(Sentinel), 3);
		Mesh->FillComponentSpaceTransforms(LocalBones, Required, LegacyOutput);
		Mesh->FillComponentSpaceTransforms(NativeInput, Required, NativeOutput);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			TestTrue(TEXT("Native fill matches legacy including untouched bones"), FTransform(NativeOutput[Index]).Equals(LegacyOutput[Index]));
		}
	}
#endif

	TArray<FTransform3f> LayoutPose;
	LayoutPose.SetNum(2);
	BoneTrackArray RotationPairs;
	BoneTrackArray TranslationPairs;
	BoneTrackArray ScalePairs;
	const UE::Anim::FAnimPoseDecompressionData NativeData(
		RotationPairs, TranslationPairs, ScalePairs, MakeArrayView(LayoutPose));
	TestEqual(TEXT("Native decompression data preserves the AnimBP3f format"), NativeData.GetPoseFormat(), EAnimationPoseFormatType::AnimBP3f);
	TestEqual(TEXT("Native decompression data preserves the typed atom count"), NativeData.GetNumBones(), uint32(2));
	TestTrue(TEXT("Native decompression data carries a non-null typed buffer"), NativeData.GetPoseBufferData() != nullptr);

	TArray<FTransform> CompactTransforms;
	CompactTransforms.SetNum(4);
	CompactTransforms[0].SetTranslation(FVector(1.0000000000001, 2.0000000000002, 3.0000000000003));
	CompactTransforms[1].SetTranslation(FVector(40.2500000001, 50.25, 60.25));
	CompactTransforms[1].SetScale3D(FVector(1.125, 1.25, 1.375));
	CompactTransforms[3] = CompactTransforms[1];
	CompactTransforms[3].SetScale3D(FVector(1.0000000001, 1.0, 1.0));
	const TArray<FTransform> BeforeDecode = CompactTransforms;

	FNativeFP32Pose PartialNativePose;
	TArrayView<FTransform> CompactTransformView = MakeArrayView(CompactTransforms);
	BoneTrackArray PartialRotationScalePairs;
	PartialRotationScalePairs.Add(BoneTrackPair{ 2, 2 });
	PartialRotationScalePairs.Add(BoneTrackPair{ 3, 3 });
	BoneTrackArray PartialTranslationPairs;
	PartialTranslationPairs.Add(BoneTrackPair{ 2, 2 });

	UE::Anim::Private::PrefillSequenceNativeMappedChannels(
		PartialNativePose,
		CompactTransformView,
		PartialRotationScalePairs,
		PartialTranslationPairs);

	TArray<FTransform3f>& PartialNativeTransforms = PartialNativePose.GetMutableTransforms();
	PartialNativeTransforms[2].SetTranslation(FVector3f(0.000001f, 0.f, 0.f));
	PartialNativeTransforms[2].SetScale3D(FVector3f(1.000001f, 1.f, 1.f));

	UE::Anim::Private::MergeSequenceNativeMappedChannels(
		PartialNativePose,
		CompactTransformView,
		PartialRotationScalePairs,
		PartialTranslationPairs);

	TestTrue(TEXT("Separately decoded root is exact"), CompactTransforms[0].Equals(BeforeDecode[0], 0.0));
	TestTrue(TEXT("Unmapped authored bone is exact"), CompactTransforms[1].Equals(BeforeDecode[1], 0.0));
	TestTrue(TEXT("Skeleton translation and absent scale are exact"), CompactTransforms[3].Equals(BeforeDecode[3], 0.0));
	TestTrue(TEXT("Small decoded translation survives"), CompactTransforms[2].GetTranslation() == FVector(0.000001f, 0.f, 0.f));
	TestTrue(TEXT("Small decoded scale survives"), CompactTransforms[2].GetScale3D() == FVector(1.000001f, 1.f, 1.f));

	int32 NativeCalls = 0;
	int32 StockCalls = 0;
	UE::Anim::ENativePoseDecompressionResult SuccessResult =
		UE::Anim::Private::DispatchSequenceDecompression(
			true,
			[&]() { ++NativeCalls; return UE::Anim::ENativePoseDecompressionResult::Succeeded; },
			[&]() { ++StockCalls; });
	TestTrue(TEXT("Supported native dispatch succeeds"), SuccessResult == UE::Anim::ENativePoseDecompressionResult::Succeeded);
	TestEqual(TEXT("Supported native dispatch invokes native once"), NativeCalls, 1);
	TestEqual(TEXT("Supported native dispatch invokes no stock fallback"), StockCalls, 0);

	NativeCalls = 0;
	StockCalls = 0;
	UE::Anim::ENativePoseDecompressionResult UnsupportedResult =
		UE::Anim::Private::DispatchSequenceDecompression(
			true,
			[&]() { ++NativeCalls; return UE::Anim::ENativePoseDecompressionResult::Unsupported; },
			[&]() { ++StockCalls; });
	TestTrue(TEXT("Unsupported native dispatch falls back"), UnsupportedResult == UE::Anim::ENativePoseDecompressionResult::Unsupported);
	TestEqual(TEXT("Unsupported native dispatch invokes native once"), NativeCalls, 1);
	TestEqual(TEXT("Unsupported native dispatch invokes stock once"), StockCalls, 1);

	NativeCalls = 0;
	StockCalls = 0;
	UE::Anim::ENativePoseDecompressionResult StockOnlyResult =
		UE::Anim::Private::DispatchSequenceDecompression(
			false,
			[&]() { ++NativeCalls; return UE::Anim::ENativePoseDecompressionResult::Succeeded; },
			[&]() { ++StockCalls; });
	TestTrue(TEXT("Stock-only dispatch reports unsupported native"), StockOnlyResult == UE::Anim::ENativePoseDecompressionResult::Unsupported);
	TestEqual(TEXT("Stock-only dispatch invokes no native decoder"), NativeCalls, 0);
	TestEqual(TEXT("Stock-only dispatch invokes stock once"), StockCalls, 1);

	NativeCalls = 0;
	StockCalls = 0;
	UE::Anim::ENativePoseDecompressionResult InvalidResult =
		UE::Anim::Private::DispatchSequenceDecompression(
			true,
			[&]() { ++NativeCalls; return UE::Anim::ENativePoseDecompressionResult::Invalid; },
			[&]() { ++StockCalls; });
	TestTrue(TEXT("Invalid native mapping is invalid"), InvalidResult == UE::Anim::ENativePoseDecompressionResult::Invalid);
	TestEqual(TEXT("Invalid native mapping invokes native once"), NativeCalls, 1);
	TestEqual(TEXT("Invalid native mapping never retries stock"), StockCalls, 0);

	return true;
}

#endif
