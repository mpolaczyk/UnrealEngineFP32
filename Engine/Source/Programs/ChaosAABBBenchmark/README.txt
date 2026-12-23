Chaos AABB precision microbenchmark

This is a standalone benchmark. It does not register with UBT and does not
modify the engine module.

Prerequisites:
  * Optimized MSVC x64 environment (for example, run from a VS developer prompt).
  * Engine\Source\ThirdParty\Intel\ISPC\bin\Windows\ispc.exe
  * The AABB.ispc export TransformedAABBFloat with this signature:
      void TransformedAABBFloat(const FTransform3f&, const FVector3f&,
          const FVector3f&, FVector3f&, FVector3f&);

Build from the UE_5.9 directory:

  powershell -ExecutionPolicy Bypass -File Engine\Source\Programs\ChaosAABBBenchmark\build.ps1

Run:

  Engine\Intermediate\ChaosAABBBenchmark\ChaosAABBBenchmark.exe

The build script generates AABB_ispc.h and the ISPC object from the installed
Chaos AABB.ispc, then links only the benchmark source and generated object.
Generated products are kept under Engine\Intermediate\ChaosAABBBenchmark.

Exit codes:
  * 0: all outputs finite and ordered; no material inward bounds.
  * 2: invalid/unordered output or material inward bounds. All inward bounds
    are still reported. Material thresholds are 1e-8 for double and 1e-5
    for float absolute units.
