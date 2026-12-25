// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Animation/NativeFP32Pose.h"
#include "AnimEncoding.h"
#include "BonePose.h"
#include "Misc/FP32Config.h"

#if UE_FP32_ANIMATION

namespace UE::Anim::Private
{

inline void PrefillSequenceNativeMappedChannels(
	FNativeFP32Pose& NativePose,
	TArrayView<FTransform> CompactTransforms,
	const BoneTrackArray& RotationScalePairs,
	const BoneTrackArray& TranslationPairs)
{
	TArray<FTransform3f>& NativeTransforms = NativePose.GetMutableTransforms();
	NativeTransforms.SetNum(CompactTransforms.Num());

	for (const BoneTrackPair& Pair : RotationScalePairs)
	{
		const int32 AtomIndex = Pair.AtomIndex;
		if (!NativeTransforms.IsValidIndex(AtomIndex) || !CompactTransforms.IsValidIndex(AtomIndex))
		{
			continue;
		}

		const FTransform& CompactTransform = CompactTransforms[AtomIndex];
		FTransform3f& NativeTransform = NativeTransforms[AtomIndex];
		NativeTransform.SetRotation(FQuat4f(CompactTransform.GetRotation()));
		NativeTransform.SetScale3D(FVector3f(CompactTransform.GetScale3D()));
	}

	for (const BoneTrackPair& Pair : TranslationPairs)
	{
		const int32 AtomIndex = Pair.AtomIndex;
		if (!NativeTransforms.IsValidIndex(AtomIndex) || !CompactTransforms.IsValidIndex(AtomIndex))
		{
			continue;
		}

		NativeTransforms[AtomIndex].SetTranslation(FVector3f(CompactTransforms[AtomIndex].GetTranslation()));
	}

	NativePose.MarkInitialized();
}

inline void MergeSequenceNativeMappedChannels(
	FNativeFP32Pose& NativePose,
	TArrayView<FTransform> CompactTransforms,
	const BoneTrackArray& RotationScalePairs,
	const BoneTrackArray& TranslationPairs)
{
	if (!ensure(NativePose.IsValid()) ||
		!ensureMsgf(CompactTransforms.Num() == NativePose.Num(),
			TEXT("Native and compact sequence pose sizes must match: native=%d compact=%d"),
			NativePose.Num(),
			CompactTransforms.Num()))
	{
		return;
	}

	const TConstArrayView<FTransform3f> NativeTransforms = NativePose.GetTransforms();

	for (const BoneTrackPair& Pair : RotationScalePairs)
	{
		const int32 AtomIndex = Pair.AtomIndex;
		if (!NativeTransforms.IsValidIndex(AtomIndex) || !CompactTransforms.IsValidIndex(AtomIndex))
		{
			continue;
		}

		FTransform& CompactTransform = CompactTransforms[AtomIndex];
		const FTransform3f& NativeTransform = NativeTransforms[AtomIndex];
		CompactTransform.SetRotation(FQuat(NativeTransform.GetRotation()));

		const FVector3f NativeScale = NativeTransform.GetScale3D();
		// A clip without scale leaves the prefilled channel untouched.
		if (NativeScale != FVector3f(CompactTransform.GetScale3D()))
		{
			CompactTransform.SetScale3D(FVector(NativeScale));
		}
	}

	for (const BoneTrackPair& Pair : TranslationPairs)
	{
		const int32 AtomIndex = Pair.AtomIndex;
		if (!NativeTransforms.IsValidIndex(AtomIndex) || !CompactTransforms.IsValidIndex(AtomIndex))
		{
			continue;
		}

		const FVector3f NativeTranslation = NativeTransforms[AtomIndex].GetTranslation();
		CompactTransforms[AtomIndex].SetTranslation(FVector(NativeTranslation));
	}
}

template<typename NativeFunction, typename StockFunction>
ENativePoseDecompressionResult DispatchSequenceDecompression(
	bool bSupportsNative,
	NativeFunction&& Native,
	StockFunction&& Stock)
{
	if (!bSupportsNative)
	{
		Stock();
		return ENativePoseDecompressionResult::Unsupported;
	}

	const ENativePoseDecompressionResult NativeResult = Native();
	if (NativeResult == ENativePoseDecompressionResult::Unsupported)
	{
		Stock();
	}
	return NativeResult;
}

} // namespace UE::Anim::Private

#endif
