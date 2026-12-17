# Accelerate

- Framework source: `Frameworks/Accelerate`; installs to `/System/Library/Frameworks/Accelerate.framework/Versions/A`.
- Headers: `Accelerate.h` umbrella plus `vDSP.h`, `vImage.h`, `cblas.h` (prototypes match the macOS SDK ABI).
- vDSP: `vDSP_vadd`, `vDSP_vmul`, `vDSP_vsmul`, `vDSP_vsadd`, `vDSP_dotpr`, `vDSP_meanv`, `vDSP_maxv`, `vDSP_minv`, `vDSP_vclr`, `vDSP_vfill` (float, strided).
- vImage: `vImagePremultiplyData_RGBA8888`, `vImageUnpremultiplyData_RGBA8888`, `vImageScale_ARGB8888` (high-quality path = separable Lanczos3 with widened support on downscale, edge clamp; default path = bilinear).
- cblas: `cblas_sgemm`, `cblas_dgemm` for row/column major with optional transposition; plain C.
- Numerics vs the macOS frameworks (`tools/tests/F176-corevideo-accelerate`): vDSP, premultiply/unpremultiply and cblas exact; scaling within 8 LSB down / 1 LSB up, mean error below 2 LSB (gate tolerance for 8-bit pixels is 8).
- Not implemented: LAPACK, vForce, vBigNum, BNNS, simd headers, sparse solvers and the rest of the Accelerate surface.
