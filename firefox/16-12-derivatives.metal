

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

constant bool ANGLESampleMaskWriteEnabled = ANGLEMultisampledRendering || ANGLEWriteHelperSampleMask;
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

metal::float4 ANGLE_sbc5(metal::float2 ANGLE_sbc6, float ANGLE_sbc7, float ANGLE_sbc8)
{
  metal::float4 ANGLE_sbc9 = metal::float4(ANGLE_sbc6.x, ANGLE_sbc6.y, ANGLE_sbc7, ANGLE_sbc8);
  return ANGLE_sbc9;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn, constant ANGLEUniformBlock & ANGLE_angleUniforms)
{
  metal::float2 ANGLE_sbca = metal::fwidth(ANGLE_fragmentIn._uu);
  float ANGLE_sbcb = metal::dfdx(ANGLE_fragmentIn._uu.x);
  uint32_t ANGLE_sbcc = (ANGLE_angleUniforms.ANGLE_misc & 1u);
  bool ANGLE_sbcd = bool(ANGLE_sbcc);
  bool ANGLE_sbce = (!ANGLE_sbcd);
  float ANGLE_sbcf = float(ANGLE_sbce);
  metal::float4 ANGLE_sbd0 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
  float ANGLE_sbd1 = (ANGLE_sbcf * ANGLE_sbd0.x);
  float ANGLE_sbd2 = (ANGLE_sbcb * ANGLE_sbd1);
  float ANGLE_sbd3 = metal::dfdy(ANGLE_fragmentIn._uu.x);
  uint32_t ANGLE_sbd4 = (ANGLE_angleUniforms.ANGLE_misc & 1u);
  bool ANGLE_sbd5 = bool(ANGLE_sbd4);
  float ANGLE_sbd6 = float(ANGLE_sbd5);
  metal::float4 ANGLE_sbd7 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
  float ANGLE_sbd8 = (ANGLE_sbd6 * ANGLE_sbd7.y);
  float ANGLE_sbd9 = (ANGLE_sbd3 * ANGLE_sbd8);
  float ANGLE_sbda = (ANGLE_sbd2 + ANGLE_sbd9);
  ANGLE_fragmentOut._uc = ANGLE_sbc5(ANGLE_sbca, ANGLE_sbda, 1.0f);
}

fragment ANGLE_FragmentOut main0(ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]])
{
  ANGLE_FragmentOut ANGLE_fragmentOut;
  {
    if (ANGLEWriteHelperSampleMask)
    {
      ANGLE_fragmentOut.ANGLE_metal_SampleMask = 4294967295u;
    } else {}
    ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn, ANGLE_angleUniforms);
    if (ANGLEMultisampledRendering)
    {
      ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
    } else {}
  }
  return ANGLE_fragmentOut;;
}

