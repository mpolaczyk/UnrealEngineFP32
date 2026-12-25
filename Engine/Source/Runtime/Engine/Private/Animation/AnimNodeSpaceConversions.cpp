// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "Animation/AnimNodeSpaceConversions.h"
#include "Animation/AnimStats.h"
#include "Misc/FP32Config.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimNodeSpaceConversions)

/////////////////////////////////////////////////////
// FAnimNode_ConvertComponentToLocalSpace

FAnimNode_ConvertComponentToLocalSpace::FAnimNode_ConvertComponentToLocalSpace()
{
}

void FAnimNode_ConvertComponentToLocalSpace::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	ComponentPose.Initialize(Context);
}

void FAnimNode_ConvertComponentToLocalSpace::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) 
{
	ComponentPose.CacheBones(Context);
}

void FAnimNode_ConvertComponentToLocalSpace::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	ComponentPose.Update(Context);
}

void FAnimNode_ConvertComponentToLocalSpace::Evaluate_AnyThread(FPoseContext & Output)
{
	ANIM_MT_SCOPE_CYCLE_COUNTER_VERBOSE(ConvertComponentToLocalSpace, !IsInGameThread());

	// Evaluate the child and convert
	FComponentSpacePoseContext InputCSPose(Output.AnimInstanceProxy);

	// We need to preserve the node ID chain as we use the proxy-based constructor above
	InputCSPose.SetNodeIds(Output);

	ComponentPose.EvaluateComponentSpace(InputCSPose);

	checkSlow( InputCSPose.Pose.GetPose().IsValid() );
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(InputCSPose.Pose), Output.Pose);
	Output.Curve = MoveTemp(InputCSPose.Curve);
	Output.CustomAttributes = MoveTemp(InputCSPose.CustomAttributes);
#if UE_FP32_ANIMATION
	const int32 NumLocalBones = Output.Pose.GetNumBones();
	if (InputCSPose.NativePose.IsValid() && InputCSPose.NativePose.Num() == NumLocalBones)
	{
		Output.NativePose = MoveTemp(InputCSPose.NativePose);
		Output.NativePose.ConvertToLocalSpace(Output.Pose.GetBoneContainer());
		Output.NativePose.CopyToCompactPose(Output.Pose);
	}
	else
	{
		Output.NativePose.CopyFromCompactPose(Output.Pose);
	}
#endif
}

void FAnimNode_ConvertComponentToLocalSpace::GatherDebugData(FNodeDebugData& DebugData)
{
	FString DebugLine = DebugData.GetNodeName(this);
	DebugData.AddDebugItem(DebugLine);
	ComponentPose.GatherDebugData(DebugData);
}

/////////////////////////////////////////////////////
// FAnimNode_ConvertLocalToComponentSpace

FAnimNode_ConvertLocalToComponentSpace::FAnimNode_ConvertLocalToComponentSpace()
{
}

void FAnimNode_ConvertLocalToComponentSpace::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	LocalPose.Initialize(Context);
}

void FAnimNode_ConvertLocalToComponentSpace::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) 
{
	LocalPose.CacheBones(Context);
}

void FAnimNode_ConvertLocalToComponentSpace::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	LocalPose.Update(Context);
}

void FAnimNode_ConvertLocalToComponentSpace::GatherDebugData(FNodeDebugData& DebugData)
{
	FString DebugLine = DebugData.GetNodeName(this);
	DebugData.AddDebugItem(DebugLine);
	LocalPose.GatherDebugData(DebugData);
}

void FAnimNode_ConvertLocalToComponentSpace::EvaluateComponentSpace_AnyThread(FComponentSpacePoseContext & OutputCSPose)
{
	ANIM_MT_SCOPE_CYCLE_COUNTER_VERBOSE(ConvertLocalToComponentSpace, !IsInGameThread());

	// Evaluate the child and convert
	FPoseContext InputPose(OutputCSPose.AnimInstanceProxy);

	// We need to preserve the node ID chain as we use the proxy-based constructor above
	InputPose.SetNodeIds(OutputCSPose);

	LocalPose.Evaluate(InputPose);

	OutputCSPose.Pose.InitPose(MoveTemp(InputPose.Pose));
	OutputCSPose.Curve = MoveTemp(InputPose.Curve);
	OutputCSPose.CustomAttributes = MoveTemp(InputPose.CustomAttributes);
#if UE_FP32_ANIMATION
	const int32 NumComponentBones = OutputCSPose.Pose.GetPose().GetNumBones();
	if (InputPose.NativePose.IsValid() && InputPose.NativePose.Num() == NumComponentBones)
	{
		OutputCSPose.NativePose = MoveTemp(InputPose.NativePose);
	}
	else
	{
		OutputCSPose.NativePose.CopyFromCompactPose(OutputCSPose.Pose.GetPose());
	}
	OutputCSPose.NativePose.ConvertToComponentSpace(OutputCSPose.Pose.GetPose().GetBoneContainer());
	OutputCSPose.NativePose.CopyToCompactPose(const_cast<FCompactPose&>(OutputCSPose.Pose.GetPose()));
#endif
}

