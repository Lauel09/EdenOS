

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
template <typename X, typename Y>
ANGLE_ALWAYS_INLINE X ANGLE_rshift(X x, Y y)
{
    return x >> (y & Y(31));
}

struct ANGLE_InvocationFragmentGlobals
{
  metal::float4 gl_FragCoord [[position]];
  bool gl_FrontFacing;
};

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

struct ANGLE_NonConstGlobals
{
  metal::float4 ANGLE_flippedFragCoord;
};

struct ANGLE_FragmentOut
{
  metal::float4 _uc [[color(0)]];
  uint32_t ANGLE_metal_SampleMask [[sample_mask, function_constant(ANGLESampleMaskWriteEnabled)]];
};

metal::float2 ANGLE_sbc8(float ANGLE_sbc9, float ANGLE_sbca)
{
  metal::float2 ANGLE_sbcb = metal::float2(ANGLE_sbc9, ANGLE_sbca);
  return ANGLE_sbcb;;
}

metal::float2 ANGLE_sbc5(float ANGLE_sbc6, float ANGLE_sbc7)
{
  metal::float2 ANGLE_sbcc = metal::float2(ANGLE_sbc6, ANGLE_sbc7);
  return ANGLE_sbcc;;
}

void ANGLE__0_main(thread ANGLE_InvocationFragmentGlobals & ANGLE_invocationFragmentGlobals, thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_NonConstGlobals & ANGLE_nonConstGlobals)
{
  metal::float4 ANGLE_sbce;
  if (ANGLE_invocationFragmentGlobals.gl_FrontFacing)
  {
    ANGLE_sbce = (ANGLE_nonConstGlobals.ANGLE_flippedFragCoord / 64.0f);
  }
  else
  {
    ANGLE_sbce = metal::float4(0.0f, 0.0f, 0.0f, 0.0f);
  }
  ANGLE_fragmentOut._uc = ANGLE_sbce;
}

fragment ANGLE_FragmentOut main0(constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::float4 gl_FragCoord [[position]], bool gl_FrontFacing [[front_facing]])
{
  ANGLE_InvocationFragmentGlobals ANGLE_invocationFragmentGlobals;
  ANGLE_invocationFragmentGlobals.gl_FragCoord = gl_FragCoord;
  ANGLE_invocationFragmentGlobals.gl_FrontFacing = gl_FrontFacing;
  {
    ANGLE_FragmentOut ANGLE_fragmentOut;
    {
      ANGLE_NonConstGlobals ANGLE_nonConstGlobals;
      {
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord = ANGLE_invocationFragmentGlobals.gl_FragCoord;
        uint32_t ANGLE_sbcf = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbd0 = float(ANGLE_sbcf);
        uint32_t ANGLE_sbd1 = ANGLE_rshift(ANGLE_angleUniforms.ANGLE_renderArea, 16u);
        float ANGLE_sbd2 = float(ANGLE_sbd1);
        metal::float2 ANGLE_sbd3 = ANGLE_sbc5(ANGLE_sbd0, ANGLE_sbd2);
        metal::float2 ANGLE_sbd4 = (ANGLE_sbd3 * 0.5f);
        metal::float2 ANGLE_sbd5 = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbd4);
        metal::float4 ANGLE_sbd6 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbd7 = (ANGLE_sbd5 * ANGLE_sbd6.xy);
        uint32_t ANGLE_sbd8 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbd9 = float(ANGLE_sbd8);
        uint32_t ANGLE_sbda = ANGLE_rshift(ANGLE_angleUniforms.ANGLE_renderArea, 16u);
        float ANGLE_sbdb = float(ANGLE_sbda);
        metal::float2 ANGLE_sbdc = ANGLE_sbc8(ANGLE_sbd9, ANGLE_sbdb);
        metal::float2 ANGLE_sbdd = (ANGLE_sbdc * 0.5f);
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbd7 + ANGLE_sbdd);
        ANGLE__0_main(ANGLE_invocationFragmentGlobals, ANGLE_fragmentOut, ANGLE_nonConstGlobals);
        if (ANGLEMultisampledRendering)
        {
          ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
        } else {}
      }
    }
    return ANGLE_fragmentOut;;
  }
}

