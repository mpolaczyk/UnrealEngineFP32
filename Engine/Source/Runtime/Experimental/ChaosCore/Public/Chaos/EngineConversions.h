// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.
#pragma once

#include "Chaos/Transform.h"

namespace Chaos::EngineConversions
{
	template<typename TEngineVector = FVector3d, typename TChaosVector>
	inline TEngineVector ToEngineVector(const TChaosVector& Vector)
	{
		return TEngineVector(Vector.X, Vector.Y, Vector.Z);
	}

	template<typename TChaosVector = FVec3, typename TEngineVector>
	inline TChaosVector ToChaosVector(const TEngineVector& Vector)
	{
		using FElement = typename TChaosVector::FElement;
		return TChaosVector(
			static_cast<FElement>(Vector.X),
			static_cast<FElement>(Vector.Y),
			static_cast<FElement>(Vector.Z));
	}

	template<typename TEngineRotation = FQuat4d, typename TChaosRotation>
	inline TEngineRotation ToEngineRotation(const TChaosRotation& Rotation)
	{
		return TEngineRotation(Rotation.X, Rotation.Y, Rotation.Z, Rotation.W);
	}

	template<typename TChaosRotation = FRotation3, typename TEngineRotation>
	inline TChaosRotation ToChaosRotation(const TEngineRotation& Rotation)
	{
		return TChaosRotation(Rotation);
	}

	inline FTransform3d ToEngineTransform(const FRigidTransform3& Transform)
	{
		return FTransform3d(
			ToEngineRotation(Transform.GetRotation()),
			ToEngineVector(Transform.GetTranslation()),
			ToEngineVector(Transform.GetScale3D()));
	}

	inline FRigidTransform3 ToChaosRigidTransform(const FTransform3d& Transform)
	{
		return FRigidTransform3(
			ToChaosVector(Transform.GetTranslation()),
			ToChaosRotation(Transform.GetRotation()));
	}
}
