

#include <metal_stdlib>

#define ANGLE_ALWAYS_INLINE __attribute__((always_inline))

ANGLE_ALWAYS_INLINE int ANGLE_int_clamp(int value, int minValue, int maxValue)
{
    return ((value < minValue) ?  minValue : ((value > maxValue) ? maxValue : value));
};

#define ANGLE_SAMPLE_COMPARE_GRADIENT_INDEX   0
#define ANGLE_RASTERIZATION_DISCARD_INDEX     1
#define ANGLE_MULTISAMPLED_RENDERING_INDEX    2
#define ANGLE_DEPTH_WRITE_ENABLED_INDEX       3
#define ANGLE_EMULATE_ALPHA_TO_COVERAGE_INDEX 4
#define ANGLE_WRITE_HELPER_SAMPLE_MASK_INDEX  5

constant bool ANGLEUseSampleCompareGradient [[function_constant(ANGLE_SAMPLE_COMPARE_GRADIENT_INDEX)]];
constant bool ANGLERasterizerDisabled       [[function_constant(ANGLE_RASTERIZATION_DISCARD_INDEX)]];
constant bool ANGLEMultisampledRendering    [[function_constant(ANGLE_MULTISAMPLED_RENDERING_INDEX)]];
constant bool ANGLEDepthWriteEnabled        [[function_constant(ANGLE_DEPTH_WRITE_ENABLED_INDEX)]];
constant bool ANGLEEmulateAlphaToCoverage   [[function_constant(ANGLE_EMULATE_ALPHA_TO_COVERAGE_INDEX)]];
constant bool ANGLEWriteHelperSampleMask    [[function_constant(ANGLE_WRITE_HELPER_SAMPLE_MASK_INDEX)]];

#define ANGLE_ALPHA0

constant bool ANGLESampleMaskWriteEnabled = ANGLEMultisampledRendering;
#pragma clang diagnostic ignored "-Wunused-value"
struct ANGLEDepthRangeParams
{
  float ANGLE_near;
  float ANGLE_far;
  float ANGLE_diff;
};

struct ANGLEUniformBlock
{
  metal::float2 ANGLE_depthRange;
  uint32_t ANGLE_renderArea;
  uint32_t ANGLE_flipXY;
  uint32_t ANGLE_misc;
  int ANGLE_baseInstance;
  metal::uint2 ANGLE_acbBufferOffsets;
  metal::int4 ANGLE_xfbBufferOffsets;
  int ANGLE_xfbVerticesPerInstance;
  uint32_t ANGLE_coverageMask;
  metal::uint2 ANGLE_unused;
};

struct ANGLE_FragmentOut
{
  metal::float4 _uc [[color(0)]];
  uint32_t ANGLE_metal_SampleMask [[sample_mask, function_constant(ANGLESampleMaskWriteEnabled)]];
};

struct ANGLE_FragmentIn
{
  metal::float2 _uu;
};

metal::float4 ANGLE_sbca(float ANGLE_sbcb)
{
  metal::float4 ANGLE_sbcc = metal::float4(ANGLE_sbcb, ANGLE_sbcb, ANGLE_sbcb, ANGLE_sbcb);
  return ANGLE_sbcc;;
}

float _usd(metal::float2 _up, metal::float2 _ub, float _ur)
{
  metal::float2 ANGLE_sbcd = metal::abs(_up);
  metal::float2 ANGLE_sbce = (ANGLE_sbcd - _ub);
  metal::float2 _uq = (ANGLE_sbce + _ur);
  bool ANGLE_sbd0 = (_uq.x > _uq.y);
  if (ANGLE_sbd0)
  {
    float ANGLE_sbd1 = (_uq.x - _ur);
    return ANGLE_sbd1;;
  } else {}
  metal::float2 ANGLE_sbd2 = metal::max(_uq, 0.0f);
  float ANGLE_sbd3 = metal::length(ANGLE_sbd2);
  float ANGLE_sbd4 = (ANGLE_sbd3 - _ur);
  return ANGLE_sbd4;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn)
{
  metal::float2 ANGLE_sbd5 = (ANGLE_fragmentIn._uu - 0.5f);
  float _ud = _usd(ANGLE_sbd5, metal::float2(0.400000006f, 0.400000006f), 0.100000001f);
  float ANGLE_sbd7 = metal::smoothstep(0.0f, 0.00999999978f, _ud);
  ANGLE_fragmentOut._uc = ANGLE_sbca(ANGLE_sbd7);
}

fragment ANGLE_FragmentOut main0(ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]])
{
  ANGLE_FragmentOut ANGLE_fragmentOut;
  {
    ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn);
    if (ANGLEMultisampledRendering)
    {
      ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
    } else {}
  }
  return ANGLE_fragmentOut;;
}

