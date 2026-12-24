#include "AABB_ispc.h"
#include "Misc/FP32Config.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>

namespace
{
static_assert(sizeof(ispc::FTransform) == 96, "Unexpected ISPC double transform size");
static_assert(alignof(ispc::FTransform) == 8, "Unexpected ISPC double transform alignment");
static_assert(offsetof(ispc::FTransform, Rotation) == 0, "Unexpected ISPC double transform rotation offset");
static_assert(offsetof(ispc::FTransform, Translation) == 32, "Unexpected ISPC double transform translation offset");
static_assert(offsetof(ispc::FTransform, Scale3D) == 64, "Unexpected ISPC double transform scale offset");

static_assert(sizeof(ispc::FTransform3f) == 48, "Unexpected ISPC float transform size");
static_assert(alignof(ispc::FTransform3f) == 16, "Unexpected ISPC float transform alignment");
static_assert(offsetof(ispc::FTransform3f, Rotation) == 0, "Unexpected ISPC float transform rotation offset");
static_assert(offsetof(ispc::FTransform3f, Translation) == 16, "Unexpected ISPC float transform translation offset");
static_assert(offsetof(ispc::FTransform3f, Scale3D) == 32, "Unexpected ISPC float transform scale offset");

static_assert(sizeof(ispc::FVector) == 24, "Unexpected ISPC double vector size");
static_assert(alignof(ispc::FVector) == 8, "Unexpected ISPC double vector alignment");
static_assert(sizeof(ispc::FVector3f) == 12, "Unexpected ISPC float vector size");
static_assert(alignof(ispc::FVector3f) == 4, "Unexpected ISPC float vector alignment");

enum class Path
{
	Double,
	RawFloat,
	Conservative,
	Mixed
};

struct Vec3d
{
	double x;
	double y;
	double z;
};

struct Quatd
{
	double x;
	double y;
	double z;
	double w;
};

struct Case
{
	ispc::FTransform transform{};
	ispc::FTransform3f transformFloat{};
	ispc::FVector min{};
	ispc::FVector max{};
	ispc::FVector3f minFloat{};
	ispc::FVector3f maxFloat{};
};

struct Boundsd
{
	Vec3d min;
	Vec3d max;
};

struct ErrorStats
{
	double maxAbs = 0.0;
	double maxRelative = 0.0;
	double maxInward = 0.0;
	double maxOutward = 0.0;
	std::size_t inwardCount = 0;
	std::size_t outwardCount = 0;
	std::size_t invalidCount = 0;
	std::size_t maxErrorCase = 0;
	std::size_t maxInwardCase = 0;
};

Vec3d Add(Vec3d a, Vec3d b)
{
	return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vec3d Mul(Vec3d a, Vec3d b)
{
	return {a.x * b.x, a.y * b.y, a.z * b.z};
}

Vec3d Rotate(Quatd q, Vec3d v)
{
	const Vec3d u{q.x, q.y, q.z};
	const Vec3d t{
		2.0 * (u.y * v.z - u.z * v.y),
		2.0 * (u.z * v.x - u.x * v.z),
		2.0 * (u.x * v.y - u.y * v.x)};
	return Add(v, Add(
		{q.w * t.x, q.w * t.y, q.w * t.z},
		{u.y * t.z - u.z * t.y, u.z * t.x - u.x * t.z, u.x * t.y - u.y * t.x}));
}

Vec3d Load(const ispc::FVector& v)
{
	return {v.V[0], v.V[1], v.V[2]};
}

Vec3d Load(const ispc::FVector3f& v)
{
	return {static_cast<double>(v.V[0]), static_cast<double>(v.V[1]), static_cast<double>(v.V[2])};
}

Quatd LoadRotation(const ispc::FTransform& t)
{
	return {t.Rotation.V[0], t.Rotation.V[1], t.Rotation.V[2], t.Rotation.V[3]};
}

Vec3d LoadTranslation(const ispc::FTransform& t)
{
	return {t.Translation.V[0], t.Translation.V[1], t.Translation.V[2]};
}

Vec3d LoadScale(const ispc::FTransform& t)
{
	return {t.Scale3D.V[0], t.Scale3D.V[1], t.Scale3D.V[2]};
}

Boundsd Reference(const Case& input)
{
	const Vec3d min = Load(input.min);
	const Vec3d max = Load(input.max);
	const Vec3d translation = LoadTranslation(input.transform);
	const Vec3d scale = LoadScale(input.transform);
	const Quatd rotation = LoadRotation(input.transform);
	Boundsd result{
		{std::numeric_limits<double>::infinity(),
		 std::numeric_limits<double>::infinity(),
		 std::numeric_limits<double>::infinity()},
		{-std::numeric_limits<double>::infinity(),
		 -std::numeric_limits<double>::infinity(),
		 -std::numeric_limits<double>::infinity()}};

	for (int mask = 0; mask != 8; ++mask)
	{
		const Vec3d corner{
			(mask & 1) ? max.x : min.x,
			(mask & 2) ? max.y : min.y,
			(mask & 4) ? max.z : min.z};
		const Vec3d transformed = Add(translation, Rotate(rotation, Mul(scale, corner)));
		result.min.x = std::min(result.min.x, transformed.x);
		result.min.y = std::min(result.min.y, transformed.y);
		result.min.z = std::min(result.min.z, transformed.z);
		result.max.x = std::max(result.max.x, transformed.x);
		result.max.y = std::max(result.max.y, transformed.y);
		result.max.z = std::max(result.max.z, transformed.z);
	}
	return result;
}

void Store(ispc::FVector& out, Vec3d value)
{
	out.V[0] = value.x;
	out.V[1] = value.y;
	out.V[2] = value.z;
}

void Store(ispc::FVector3f& out, Vec3d value)
{
	out.V[0] = static_cast<float>(value.x);
	out.V[1] = static_cast<float>(value.y);
	out.V[2] = static_cast<float>(value.z);
}

double Component(const Vec3d& value, int index)
{
	return index == 0 ? value.x : index == 1 ? value.y : value.z;
}

ErrorStats Compare(const std::vector<Case>& cases, Path path)
{
	ErrorStats stats;
	for (std::size_t i = 0; i < cases.size(); ++i)
	{
		const Case& input = cases[i];
		const Boundsd reference = Reference(input);
		Vec3d actualMin{};
		Vec3d actualMax{};

		if (path == Path::RawFloat)
		{
			ispc::FVector3f outMin{}, outMax{};
			ispc::TransformedAABBFloat(
				input.transformFloat, input.minFloat, input.maxFloat, outMin, outMax);
			actualMin = Load(outMin);
			actualMax = Load(outMax);
		}
		else if (path == Path::Mixed)
		{
			ispc::FVector3f outMin{}, outMax{};
			ispc::TransformedAABBMixed(
				input.transform, input.minFloat, input.maxFloat, outMin, outMax);
			actualMin = Load(outMin);
			actualMax = Load(outMax);
		}
		else if (path == Path::Conservative)
		{
			ispc::FVector3f outMin{}, outMax{};
			ispc::TransformedAABBFloatConservative(
				input.transformFloat, input.minFloat, input.maxFloat, outMin, outMax);
			actualMin = Load(outMin);
			actualMax = Load(outMax);
		}
		else
		{
			ispc::FVector outMin{}, outMax{};
			ispc::TransformedAABB(
				input.transform, input.min, input.max, outMin, outMax);
			actualMin = Load(outMin);
			actualMax = Load(outMax);
		}

		const bool finite = std::isfinite(actualMin.x) && std::isfinite(actualMin.y) &&
			std::isfinite(actualMin.z) && std::isfinite(actualMax.x) &&
			std::isfinite(actualMax.y) && std::isfinite(actualMax.z);
		const bool ordered = actualMin.x <= actualMax.x && actualMin.y <= actualMax.y &&
			actualMin.z <= actualMax.z;
		if (!finite || !ordered)
		{
			++stats.invalidCount;
			continue;
		}

		for (int axis = 0; axis != 3; ++axis)
		{
			const double refMin = Component(reference.min, axis);
			const double refMax = Component(reference.max, axis);
			const double gotMin = Component(actualMin, axis);
			const double gotMax = Component(actualMax, axis);
			const double absMin = std::abs(gotMin - refMin);
			const double absMax = std::abs(gotMax - refMax);
			const double scale = std::max({1.0, std::abs(refMin), std::abs(refMax)});
			const double caseAbs = std::max(absMin, absMax);
			if (caseAbs > stats.maxAbs)
			{
				stats.maxAbs = caseAbs;
				stats.maxErrorCase = i;
			}
			stats.maxRelative = std::max(stats.maxRelative, std::max(absMin, absMax) / scale);

			const double inwardMin = gotMin - refMin;
			const double inwardMax = refMax - gotMax;
			const double inward = std::max(0.0, std::max(inwardMin, inwardMax));
			const double outward = std::max(0.0, std::max(-inwardMin, -inwardMax));
			if (inward > 0.0)
			{
				++stats.inwardCount;
				if (inward > stats.maxInward)
				{
					stats.maxInward = inward;
					stats.maxInwardCase = i;
				}
			}
			if (outward > 0.0)
			{
				++stats.outwardCount;
				stats.maxOutward = std::max(stats.maxOutward, outward);
			}
		}
	}
	return stats;
}

std::size_t CountMixedMismatches(const std::vector<Case>& cases)
{
	std::size_t mismatches = 0;
	for (const Case& input : cases)
	{
		ispc::FVector3f mixedMin{}, mixedMax{}, expectedMin{}, expectedMax{};
		ispc::TransformedAABBMixed(
			input.transform, input.minFloat, input.maxFloat, mixedMin, mixedMax);
#if UE_FP32_CHAOS
		ispc::TransformedAABBFloat(
			input.transformFloat, input.minFloat, input.maxFloat, expectedMin, expectedMax);
#else
		ispc::FVector min{}, max{}, doubleMin{}, doubleMax{};
		for (int axis = 0; axis < 3; ++axis)
		{
			min.V[axis] = static_cast<double>(input.minFloat.V[axis]);
			max.V[axis] = static_cast<double>(input.maxFloat.V[axis]);
		}
		ispc::TransformedAABB(input.transform, min, max, doubleMin, doubleMax);
		for (int axis = 0; axis < 3; ++axis)
		{
			expectedMin.V[axis] = static_cast<float>(doubleMin.V[axis]);
			expectedMax.V[axis] = static_cast<float>(doubleMax.V[axis]);
		}
#endif
		for (int axis = 0; axis < 3; ++axis)
		{
			mismatches += mixedMin.V[axis] != expectedMin.V[axis];
			mismatches += mixedMax.V[axis] != expectedMax.V[axis];
		}
	}
	return mismatches;
}

volatile double gSink = 0.0;

struct TimingBuffers
{
	std::vector<ispc::FVector> doubleMin;
	std::vector<ispc::FVector> doubleMax;
	std::vector<ispc::FVector3f> floatMin;
	std::vector<ispc::FVector3f> floatMax;
	std::vector<ispc::FVector3f> conservativeMin;
	std::vector<ispc::FVector3f> conservativeMax;
};

TimingBuffers MakeTimingBuffers(std::size_t count)
{
	return {
		std::vector<ispc::FVector>(count),
		std::vector<ispc::FVector>(count),
		std::vector<ispc::FVector3f>(count),
		std::vector<ispc::FVector3f>(count),
		std::vector<ispc::FVector3f>(count),
		std::vector<ispc::FVector3f>(count)};
}

double RunTimed(
	const std::vector<Case>& cases,
	Path path,
	std::size_t repetitions,
	TimingBuffers& buffers)
{
	const std::size_t count = cases.size();
	for (std::size_t i = 0; i != count; ++i)
	{
		if (path == Path::RawFloat)
		{
			ispc::TransformedAABBFloat(
				cases[i].transformFloat, cases[i].minFloat, cases[i].maxFloat,
				buffers.floatMin[i], buffers.floatMax[i]);
		}
		else if (path == Path::Conservative)
		{
			ispc::TransformedAABBFloatConservative(
				cases[i].transformFloat, cases[i].minFloat, cases[i].maxFloat,
				buffers.conservativeMin[i], buffers.conservativeMax[i]);
		}
		else
		{
			ispc::TransformedAABB(
				cases[i].transform, cases[i].min, cases[i].max,
				buffers.doubleMin[i], buffers.doubleMax[i]);
		}
	}

	const auto start = std::chrono::steady_clock::now();
	for (std::size_t repeat = 0; repeat != repetitions; ++repeat)
	{
		for (std::size_t i = 0; i != count; ++i)
		{
			if (path == Path::RawFloat)
			{
				ispc::TransformedAABBFloat(
					cases[i].transformFloat, cases[i].minFloat, cases[i].maxFloat,
					buffers.floatMin[i], buffers.floatMax[i]);
			}
			else if (path == Path::Conservative)
			{
				ispc::TransformedAABBFloatConservative(
					cases[i].transformFloat, cases[i].minFloat, cases[i].maxFloat,
					buffers.conservativeMin[i], buffers.conservativeMax[i]);
			}
			else
			{
				ispc::TransformedAABB(
					cases[i].transform, cases[i].min, cases[i].max,
					buffers.doubleMin[i], buffers.doubleMax[i]);
			}
		}
	}
	const auto elapsed = std::chrono::duration<double, std::nano>(
		std::chrono::steady_clock::now() - start).count();

	double checksum = 0.0;
	if (path == Path::RawFloat)
	{
		for (std::size_t i = 0; i != count; ++i)
		{
			checksum += buffers.floatMin[i].V[0] + buffers.floatMin[i].V[1] +
				buffers.floatMin[i].V[2] + buffers.floatMax[i].V[0] +
				buffers.floatMax[i].V[1] + buffers.floatMax[i].V[2];
		}
	}
	else if (path == Path::Conservative)
	{
		for (std::size_t i = 0; i != count; ++i)
		{
			checksum += buffers.conservativeMin[i].V[0] + buffers.conservativeMin[i].V[1] +
				buffers.conservativeMin[i].V[2] + buffers.conservativeMax[i].V[0] +
				buffers.conservativeMax[i].V[1] + buffers.conservativeMax[i].V[2];
		}
	}
	else
	{
		for (std::size_t i = 0; i != count; ++i)
		{
			checksum += buffers.doubleMin[i].V[0] + buffers.doubleMin[i].V[1] +
				buffers.doubleMin[i].V[2] + buffers.doubleMax[i].V[0] +
				buffers.doubleMax[i].V[1] + buffers.doubleMax[i].V[2];
		}
	}
	gSink = checksum;
	return elapsed / static_cast<double>(count * repetitions);
}

double Median(std::vector<double> samples)
{
	const auto middle = samples.begin() + samples.size() / 2;
	std::nth_element(samples.begin(), middle, samples.end());
	if (samples.size() % 2 != 0)
	{
		return *middle;
	}
	const double upper = *middle;
	std::nth_element(samples.begin(), middle - 1, samples.end());
	return 0.5 * (upper + *(middle - 1));
}

Case MakeCase(
	std::array<float, 3> min,
	std::array<float, 3> max,
	std::array<float, 4> rotation,
	std::array<float, 3> translation,
	std::array<float, 3> scale)
{
	Case value;
	for (int i = 0; i != 3; ++i)
	{
		value.minFloat.V[i] = min[i];
		value.maxFloat.V[i] = max[i];
		value.min.V[i] = static_cast<double>(min[i]);
		value.max.V[i] = static_cast<double>(max[i]);
		value.transformFloat.Translation.V.v[i] = translation[i];
		value.transform.Translation.V[i] = static_cast<double>(translation[i]);
		value.transformFloat.Scale3D.V.v[i] = scale[i];
		value.transform.Scale3D.V[i] = static_cast<double>(scale[i]);
	}
	for (int i = 0; i != 4; ++i)
	{
		value.transformFloat.Rotation.V.v[i] = rotation[i];
		value.transform.Rotation.V[i] = static_cast<double>(rotation[i]);
	}
	value.transformFloat.Translation.V.v[3] = 0.0f;
	value.transformFloat.Scale3D.V.v[3] = 0.0f;
	value.transform.Translation.V[3] = 0.0;
	value.transform.Scale3D.V[3] = 0.0;
	return value;
}

std::vector<Case> MakeCases()
{
	std::mt19937 rng(0xAABB59u);
	std::uniform_real_distribution<float> coordinate(-10000.0f, 10000.0f);
	std::uniform_real_distribution<float> extent(0.0f, 5000.0f);
	std::uniform_real_distribution<float> scaleMagnitude(0.01f, 8.0f);
	std::uniform_real_distribution<float> quaternion(-1.0f, 1.0f);

	std::vector<Case> cases;
	cases.reserve(4100);
	cases.push_back(MakeCase(
		{-1.0f, -2.0f, -3.0f}, {2.0f, 4.0f, 8.0f},
		{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f},
		{1.0f, 1.0f, 1.0f}));
	cases.push_back(MakeCase(
		{100000000.0f, -100000000.0f, 1024.0f},
		{100001024.0f, -99998976.0f, 2048.0f},
		{0.0f, 0.0f, 0.0f, 1.0f}, {-100000000.0f, 100000000.0f, -1024.0f},
		{1.0f, 1.0f, 1.0f}));
	cases.push_back(MakeCase(
		{-1000.01f, -2000.02f, -3000.03f}, {1000.01f, 2000.02f, 3000.03f},
		{0.0f, 0.0f, 0.0f, 1.0f}, {1.0e6f, -1.0e6f, 3.0e5f},
		{1.0f, 1.0f, 1.0f}));
	cases.push_back(MakeCase(
		{7.0f, -4.0f, 9.0f}, {7.0f, -4.0f, 9.0f},
		{0.38268343f, 0.0f, 0.0f, 0.9238795f}, {12.0f, -8.0f, 4.0f},
		{-2.0f, 0.5f, -3.0f}));
	for (std::size_t i = 0; i != 4096; ++i)
	{
		const float cx = coordinate(rng);
		const float cy = coordinate(rng);
		const float cz = coordinate(rng);
		const float ex = i % 17 == 0 ? 0.0f : extent(rng);
		const float ey = i % 19 == 0 ? 0.0f : extent(rng);
		const float ez = i % 23 == 0 ? 0.0f : extent(rng);
		const float minX = cx - ex;
		const float minY = cy - ey;
		const float minZ = cz - ez;
		const float maxX = cx + ex;
		const float maxY = cy + ey;
		const float maxZ = cz + ez;

		float qx = quaternion(rng);
		float qy = quaternion(rng);
		float qz = quaternion(rng);
		float qw = quaternion(rng);
		const float qLength = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
		qx /= qLength;
		qy /= qLength;
		qz /= qLength;
		qw /= qLength;

		const float sx = (i % 3 == 0 ? -1.0f : 1.0f) * scaleMagnitude(rng);
		const float sy = (i % 5 == 0 ? -1.0f : 1.0f) * scaleMagnitude(rng);
		const float sz = (i % 7 == 0 ? -1.0f : 1.0f) * scaleMagnitude(rng);

		Case value;
		const float translationX = coordinate(rng);
		const float translationY = coordinate(rng);
		const float translationZ = coordinate(rng);
		value.transformFloat.Rotation.V.v[0] = qx;
		value.transformFloat.Rotation.V.v[1] = qy;
		value.transformFloat.Rotation.V.v[2] = qz;
		value.transformFloat.Rotation.V.v[3] = qw;
		value.transform.Rotation.V[0] = static_cast<double>(qx);
		value.transform.Rotation.V[1] = static_cast<double>(qy);
		value.transform.Rotation.V[2] = static_cast<double>(qz);
		value.transform.Rotation.V[3] = static_cast<double>(qw);
		value.transformFloat.Translation.V.v[0] = translationX;
		value.transformFloat.Translation.V.v[1] = translationY;
		value.transformFloat.Translation.V.v[2] = translationZ;
		value.transformFloat.Translation.V.v[3] = 0.0f;
		value.transform.Translation.V[0] = static_cast<double>(translationX);
		value.transform.Translation.V[1] = static_cast<double>(translationY);
		value.transform.Translation.V[2] = static_cast<double>(translationZ);
		value.transform.Translation.V[3] = 0.0;
		value.transformFloat.Scale3D.V.v[0] = sx;
		value.transformFloat.Scale3D.V.v[1] = sy;
		value.transformFloat.Scale3D.V.v[2] = sz;
		value.transformFloat.Scale3D.V.v[3] = 0.0f;
		value.transform.Scale3D.V[0] = static_cast<double>(sx);
		value.transform.Scale3D.V[1] = static_cast<double>(sy);
		value.transform.Scale3D.V[2] = static_cast<double>(sz);
		value.transform.Scale3D.V[3] = 0.0;
		value.min.V[0] = static_cast<double>(minX);
		value.min.V[1] = static_cast<double>(minY);
		value.min.V[2] = static_cast<double>(minZ);
		value.max.V[0] = static_cast<double>(maxX);
		value.max.V[1] = static_cast<double>(maxY);
		value.max.V[2] = static_cast<double>(maxZ);
		value.minFloat.V[0] = minX;
		value.minFloat.V[1] = minY;
		value.minFloat.V[2] = minZ;
		value.maxFloat.V[0] = maxX;
		value.maxFloat.V[1] = maxY;
		value.maxFloat.V[2] = maxZ;
		cases.push_back(value);
	}
	return cases;
}
}

int main()
{
	const std::vector<Case> cases = MakeCases();
	const ErrorStats doubleStats = Compare(cases, Path::Double);
	const ErrorStats rawStats = Compare(cases, Path::RawFloat);
	const ErrorStats conservativeStats = Compare(cases, Path::Conservative);
	const ErrorStats mixedStats = Compare(cases, Path::Mixed);
	const std::size_t mixedMismatches = CountMixedMismatches(cases);
	TimingBuffers buffers = MakeTimingBuffers(cases.size());
	std::vector<double> floatSamples;
	std::vector<double> doubleSamples;
	std::vector<double> conservativeSamples;
	floatSamples.reserve(12);
	doubleSamples.reserve(12);
	conservativeSamples.reserve(12);

	const std::array<std::array<Path, 3>, 6> orders = {{
		{Path::Double, Path::RawFloat, Path::Conservative},
		{Path::Double, Path::Conservative, Path::RawFloat},
		{Path::RawFloat, Path::Double, Path::Conservative},
		{Path::RawFloat, Path::Conservative, Path::Double},
		{Path::Conservative, Path::Double, Path::RawFloat},
		{Path::Conservative, Path::RawFloat, Path::Double}}};
	for (int round = 0; round != 12; ++round)
	{
		const auto& order = orders[round % orders.size()];
		std::array<double, 3> sample{};
		for (int i = 0; i != 3; ++i)
		{
			sample[i] = RunTimed(cases, order[i], 200, buffers);
		}
		for (int i = 0; i != 3; ++i)
		{
			switch (order[i])
			{
			case Path::Double: doubleSamples.push_back(sample[i]); break;
			case Path::RawFloat: floatSamples.push_back(sample[i]); break;
			case Path::Conservative: conservativeSamples.push_back(sample[i]); break;
			case Path::Mixed: break;
			}
		}
	}
	std::printf(
		"timing_rounds=12 median_raw_float_ns_per_box=%.3f median_conservative_ns_per_box=%.3f median_double_ns_per_box=%.3f\n",
		Median(floatSamples), Median(conservativeSamples), Median(doubleSamples));

	std::printf(
		"double max_abs=%.17g max_relative=%.17g inward_count=%zu max_inward=%.17g error_case=%zu inward_case=%zu invalid_count=%zu\n",
		doubleStats.maxAbs, doubleStats.maxRelative, doubleStats.inwardCount,
		doubleStats.maxInward, doubleStats.maxErrorCase, doubleStats.maxInwardCase,
		doubleStats.invalidCount);
	std::printf(
		"raw_float max_abs=%.17g max_relative=%.17g inward_count=%zu max_inward=%.17g outward_count=%zu max_outward=%.17g error_case=%zu inward_case=%zu invalid_count=%zu\n",
		rawStats.maxAbs, rawStats.maxRelative, rawStats.inwardCount,
		rawStats.maxInward, rawStats.outwardCount, rawStats.maxOutward,
		rawStats.maxErrorCase, rawStats.maxInwardCase, rawStats.invalidCount);
	std::printf(
		"conservative max_abs=%.17g max_relative=%.17g inward_count=%zu max_inward=%.17g outward_count=%zu max_outward=%.17g error_case=%zu inward_case=%zu invalid_count=%zu\n",
		conservativeStats.maxAbs, conservativeStats.maxRelative, conservativeStats.inwardCount,
		conservativeStats.maxInward, conservativeStats.outwardCount, conservativeStats.maxOutward,
		conservativeStats.maxErrorCase, conservativeStats.maxInwardCase,
		conservativeStats.invalidCount);
	std::printf(
		"mixed mode=%s cases=%zu expected=%s mismatch_components=%zu max_abs=%.17g max_relative=%.17g inward_count=%zu max_inward=%.17g outward_count=%zu max_outward=%.17g error_case=%zu inward_case=%zu invalid_count=%zu\n",
		UE_FP32_CHAOS ? "Default" : "Stock", cases.size(),
		UE_FP32_CHAOS ? "raw_float" : "stock_double_then_float", mixedMismatches,
		mixedStats.maxAbs, mixedStats.maxRelative, mixedStats.inwardCount, mixedStats.maxInward,
		mixedStats.outwardCount, mixedStats.maxOutward, mixedStats.maxErrorCase,
		mixedStats.maxInwardCase, mixedStats.invalidCount);
	const bool materialError =
		doubleStats.maxInward > 1.0e-8 ||
		doubleStats.invalidCount != 0 ||
		rawStats.invalidCount != 0 ||
		conservativeStats.invalidCount != 0 ||
		conservativeStats.inwardCount != 0 ||
		mixedStats.invalidCount != 0 ||
		mixedMismatches != 0;
	return materialError ? 2 : 0;
}
