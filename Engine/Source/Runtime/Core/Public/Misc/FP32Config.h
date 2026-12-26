// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

// Validates that a switch value is 0 or 1.
#define UE_FP32_CONFIG_VALID_0 1
// Validates that a switch value is 0 or 1.
#define UE_FP32_CONFIG_VALID_1 1
// Joins macro prefixes and switch values for validation.
#define UE_FP32_CONFIG_JOIN_IMPL(A, B) A##B
// Builds the validation macro name for a switch value.
#define UE_FP32_CONFIG_JOIN(A, B) UE_FP32_CONFIG_JOIN_IMPL(A, B)
// Expands to a validation marker for the supplied switch value.
#define UE_FP32_CONFIG_IS_VALID(Value) UE_FP32_CONFIG_JOIN(UE_FP32_CONFIG_VALID_, Value)

#ifndef UE_FORCE_FP32
// Master migration switch. 1 enables native FP32 paths, 0 selects stock paths.
#define UE_FORCE_FP32 1
#endif

#if !UE_FP32_CONFIG_IS_VALID(UE_FORCE_FP32)
#error "UE_FORCE_FP32 must be 0 or 1"
#endif

#ifndef UE_FP32_ANIMATION
// Animation native-pose switch. Explicitly enabled for the S49 combined checkpoint.
#define UE_FP32_ANIMATION 1
#endif

#if !UE_FP32_CONFIG_IS_VALID(UE_FP32_ANIMATION)
#error "UE_FP32_ANIMATION must be 0 or 1"
#endif

#ifndef UE_FP32_CHAOS
// Chaos migration switch. Explicitly enabled for the S49 combined checkpoint.
#define UE_FP32_CHAOS 1
#endif

#if !UE_FP32_CONFIG_IS_VALID(UE_FP32_CHAOS)
#error "UE_FP32_CHAOS must be 0 or 1"
#endif

#ifndef UE_FP32_CHAOS_REAL
// Selects float storage and operations for Chaos when enabled.
#define UE_FP32_CHAOS_REAL 1
#endif

#if !UE_FP32_CONFIG_IS_VALID(UE_FP32_CHAOS_REAL)
#error "UE_FP32_CHAOS_REAL must be 0 or 1"
#endif

#if UE_FORCE_FP32 == 0
#if UE_FP32_ANIMATION != 0
#error "UE_FP32_ANIMATION cannot be enabled when UE_FORCE_FP32 is 0"
#endif
#if UE_FP32_CHAOS != 0
#error "UE_FP32_CHAOS cannot be enabled when UE_FORCE_FP32 is 0"
#endif
#if UE_FP32_CHAOS_REAL != 0
#error "UE_FP32_CHAOS_REAL cannot be enabled when UE_FORCE_FP32 is 0"
#endif
#endif

#if UE_FP32_CHAOS_REAL == 1 && UE_FP32_CHAOS != 1
#error "UE_FP32_CHAOS_REAL=1 requires UE_FP32_CHAOS=1"
#endif

#ifndef UE_FP32_CORE_MATH
// Core math remains double for S49; this switch must stay 0.
#define UE_FP32_CORE_MATH 0
#endif

#if !UE_FP32_CONFIG_IS_VALID(UE_FP32_CORE_MATH) || UE_FP32_CORE_MATH != 0
#error "UE_FP32_CORE_MATH must remain 0 during the FP32 migration"
#endif

#undef UE_FP32_CONFIG_IS_VALID
#undef UE_FP32_CONFIG_JOIN
#undef UE_FP32_CONFIG_JOIN_IMPL
#undef UE_FP32_CONFIG_VALID_0
#undef UE_FP32_CONFIG_VALID_1
