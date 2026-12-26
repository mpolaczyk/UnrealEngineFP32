// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.
#include "ChaosBreakingEventFilter.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ChaosBreakingEventFilter)

void FChaosBreakingEventFilter::FilterEvents(const FTransform& ChaosComponentTransform, const Chaos::FBreakingDataArray& RawBreakingDataArray)
{
	FilteredDataArray.Reset();

	check(BreakingEventRequestSettings);

	// Handle filtering and sorting of breaking events
	{
		float MaxDistSquared = BreakingEventRequestSettings->MaxDistance * BreakingEventRequestSettings->MaxDistance;

		// First build the output array by filtering the raw array
		for (const Chaos::FBreakingData& BreakingData : RawBreakingDataArray)
		{
			if (BreakingEventRequestSettings->MinSpeed > 0.0f && BreakingData.Velocity.Size() < BreakingEventRequestSettings->MinSpeed)
			{
				continue;
			}

			if (BreakingEventRequestSettings->MinMass > 0.0f && BreakingData.Mass < BreakingEventRequestSettings->MinMass)
			{
				continue;
			}

			if (BreakingEventRequestSettings->MaxDistance > 0.0f)
			{
				const FVector3d BreakingLocation(BreakingData.Location.X, BreakingData.Location.Y, BreakingData.Location.Z);
				const FVector3d ComponentLocation(ChaosComponentTransform.GetLocation().X, ChaosComponentTransform.GetLocation().Y, ChaosComponentTransform.GetLocation().Z);
				float DistSquared = FVector3d::DistSquared(BreakingLocation, ComponentLocation);
				if (DistSquared > MaxDistSquared)
				{
					continue;
				}
			}

			FChaosBreakingEventData NewData;
			NewData.Location = FVector(BreakingData.Location.X, BreakingData.Location.Y, BreakingData.Location.Z);
			NewData.Velocity = FVector(BreakingData.Velocity.X, BreakingData.Velocity.Y, BreakingData.Velocity.Z);
			NewData.Mass = BreakingData.Mass;

			FilteredDataArray.Add(NewData);

			// Check max results settings and early exit if we've reached that threshold
			if (BreakingEventRequestSettings->MaxNumberOfResults > 0 && FilteredDataArray.Num() == BreakingEventRequestSettings->MaxNumberOfResults)
			{
				break;
			}
		}

		SortEvents(FilteredDataArray, BreakingEventRequestSettings->SortMethod, ChaosComponentTransform);
	}
}

void FChaosBreakingEventFilter::SortEvents(TArray<FChaosBreakingEventData>& InOutBreakingEvents, EChaosBreakingSortMethod SortMethod, const FTransform& InTransform)
{
	struct FSortBreakingByMassMaxToMin
	{
		FORCEINLINE bool operator()(const FChaosBreakingEventData& Lhs, const FChaosBreakingEventData& Rhs) const
		{
			return Lhs.Mass > Rhs.Mass;
		}
	};

	struct FSortBreakingBySpeedMaxToMin
	{
		FORCEINLINE bool operator()(const FChaosBreakingEventData& Lhs, const FChaosBreakingEventData& Rhs) const
		{
			return Lhs.Velocity.Size() > Rhs.Velocity.Size();
		}
	};

	struct FSortBreakingByNearestFirst
	{
		FSortBreakingByNearestFirst(const FVector& InListenerLocation)
			: ListenerLocation(InListenerLocation)
		{}


		FORCEINLINE bool operator()(const FChaosBreakingEventData& Lhs, const FChaosBreakingEventData& Rhs) const
		{
			float DistSquaredLhs = FVector::DistSquared(Lhs.Location, ListenerLocation);
			float DistSquaredRhs = FVector::DistSquared(Rhs.Location, ListenerLocation);

			return DistSquaredLhs < DistSquaredRhs;
		}

		FVector ListenerLocation;
	};

	// Apply the sort
	switch (SortMethod)
	{
	case EChaosBreakingSortMethod::SortNone:
		break;

	case EChaosBreakingSortMethod::SortByHighestMass:
		InOutBreakingEvents.Sort(FSortBreakingByMassMaxToMin());
		break;

	case EChaosBreakingSortMethod::SortByHighestSpeed:
		InOutBreakingEvents.Sort(FSortBreakingBySpeedMaxToMin());
		break;

	case EChaosBreakingSortMethod::SortByNearestFirst:
		InOutBreakingEvents.Sort(FSortBreakingByNearestFirst(InTransform.GetLocation()));
		break;
	}
}

