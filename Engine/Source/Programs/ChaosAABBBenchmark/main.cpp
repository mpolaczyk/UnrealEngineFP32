#include "AABB_ispc.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>

namespace
{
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
	std::size_t inwardCount = 0;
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

ErrorStats Compare(const std::vector<Case>& cases, bool floatPath)
{
	ErrorStats stats;
	for (std::size_t i = 0; i < cases.size(); ++i)
	{
		const Case& input = cases[i];
		const Boundsd reference = Reference(input);
		Vec3d actualMin{};
		Vec3d actualMax{};

		if (floatPath)
		{
			ispc::FVector3f outMin{}, outMax{};
			ispc::TransformedAABBFloat(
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
			if (inward > 0.0)
			{
				++stats.inwardCount;
				if (inward > stats.maxInward)
				{
					stats.maxInward = inward;
					stats.maxInwardCase = i;
				}
			}
		}
	}
	return stats;
}

volatile double gSink = 0.0;

struct TimingBuffers
{
	std::vector<ispc::FVector> doubleMin;
	std::vector<ispc::FVector> doubleMax;
	std::vector<ispc::FVector3f> floatMin;
	std::vector<ispc::FVector3f> floatMax;
};

TimingBuffers MakeTimingBuffers(std::size_t count)
{
	return {
		std::vector<ispc::FVector>(count),
		std::vector<ispc::FVector>(count),
		std::vector<ispc::FVector3f>(count),
		std::vector<ispc::FVector3f>(count)};
}

double RunTimed(
	const std::vector<Case>& cases,
	bool floatPath,
	std::size_t repetitions,
	TimingBuffers& buffers)
{
	const std::size_t count = cases.size();
	for (std::size_t i = 0; i != count; ++i)
	{
		if (floatPath)
		{
			ispc::TransformedAABBFloat(
				cases[i].transformFloat, cases[i].minFloat, cases[i].maxFloat,
				buffers.floatMin[i], buffers.floatMax[i]);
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
			if (floatPath)
			{
				ispc::TransformedAABBFloat(
					cases[i].transformFloat, cases[i].minFloat, cases[i].maxFloat,
					buffers.floatMin[i], buffers.floatMax[i]);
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
	if (floatPath)
	{
		for (std::size_t i = 0; i != count; ++i)
		{
			checksum += buffers.floatMin[i].V[0] + buffers.floatMin[i].V[1] +
				buffers.floatMin[i].V[2] + buffers.floatMax[i].V[0] +
				buffers.floatMax[i].V[1] + buffers.floatMax[i].V[2];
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

std::vector<Case> MakeCases()
{
	std::mt19937 rng(0xAABB59u);
	std::uniform_real_distribution<float> coordinate(-10000.0f, 10000.0f);
	std::uniform_real_distribution<float> extent(0.0f, 5000.0f);
	std::uniform_real_distribution<float> scaleMagnitude(0.01f, 8.0f);
	std::uniform_real_distribution<float> quaternion(-1.0f, 1.0f);

	std::vector<Case> cases;
	cases.reserve(4096);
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
	const ErrorStats doubleStats = Compare(cases, false);
	const ErrorStats floatStats = Compare(cases, true);
	TimingBuffers buffers = MakeTimingBuffers(cases.size());
	std::vector<double> floatSamples;
	std::vector<double> doubleSamples;
	floatSamples.reserve(12);
	doubleSamples.reserve(12);

	for (int pair = 0; pair != 12; ++pair)
	{
		const bool floatFirst = pair % 2 == 0;
		const double first = RunTimed(cases, floatFirst, 200, buffers);
		const double second = RunTimed(cases, !floatFirst, 200, buffers);
		if (floatFirst)
		{
			floatSamples.push_back(first);
			doubleSamples.push_back(second);
		}
		else
		{
			doubleSamples.push_back(first);
			floatSamples.push_back(second);
		}
	}
	std::printf("timing_pairs=12 median_float_ns_per_box=%.3f median_double_ns_per_box=%.3f\n",
		Median(floatSamples), Median(doubleSamples));

	std::printf(
		"double max_abs=%.17g max_relative=%.17g inward_count=%zu max_inward=%.17g error_case=%zu inward_case=%zu invalid_count=%zu\n",
		doubleStats.maxAbs, doubleStats.maxRelative, doubleStats.inwardCount,
		doubleStats.maxInward, doubleStats.maxErrorCase, doubleStats.maxInwardCase,
		doubleStats.invalidCount);
	std::printf(
		"float  max_abs=%.17g max_relative=%.17g inward_count=%zu max_inward=%.17g error_case=%zu inward_case=%zu invalid_count=%zu\n",
		floatStats.maxAbs, floatStats.maxRelative, floatStats.inwardCount,
		floatStats.maxInward, floatStats.maxErrorCase, floatStats.maxInwardCase,
		floatStats.invalidCount);
	const bool materialError =
		doubleStats.maxInward > 1.0e-8 || floatStats.maxInward > 1.0e-5;
	return (!materialError && doubleStats.invalidCount == 0 && floatStats.invalidCount == 0) ? 0 : 2;
}
