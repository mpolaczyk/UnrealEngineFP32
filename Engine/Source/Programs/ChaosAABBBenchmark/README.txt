Chaos AABB precision microbenchmark

This is a standalone benchmark. It does not register with UBT and does not
modify the engine module.

Prerequisites:
  * Optimized MSVC x64 environment (for example, run from a VS developer prompt).
  * Engine\Source\ThirdParty\Intel\ISPC\bin\Windows\ispc.exe
  * The AABB.ispc exports TransformedAABBFloat and
    TransformedAABBFloatConservative with this signature:
      void TransformedAABBFloat(const FTransform3f&, const FVector3f&,
          const FVector3f&, FVector3f&, FVector3f&);

Build from the UE_5.9 directory:

  powershell -ExecutionPolicy Bypass -File Engine\Source\Programs\ChaosAABBBenchmark\build.ps1

Run:

  Engine\Intermediate\ChaosAABBBenchmark\ChaosAABBBenchmark.exe

The build script generates AABB_ispc.h and the ISPC object from the installed
Chaos AABB.ispc, then links only the benchmark source and generated object.
Generated products are kept under Engine\Intermediate\ChaosAABBBenchmark.
Outside the timed loop, the mixed engine entry point must match raw FP32
on all axes for the same float-representable transform inputs.

Exit codes:
  * 0: all outputs finite and ordered, double inward error is at most 1e-8,
    and the conservative path has zero inward components.
  * 2: mixed/raw mismatch, invalid/unordered output, double threshold violation, or any
    conservative inward component. Raw FP32 inward/outward errors are
    diagnostic and are always reported. The targeted cases are identity,
    cancellation, large translation, and degenerate bounds.
