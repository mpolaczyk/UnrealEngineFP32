Animation pose precision benchmark

This is a standalone AVX2/MSVC benchmark. It does not register with UBT and
does not modify the engine module. It compares the stock animation kernels
from the stock revision 57158df66100894d30bfab1ef1050c8ca62b4707 in
FP32-Migration.md with the current live kernels and the native FP32-pose
kernels.

The stock kernels are extracted from:
  Engine\Source\Runtime\Engine\Private\Animation\AnimationRuntime.ispc:
    BlendTransformOverwrite, BlendTransformAccumulate, LerpBoneTransforms,
    AccumulateWithAdditiveScale
  Engine\Source\Runtime\Engine\Private\Animation\BonePose.ispc:
    NormalizeRotations
The benchmark's live default and explicit native exports are compiled from
those same working-tree files.

Build and run from the UE_5.9 directory:

  powershell -ExecutionPolicy Bypass -File Engine\Source\Programs\AnimationPoseBenchmark\build.ps1

To build and run layout/numerical validation without executing timing loops:

  powershell -ExecutionPolicy Bypass -File Engine\Source\Programs\AnimationPoseBenchmark\build.ps1 -ValidationOnly

The build script generates all ISPC headers, objects, executable output, and
logs under Engine\Intermediate\AnimationPoseBenchmark. It uses the bundled
ISPC compiler with --target=avx2-i32x8 -O2 and optimized MSVC /O2 /arch:AVX2.

The benchmark validates layout, weighted overwrite and accumulate, quaternion
normalization including fallback inputs, indexed LerpBoneTransforms tails,
untouched bones, finite results, and stock/live/native numerical agreement.
Additive checks compare identity and noncommuting rotations at zero, partial
and full weights, accounting for opposite quaternion signs. The partial
reference applies the stock C++ blend-from-identity rule before composition.
Timing uses distinct prepared input poses, warmed runs, three rotating path
orders, median samples, and consumed output checksums. A separate median
measures wide/native boundary conversion for a 256-bone pose.
These timing runs execute only in the default mode, not with -ValidationOnly.

The live files are compiled directly once each. They must provide the
unsuffixed default exports and the side-by-side native exports:
  BlendTransformOverwrite3f
  BlendTransformAccumulate3f
  LerpBoneTransforms3f
  NormalizeRotations3f
  AccumulateWithAdditiveScale3f

The engine Git history must contain the stock revision above. The script uses
Visual Studio 2022 Community at its default installation path. Timings cover
the ISPC kernels, not the C++ pose wrapper, animation decoding or gameplay.
