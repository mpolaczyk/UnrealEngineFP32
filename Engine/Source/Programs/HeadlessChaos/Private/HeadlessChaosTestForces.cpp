// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "HeadlessChaosTestForces.h"

#include "HeadlessChaos.h"
#include "HeadlessChaosTestUtility.h"
#include "Modules/ModuleManager.h"
#include "Chaos/PBDRigidsEvolution.h"
#include "Chaos/PBDRigidParticles.h"
#include "Chaos/PBDRigidsEvolutionGBF.h"
#include "Chaos/Sphere.h"
#include "Chaos/Utilities.h"

namespace ChaosTest
{
	template<typename T>
	TVector<T, 3> IntegrateBoundaryVelocity(const TVector<T, 3>& V, const TVector<T, 3>& Acceleration,
		const TVector<T, 3>& Impulse, T LinearMultiplier, T Dt)
	{
		return (V + Acceleration * Dt + Impulse) * LinearMultiplier;
	}

	template<typename T>
	TVector<T, 3> RadialBoundaryDirection(const TVector<T, 3>& WorldCOM, const TVector<T, 3>& Origin)
	{
		TVector<T, 3> Direction = WorldCOM - Origin;
		const T Distance = static_cast<T>(Direction.Size());
		if (Distance < static_cast<T>(1e-4))
		{
			return TVector<T, 3>(static_cast<T>(1), static_cast<T>(0), static_cast<T>(0));
		}
		return Direction.GetSafeNormal();
	}

	template<typename TEvolution>
	void Gravity()
	{
		FParticleUniqueIndicesMultithreaded UniqueIndices;
		FPBDRigidsSOAs Particles(UniqueIndices);
		THandleArray<FChaosPhysicsMaterial> PhysicalMaterials;
		TEvolution Evolution(Particles, PhysicalMaterials);
		
		TArray<FPBDRigidParticleHandle*> Dynamics = Evolution.CreateDynamicParticles(1);
		Evolution.EnableParticle(Dynamics[0]);
		Evolution.AdvanceOneTimeStep(0.1);
		EXPECT_LT(Dynamics[0]->GetX()[2], 0);
	}
	
	GTEST_TEST(AllEvolutions,Forces)
	{
		ChaosTest::Gravity<FPBDRigidsEvolutionGBF>();
		SUCCEED();
	}

	GTEST_TEST(AllEvolutions, BoundaryFloatDoubleForceImpulseIntegration)
	{
		using FDoubleVec = TVector<FRealDouble, 3>;
		using FFloatVec = TVector<FRealSingle, 3>;

		const FDoubleVec DoubleForce(static_cast<FRealDouble>(2), static_cast<FRealDouble>(0), static_cast<FRealDouble>(0));
		const FDoubleVec DoubleImpulse(static_cast<FRealDouble>(1), static_cast<FRealDouble>(0), static_cast<FRealDouble>(0));
		FDoubleVec DoubleV = IntegrateBoundaryVelocity(
			FDoubleVec(static_cast<FRealDouble>(0), static_cast<FRealDouble>(0), static_cast<FRealDouble>(0)),
			DoubleForce, DoubleImpulse, static_cast<FRealDouble>(1), static_cast<FRealDouble>(0.5));
		const FDoubleVec DoubleP = FDoubleVec(static_cast<FRealDouble>(0), static_cast<FRealDouble>(0), static_cast<FRealDouble>(0))
			+ DoubleV * static_cast<FRealDouble>(0.5);
		EXPECT_DOUBLE_EQ(DoubleV.X, 2);
		EXPECT_DOUBLE_EQ(DoubleP.X, 1);
		EXPECT_DOUBLE_EQ(RadialBoundaryDirection(
			FDoubleVec(static_cast<FRealDouble>(0), static_cast<FRealDouble>(0), static_cast<FRealDouble>(0)),
			FDoubleVec(static_cast<FRealDouble>(0), static_cast<FRealDouble>(0), static_cast<FRealDouble>(0))).X, 1);

		const FFloatVec FloatForce(static_cast<FRealSingle>(2), static_cast<FRealSingle>(0), static_cast<FRealSingle>(0));
		const FFloatVec FloatImpulse(static_cast<FRealSingle>(1), static_cast<FRealSingle>(0), static_cast<FRealSingle>(0));
		FFloatVec FloatV = IntegrateBoundaryVelocity(
			FFloatVec(static_cast<FRealSingle>(0), static_cast<FRealSingle>(0), static_cast<FRealSingle>(0)),
			FloatForce, FloatImpulse, static_cast<FRealSingle>(1), static_cast<FRealSingle>(0.5));
		const FFloatVec FloatP = FFloatVec(static_cast<FRealSingle>(0), static_cast<FRealSingle>(0), static_cast<FRealSingle>(0))
			+ FloatV * static_cast<FRealSingle>(0.5);
		EXPECT_FLOAT_EQ(FloatV.X, 2);
		EXPECT_FLOAT_EQ(FloatP.X, 1);
		EXPECT_FLOAT_EQ(RadialBoundaryDirection(
			FFloatVec(static_cast<FRealSingle>(0), static_cast<FRealSingle>(0), static_cast<FRealSingle>(0)),
			FFloatVec(static_cast<FRealSingle>(0), static_cast<FRealSingle>(0), static_cast<FRealSingle>(0))).X, 1);
	}
}