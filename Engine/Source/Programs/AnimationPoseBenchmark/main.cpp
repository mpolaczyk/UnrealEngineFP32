#include "AnimationRuntime_stock.h"
#include "AnimationRuntime_live.h"
#include "BonePose_stock.h"
#include "BonePose_live.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <vector>

using ispc::FTransform;
using ispc::FTransform3f;

// Only unrelated exports in AnimationRuntime.ispc require this engine callback.
extern "C" const std::uint8_t* GetTransformFromArray(const std::uint8_t*, int, int)
{
	std::abort();
}

namespace
{
FTransform MakePose(float seed)
{
	FTransform value{};
	value.Rotation.V[0] = 0.1 + seed;
	value.Rotation.V[1] = -0.2 + seed * 0.3;
	value.Rotation.V[2] = 0.3 - seed * 0.2;
	value.Rotation.V[3] = 0.9 + seed * 0.1;
	value.Translation.V[0] = seed * 2.0;
	value.Translation.V[1] = -seed * 0.5;
	value.Translation.V[2] = seed * 0.25;
	value.Scale3D.V[0] = 1.0 + seed * 0.05;
	value.Scale3D.V[1] = 1.0 - seed * 0.03;
	value.Scale3D.V[2] = 1.0 + seed * 0.02;
	return value;
}

void SetQuaternion(FTransform& value, double x, double y, double z, double w)
{
	value.Rotation.V[0] = x;
	value.Rotation.V[1] = y;
	value.Rotation.V[2] = z;
	value.Rotation.V[3] = w;
}

FTransform3f ToFloat(const FTransform& value)
{
	FTransform3f result{};
	for (int i = 0; i != 4; ++i)
	{
		result.Rotation.V.v[i] = static_cast<float>(value.Rotation.V[i]);
		result.Translation.V.v[i] = static_cast<float>(value.Translation.V[i]);
		result.Scale3D.V.v[i] = static_cast<float>(value.Scale3D.V[i]);
	}
	return result;
}

FTransform ToDouble(const FTransform3f& value)
{
	FTransform result{};
	for (int i = 0; i != 4; ++i)
	{
		result.Rotation.V[i] = value.Rotation.V.v[i];
		result.Translation.V[i] = value.Translation.V.v[i];
		result.Scale3D.V[i] = value.Scale3D.V.v[i];
	}
	return result;
}

bool SameScalar(double left, double right, double tolerance)
{
	if (!std::isfinite(left) || !std::isfinite(right))
	{
		return std::isnan(left) == std::isnan(right) &&
			std::isinf(left) == std::isinf(right) &&
			(!std::isinf(left) || std::signbit(left) == std::signbit(right));
	}
	return std::abs(left - right) <= tolerance *
		std::max(1.0, std::max(std::abs(left), std::abs(right)));
}

bool SamePose(
	const std::vector<FTransform>& left,
	const std::vector<FTransform>& right,
	double tolerance,
	const char* label,
	bool allowOppositeRotationSign = false)
{
	bool pass = left.size() == right.size();
	double maxError = 0.0;
	std::size_t maxBone = 0;
	int maxPart = 0;
	for (std::size_t bone = 0; bone != left.size() && bone != right.size(); ++bone)
	{
		const double* leftParts[] = {
			left[bone].Rotation.V, left[bone].Translation.V, left[bone].Scale3D.V};
		const double* rightParts[] = {
			right[bone].Rotation.V, right[bone].Translation.V, right[bone].Scale3D.V};
		double rotationSign = 1.0;
		if (allowOppositeRotationSign)
		{
			double dot = 0.0;
			for (int component = 0; component != 4; ++component)
			{
				dot += leftParts[0][component] * rightParts[0][component];
			}
			rotationSign = dot < 0.0 ? -1.0 : 1.0;
		}
		for (int vectorIndex = 0; vectorIndex != 3; ++vectorIndex)
		{
			for (int component = 0; component != 4; ++component)
			{
				const double a = leftParts[vectorIndex][component];
				const double b = rightParts[vectorIndex][component] * (vectorIndex == 0 ? rotationSign : 1.0);
				const int part = vectorIndex * 4 + component;
				pass &= SameScalar(a, b, tolerance);
				if (std::isfinite(a) && std::isfinite(b) &&
					std::abs(a - b) > maxError)
				{
					maxError = std::abs(a - b);
					maxBone = bone;
					maxPart = part;
				}
			}
		}
	}
	std::cout << label << ' ' << (pass ? "pass " : "FAIL ")
		<< "maxErr=" << std::setprecision(17) << maxError
		<< " at bone=" << maxBone << " part=" << maxPart << '\n';
	return pass;
}

bool FinitePose(const std::vector<FTransform>& pose)
{
	for (const FTransform& value : pose)
	{
		const double* parts[] = {
			value.Rotation.V, value.Translation.V, value.Scale3D.V};
		for (const double* part : parts)
		{
			for (int component = 0; component != 4; ++component)
			{
				if (!std::isfinite(part[component])) return false;
			}
		}
	}
	return true;
}

bool LayoutCheck()
{
	const bool pass = sizeof(FTransform) == 96 && sizeof(FTransform3f) == 48;
	std::cout << "layout FTransform=" << sizeof(FTransform)
		<< " FTransform3f=" << sizeof(FTransform3f) << ' '
		<< (pass ? "pass" : "FAIL") << '\n';
	return pass;
}

bool AdditiveCorrectnessCheck()
{
	constexpr int count = 4;
	FTransform base = MakePose(0.9f);
	SetQuaternion(base, 1.2, 0.0, 0.0, 1.6);
	const std::vector<FTransform> original(count, base);
	std::vector<FTransform> normalizedBase(1, base);
	ispc::Stock_NormalizeRotations(normalizedBase.data(), 1);

	FTransform identity{};
	SetQuaternion(identity, 0.0, 0.0, 0.0, 1.0);
	FTransform delta = MakePose(0.4f);
	SetQuaternion(delta, 0.0, 0.8, 0.0, 0.6);
	const std::vector<FTransform> additive = {identity, identity, delta, delta};
	std::vector<FTransform> signedAdditive = additive;
	for (int bone : {1, 3})
	{
		for (double& component : signedAdditive[bone].Rotation.V) component = -component;
	}
	std::vector<FTransform3f> nativeAdditive(count);
	std::transform(signedAdditive.begin(), signedAdditive.end(), nativeAdditive.begin(), ToFloat);

	bool pass = true;
	constexpr float threshold = 0.00001f;
	for (float weight : {0.0f, threshold, 0.37f, 1.0f - threshold, 1.0f})
	{
		std::cout << "additive weight=" << weight << '\n';
		std::vector<FTransform> stock = original;
		std::vector<FTransform> live = original;
		if (weight >= 1.0f - threshold)
		{
			ispc::Stock_AccumulateWithAdditiveScale(stock.data(), signedAdditive.data(), weight, count);
			ispc::AccumulateWithAdditiveScale(live.data(), signedAdditive.data(), weight, count);
			pass &= SamePose(stock, live, 1e-12, "additive/default");
		}
		else if (weight > threshold)
		{
			// Stock uses the C++ blend-from-identity path at partial weights.
			std::vector<FTransform> weighted = signedAdditive;
			for (FTransform& value : weighted)
			{
				const double bias = value.Rotation.V[3] < 0.0 ? -1.0 : 1.0;
				for (int i = 0; i != 4; ++i)
				{
					value.Rotation.V[i] *= weight;
					value.Translation.V[i] *= weight;
					value.Scale3D.V[i] *= weight;
				}
				value.Rotation.V[3] += bias * (1.0 - weight);
			}
			ispc::Stock_NormalizeRotations(weighted.data(), count);
			ispc::Stock_AccumulateWithAdditiveScale(stock.data(), weighted.data(), 1.0f, count);
		}

		std::vector<FTransform3f> native(count, ToFloat(base));
		ispc::AccumulateWithAdditiveScale3f(native.data(), nativeAdditive.data(), weight, count);
		if (weight <= threshold)
		{
			const FTransform3f originalNative = ToFloat(base);
			for (const FTransform3f& value : native)
			{
				const bool unchanged = std::memcmp(&value, &originalNative, sizeof(value)) == 0;
				if (!unchanged) std::cout << "additive/irrelevant weight changed base pose\n";
				pass &= unchanged;
			}
		}
		ispc::NormalizeRotations3f(native.data(), count);
		ispc::Stock_NormalizeRotations(stock.data(), count);
		std::vector<FTransform> nativeAsDouble(count);
		std::transform(native.begin(), native.end(), nativeAsDouble.begin(), ToDouble);

		pass &= FinitePose(stock) && FinitePose(nativeAsDouble);
		pass &= SamePose(stock, nativeAsDouble, 1e-6, "additive/native", true);
		pass &= SamePose(
			{normalizedBase[0], normalizedBase[0]},
			{nativeAsDouble[0], nativeAsDouble[1]},
			1e-6,
			"additive/identity",
			true);
		pass &= SamePose({nativeAsDouble[2]}, {nativeAsDouble[3]}, 1e-6, "additive/sign", true);
	}
	return pass;
}

bool CorrectnessCheck()
{
	bool pass = true;
	for (int count : {0, 1, 3, 7, 8, 9, 15, 16, 17, 31, 33})
	{
		std::vector<FTransform> source(count), stock(count), live(count);
		std::vector<FTransform3f> nativeSource(count), native(count);
		for (int i = 0; i != count; ++i)
		{
			source[i] = MakePose(i * 0.13f + 0.2f);
			if ((i & 1) == 0)
			{
				SetQuaternion(source[i], 2.0 + i, -1.0, 0.5, -3.0);
			}
			nativeSource[i] = ToFloat(source[i]);
		}
		stock = live = source;
		ispc::Stock_BlendTransformOverwrite(source.data(), stock.data(), 0.37f, count);
		ispc::BlendTransformOverwrite(source.data(), live.data(), 0.37f, count);
		ispc::BlendTransformOverwrite3f(
			nativeSource.data(), native.data(), 0.37f, count);
		std::vector<FTransform> nativeAsDouble(count);
		for (int i = 0; i != count; ++i) nativeAsDouble[i] = ToDouble(native[i]);
		pass &= SamePose(stock, live, 1e-5, "overwrite/default");
		pass &= SamePose(live, nativeAsDouble, 1e-6, "overwrite/native");
		pass &= FinitePose(stock) && FinitePose(live) && FinitePose(nativeAsDouble);

		std::vector<FTransform> stockBase(count), liveBase(count);
		std::vector<FTransform3f> nativeBase(count);
		for (int i = 0; i != count; ++i)
		{
			stockBase[i] = liveBase[i] = MakePose(0.9f);
			nativeBase[i] = ToFloat(stockBase[i]);
		}
		ispc::Stock_BlendTransformAccumulate(source.data(), stockBase.data(), 0.63f, count);
		ispc::BlendTransformAccumulate(source.data(), liveBase.data(), 0.63f, count);
		ispc::BlendTransformAccumulate3f(
			nativeSource.data(), nativeBase.data(), 0.63f, count);
		for (int i = 0; i != count; ++i) nativeAsDouble[i] = ToDouble(nativeBase[i]);
		pass &= SamePose(stockBase, liveBase, 1e-5, "accumulate/default");
		pass &= SamePose(liveBase, nativeAsDouble, 1e-6, "accumulate/native");
		pass &= FinitePose(stockBase) && FinitePose(liveBase) && FinitePose(nativeAsDouble);

		std::vector<FTransform> stockNorm = source, liveNorm = source;
		std::vector<FTransform3f> nativeNorm(count);
		for (int i = 0; i != count; ++i) nativeNorm[i] = ToFloat(source[i]);
		ispc::Stock_NormalizeRotations(stockNorm.data(), count);
		ispc::NormalizeRotations(liveNorm.data(), count);
		ispc::NormalizeRotations3f(nativeNorm.data(), count);
		for (int i = 0; i != count; ++i) nativeAsDouble[i] = ToDouble(nativeNorm[i]);
		pass &= SamePose(stockNorm, liveNorm, 1e-5, "normalize/default");
		pass &= SamePose(liveNorm, nativeAsDouble, 1e-6, "normalize/native");
		pass &= FinitePose(stockNorm) && FinitePose(liveNorm) && FinitePose(nativeAsDouble);

		const int total = std::max(40, count + 4);
		std::vector<FTransform> aStock(total), aLive(total), original(total), b(total);
		std::vector<FTransform3f> aNative(total), bNative(total);
		std::vector<FTransform> nativeLerp(total);
		for (int i = 0; i != total; ++i)
		{
			aStock[i] = aLive[i] = original[i] = MakePose(i * 0.11f);
			b[i] = MakePose(-i * 0.09f + 0.2f);
			aNative[i] = ToFloat(aStock[i]);
			bNative[i] = ToFloat(b[i]);
		}
		std::vector<std::uint16_t> required(count);
		for (int i = 0; i != count; ++i) required[i] = static_cast<std::uint16_t>((i * 3 + 1) % total);
		ispc::Stock_LerpBoneTransforms(aStock.data(), b.data(), 0.37f, required.data(), count);
		ispc::LerpBoneTransforms(aLive.data(), b.data(), 0.37f, required.data(), count);
		const std::vector<FTransform3f> originalNative = aNative;
		ispc::LerpBoneTransforms3f(
			aNative.data(), bNative.data(), 0.37f, required.data(), count);
		for (int i = 0; i != total; ++i) nativeLerp[i] = ToDouble(aNative[i]);
		pass &= SamePose(aStock, aLive, 1e-5, "lerp/default");
		pass &= SamePose(aLive, nativeLerp, 1e-6, "lerp/native");
		pass &= FinitePose(aStock) && FinitePose(aLive) && FinitePose(nativeLerp);
		for (int i = 0; i != total; ++i)
		{
			if (std::find(required.begin(), required.end(), static_cast<std::uint16_t>(i)) ==
				required.end())
			{
				pass &= std::memcmp(&aLive[i], &original[i], sizeof(FTransform)) == 0;
				pass &= std::memcmp(&aNative[i], &originalNative[i], sizeof(FTransform3f)) == 0;
			}
		}
	}

	FTransform zero = MakePose(1.0f);
	SetQuaternion(zero, 0.0, 0.0, 0.0, 0.0);
	FTransform zeroStock = zero;
	FTransform zeroLive = zero;
	FTransform3f zeroNative = ToFloat(zero);
	ispc::Stock_NormalizeRotations(&zeroStock, 1);
	ispc::NormalizeRotations(&zeroLive, 1);
	ispc::NormalizeRotations3f(&zeroNative, 1);
	const FTransform zeroNativeAsDouble = ToDouble(zeroNative);
	const bool fallback =
		zeroStock.Rotation.V[0] == 0.0 && zeroStock.Rotation.V[1] == 0.0 &&
		zeroStock.Rotation.V[2] == 0.0 && zeroStock.Rotation.V[3] == 1.0;
	std::cout << "normalize/zero-fallback " << (fallback ? "pass" : "FAIL") << '\n';
	pass &= fallback;
	pass &= SamePose({zeroStock}, {zeroLive}, 1e-5, "normalize/zero-default");
	pass &= SamePose({zeroLive}, {zeroNativeAsDouble}, 1e-6, "normalize/zero-native");
	return pass;
}

volatile double gSink = 0.0;

template <typename Function>
double Timed(Function function, int rounds)
{
	for (int i = 0; i != 100; ++i) function();
	const auto start = std::chrono::steady_clock::now();
	for (int i = 0; i != rounds; ++i) function();
	const auto end = std::chrono::steady_clock::now();
	return std::chrono::duration<double, std::nano>(end - start).count() / rounds;
}

double Median(std::vector<double> values)
{
	std::sort(values.begin(), values.end());
	return values[values.size() / 2];
}

bool Benchmark()
{
	const int count = 256;
	const int rounds = 5000;
	const int samples = 9;
	std::vector<FTransform> poseA(count), poseB(count), stock(count), live(count), nativeAsDouble(count);
	std::vector<FTransform3f> nativeA(count), nativeB(count), native(count);
	std::vector<std::uint16_t> required(count);
	for (int i = 0; i != count; ++i)
	{
		poseA[i] = MakePose(0.01f * i);
		poseB[i] = MakePose(0.17f + 0.013f * i);
		nativeA[i] = ToFloat(poseA[i]);
		nativeB[i] = ToFloat(poseB[i]);
		required[i] = static_cast<std::uint16_t>(count - i - 1);
	}
	auto stockRun = [&] {
		ispc::Stock_BlendTransformOverwrite(poseA.data(), stock.data(), 0.35f, count);
		ispc::Stock_BlendTransformAccumulate(poseB.data(), stock.data(), 0.65f, count);
		ispc::Stock_NormalizeRotations(stock.data(), count);
		ispc::Stock_LerpBoneTransforms(stock.data(), poseB.data(), 0.4f, required.data(), count);
		gSink += stock[count - 1].Translation.V[0];
	};
	auto liveRun = [&] {
		ispc::BlendTransformOverwrite(poseA.data(), live.data(), 0.35f, count);
		ispc::BlendTransformAccumulate(poseB.data(), live.data(), 0.65f, count);
		ispc::NormalizeRotations(live.data(), count);
		ispc::LerpBoneTransforms(live.data(), poseB.data(), 0.4f, required.data(), count);
		gSink += live[count - 1].Translation.V[0];
	};
	auto nativeRun = [&] {
		ispc::BlendTransformOverwrite3f(nativeA.data(), native.data(), 0.35f, count);
		ispc::BlendTransformAccumulate3f(nativeB.data(), native.data(), 0.65f, count);
		ispc::NormalizeRotations3f(native.data(), count);
		ispc::LerpBoneTransforms3f(native.data(), nativeB.data(), 0.4f, required.data(), count);
		gSink += native[count - 1].Translation.V.v[0];
	};
	stockRun();
	liveRun();
	nativeRun();
	for (int i = 0; i != count; ++i) nativeAsDouble[i] = ToDouble(native[i]);
	const bool pipelinePass =
		SamePose(stock, live, 1e-5, "pipeline/default") &&
		SamePose(live, nativeAsDouble, 1e-6, "pipeline/native") &&
		FinitePose(stock) && FinitePose(live) && FinitePose(nativeAsDouble);
	if (!pipelinePass) std::cout << "pipeline comparison FAIL\n";
	std::vector<double> stockSamples, liveSamples, nativeSamples;
	for (int sample = 0; sample != samples; ++sample)
	{
		if (sample % 3 == 0)
		{
			stockSamples.push_back(Timed(stockRun, rounds));
			liveSamples.push_back(Timed(liveRun, rounds));
			nativeSamples.push_back(Timed(nativeRun, rounds));
		}
		else if (sample % 3 == 1)
		{
			nativeSamples.push_back(Timed(nativeRun, rounds));
			stockSamples.push_back(Timed(stockRun, rounds));
			liveSamples.push_back(Timed(liveRun, rounds));
		}
		else
		{
			liveSamples.push_back(Timed(liveRun, rounds));
			nativeSamples.push_back(Timed(nativeRun, rounds));
			stockSamples.push_back(Timed(stockRun, rounds));
		}
	}
	const double stockNs = Median(stockSamples);
	const double liveNs = Median(liveSamples);
	const double nativeNs = Median(nativeSamples);
	std::cout << std::fixed << std::setprecision(2)
		<< "bench n=" << count << " rounds=" << rounds << " samples=" << samples
		<< " stock_ns=" << stockNs << " default_ns=" << liveNs
		<< " native_ns=" << nativeNs
		<< " default/stock=" << liveNs / stockNs
		<< " native/default=" << nativeNs / liveNs << '\n';
	if (!pipelinePass) std::cout << "pipeline final outputs differ\n";
	return pipelinePass;
}

void BenchmarkBoundaryConversion()
{
	const int count = 256;
	const int rounds = 5000;
	std::vector<FTransform> wide(count);
	std::vector<FTransform3f> narrow(count);
	for (int i = 0; i != count; ++i) wide[i] = MakePose(0.01f * i);
	auto conversion = [&] {
		for (int i = 0; i != count; ++i) narrow[i] = ToFloat(wide[i]);
		for (int i = 0; i != count; ++i) wide[i] = ToDouble(narrow[i]);
		gSink += wide[count - 1].Rotation.V[0] + narrow[count - 1].Rotation.V.v[0];
	};
	std::vector<double> timings;
	for (int i = 0; i != 9; ++i) timings.push_back(Timed(conversion, rounds));
	std::cout << "bench boundary_conversion_ns=" << std::fixed << std::setprecision(2)
		<< Median(timings) << " per_round n=" << count
		<< " sink=" << gSink << '\n';
}
}

int main(int argc, char* argv[])
{
	const bool validationOnly = argc == 2 && std::strcmp(argv[1], "--validation-only") == 0;
	if (argc > 1 && !validationOnly)
	{
		std::cerr << "Usage: AnimationPoseBenchmark [--validation-only]\n";
		return 2;
	}

	bool pass = LayoutCheck() && CorrectnessCheck();
	pass &= AdditiveCorrectnessCheck();
	if (!validationOnly)
	{
		pass &= Benchmark();
		BenchmarkBoundaryConversion();
	}
	std::cout << (pass
		? (validationOnly ? "ANIMATION_POSE_VALIDATION_PASS\n" : "ANIMATION_POSE_BENCHMARK_PASS\n")
		: (validationOnly ? "ANIMATION_POSE_VALIDATION_FAIL\n" : "ANIMATION_POSE_BENCHMARK_FAIL\n"));
	return pass ? 0 : 1;
}
