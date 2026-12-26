// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.
#include "ChaosCollisionEventFilter.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ChaosCollisionEventFilter)

void FChaosCollisionEventFilter::FilterEvents(const FTransform& ChaosComponentTransform, const Chaos::FCollisionDataArray& RawCollisionDataArray)
{
	FilteredDataArray.Reset();

	check(CollisionEventRequestSettings);

	// Handle filtering and sorting of collision events
	{
		const float MaxDistSquared = FMath::Square(CollisionEventRequestSettings->MaxDistance);
		const float MinSpeedSquared = FMath::Square(CollisionEventRequestSettings->MinSpeed);
		const float MinImpulseSquared = FMath::Square(CollisionEventRequestSettings->MinImpulse);

		// First build the output array by filtering the raw array
		for (const Chaos::FCollidingData& CollisionData : RawCollisionDataArray)
		{
			if (CollisionEventRequestSettings->MinMass > 0.0f)
			{
				const float MinMass = FMath::Min(CollisionData.Mass1, CollisionData.Mass2);
				if (MinMass < CollisionEventRequestSettings->MinMass)
				{
					continue;
				}
			}

			if (CollisionEventRequestSettings->MinSpeed > 0.0f)
			{
				const float MinSpeedSq = FMath::Min(CollisionData.Velocity1.SizeSquared(), CollisionData.Velocity2.SizeSquared());
				if (MinSpeedSq < MinSpeedSquared)
				{
					continue;
				}
			}

			if (CollisionEventRequestSettings->MinImpulse > 0.0f)
			{
				if (CollisionData.AccumulatedImpulse.SizeSquared() < MinImpulseSquared)
				{
					continue;
				}
			}

			if (CollisionEventRequestSettings->MaxDistance > 0.0f)
			{
				const FVector3d CollisionLocation(CollisionData.Location.X, CollisionData.Location.Y, CollisionData.Location.Z);
				const FVector3d ComponentLocation(ChaosComponentTransform.GetLocation().X, ChaosComponentTransform.GetLocation().Y, ChaosComponentTransform.GetLocation().Z);
				const float DistSquared = FVector3d::DistSquared(CollisionLocation, ComponentLocation);
				if (DistSquared > MaxDistSquared)
				{
					continue;
				}
			}

			FChaosCollisionEventData NewData;
			NewData.Location = FVector(CollisionData.Location.X, CollisionData.Location.Y, CollisionData.Location.Z);
			NewData.Normal = FVector(CollisionData.Normal.X, CollisionData.Normal.Y, CollisionData.Normal.Z);
			NewData.Velocity1 = FVector(CollisionData.Velocity1.X, CollisionData.Velocity1.Y, CollisionData.Velocity1.Z);
			NewData.Velocity2 = FVector(CollisionData.Velocity2.X, CollisionData.Velocity2.Y, CollisionData.Velocity2.Z);
			NewData.Mass1 = CollisionData.Mass1;
			NewData.Mass2 = CollisionData.Mass2;
			NewData.Impulse = FVector(CollisionData.AccumulatedImpulse.X, CollisionData.AccumulatedImpulse.Y, CollisionData.AccumulatedImpulse.Z);

			FilteredDataArray.Add(NewData);

			// Check max results settings and early exit if we've reached that threshold
			if (CollisionEventRequestSettings->MaxNumberResults > 0 && FilteredDataArray.Num() == CollisionEventRequestSettings->MaxNumberResults)
			{
				break;
			}
		}

		SortEvents(FilteredDataArray, CollisionEventRequestSettings->SortMethod, ChaosComponentTransform);
	}
}

void FChaosCollisionEventFilter::SortEvents(TArray<FChaosCollisionEventData>& InOutCollisionEvents, EChaosCollisionSortMethod SortMethod, const FTransform& InTransform)
{
	struct FSortCollisionByMassMaxToMin
	{
		FORCEINLINE bool operator()(const FChaosCollisionEventData& Lhs, const FChaosCollisionEventData& Rhs) const
		{
			return FMath::Max(Lhs.Mass1, Lhs.Mass2) > FMath::Max(Rhs.Mass1, Rhs.Mass2);
		}
	};

	struct FSortCollisionBySpeedMaxToMin
	{
		FORCEINLINE bool operator()(const FChaosCollisionEventData& Lhs, const FChaosCollisionEventData& Rhs) const
		{
			return FMath::Max(Lhs.Velocity1.Size(), Lhs.Velocity2.Size()) > FMath::Max(Rhs.Velocity1.Size(), Rhs.Velocity2.Size());
		}
	};

	struct FSortCollisionByHighestImpulse
	{
		FORCEINLINE bool operator()(const FChaosCollisionEventData& Lhs, const FChaosCollisionEventData& Rhs) const
		{
			return Lhs.Impulse.Size() > Rhs.Impulse.Size();
		}
	};

	struct FSortCollisionByNearestFirst
	{
		FSortCollisionByNearestFirst(const FVector& InListenerLocation)
			: ListenerLocation(InListenerLocation)
		{}

		FORCEINLINE bool operator()(const FChaosCollisionEventData& Lhs, const FChaosCollisionEventData& Rhs) const
		{
			float DistSquaredLhs = FVector::DistSquared(Lhs.Location, ListenerLocation);
			float DistSquaredRhs = FVector::DistSquared(Rhs.Location, ListenerLocation);

			return DistSquaredLhs < DistSquaredRhs;
		}

		FVector ListenerLocation;
	};

	switch (SortMethod)
	{
	case EChaosCollisionSortMethod::SortNone:
		break;

	case EChaosCollisionSortMethod::SortByHighestMass:
		InOutCollisionEvents.Sort(FSortCollisionByMassMaxToMin());
		break;

	case EChaosCollisionSortMethod::SortByHighestSpeed:
		InOutCollisionEvents.Sort(FSortCollisionBySpeedMaxToMin());
		break;

	case EChaosCollisionSortMethod::SortByHighestImpulse:
		InOutCollisionEvents.Sort(FSortCollisionByHighestImpulse());
		break;

	case EChaosCollisionSortMethod::SortByNearestFirst:
		InOutCollisionEvents.Sort(FSortCollisionByNearestFirst(InTransform.GetLocation()));
		break;
	}
}

