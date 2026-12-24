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

Build from the UE_5.9 directory in an MSVC x64 developer environment:

  powershell -ExecutionPolicy Bypass -File Engine\Source\Programs\ChaosAABBBenchmark\build.ps1

This selects Default (FORCE=1, ANIMATION=1, CHAOS=1, CORE_MATH=0).
Run the resulting executable:

  Engine\Intermediate\ChaosAABBBenchmark\ChaosAABBBenchmark.exe

For Stock (all four switches 0), build and run separately:

  powershell -ExecutionPolicy Bypass -File Engine\Source\Programs\ChaosAABBBenchmark\build.ps1 -Mode Stock
  Engine\Intermediate\ChaosAABBBenchmark\Stock\ChaosAABBBenchmark.exe

The script passes the same four definitions to C++ and ISPC and keeps Stock
products separate. Do not run an executable after its build failed.

The build script generates AABB_ispc.h and the ISPC object from the installed
Chaos AABB.ispc, then links only the benchmark source and generated object.
Generated products are kept under Engine\Intermediate\ChaosAABBBenchmark.
Outside the timed loop, mixed bounds are checked on all cases and components.
In Default they must equal raw FP32 for the same float-representable inputs.
In Stock they must equal the double bounds export converted to float, matching
the frozen Stock mixed arithmetic for float bounds. Mixed and raw errors and
containment are reported separately against the double eight-corner reference.

Exit codes:
  * 0: all outputs finite and ordered, double inward error is at most 1e-8,
    and the conservative path has zero inward components.
  * 2: mixed/reference mismatch, invalid/unordered output, double threshold violation, or any
    conservative inward component. Raw FP32 and mixed inward/outward errors are
    diagnostic and are always reported. The targeted cases are identity,
    cancellation, large translation, and degenerate bounds.
