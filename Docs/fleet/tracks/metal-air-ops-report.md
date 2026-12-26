# Metal AIR-operation corpus report (APP-SHARED-METAL-3 slice 13)

Gate: `tools/tests/HB-METAL-air-ops-gate.sh` (host-first + arm64 HVF + amd64 cross-build).
Test: `tools/tests/apitests/metal/air_ops_test.m` compiles each shared MSL kernel separately with
`newLibraryWithSource:`, then builds a compute pipeline for its entry point.

## Passing corpus (host + arm64 guest, identical kernel set)

- `buf_copy` — device float4 load/store and grid coordinates.
- `buf_fma` — buffer arithmetic, constant reference parameter, bounds guard.
- `buf_math` — vector transcendental/rounding/clamp/mix/step/smoothstep and reductions.
- `tex_sample` — `texture2d.sample`, sampler binding, `get_width`/`get_height`.

Guest summary: `AIR_OPS functions=4 pipelines=4 fails=0` (`../build/evidence/metal-air-ops-arm64.log`),
host summary the same, amd64 probe build + `verify-bin.sh` PASS.

## Filed translator gaps (kernels that did not lower on EdenOS yet)

First full corpus attempt on arm64 produced `AIR_OPS functions=12 pipelines=0 fails=12`:

- Texture `read`/`write`/`gather` and non-2D/non-sample texture parameters are left as MSL
  identifiers in generated GLSL (`copy_tex`, `sample_tex` with `gather`, `depth_tex`,
  `array_cube_tex`, `ms_buffer_tex`, `rw_tex`).
- SIMD group reductions/shuffles (`simd_sum`, `simd_broadcast`, ...) have no GLSL mapping
  (`reduce_simd`, `lanes_simd`).
- `atomic_uint`/`atomic_int` and `threadgroup`/`threadgroup_barrier` lowering is missing
  (`atomic_ops`).
- Integer bit ops and conversions (`popcount`, `clz`, `ctz`, `reverse_bits`, `mulhi`, `rotate`,
  `extract_bits`, `insert_bits`, `as_type`, packed half/int forms) are unmapped (`math_int`).
- Pack/unpack helpers (`pack_float_to_unorm4x8`, `pack_float_to_snorm2x16`) and `fabs`/`rsqrt`
  names are unmapped; host accepts them, our GLSL lowering does not.

These are real gaps in `Frameworks/Metal/MTLShaderCompiler.m` / `Libraries/VulkanMetal/msl_to_spirv.cpp`
to close in follow-up Metal slices; the gate corpus currently covers the supported subset.
