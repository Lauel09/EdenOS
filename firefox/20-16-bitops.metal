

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
ANGLE_ALWAYS_INLINE X ANGLE_ftoi(Y y)
{
    Y min = Y(metal::numeric_limits<X>::min());
    Y max = Y(metal::numeric_limits<X>::max()) * Y(1.0f - 0x1.0p-24f);
    return X(metal::clamp(y, min, max));
}

template <typename X, typename Y>
ANGLE_ALWAYS_INLINE X ANGLE_rshift(X x, Y y)
{
    return x >> (y & Y(31));
}

template <typename X, typename Y>
ANGLE_ALWAYS_INLINE X ANGLE_ulshift(X x, Y y)
{
    return x << (y & Y(31));
}

struct ANGLE_InvocationFragmentGlobals
{
  metal::float4 gl_FragCoord [[position]];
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

struct ANGLE_UserUniforms
{
  uint32_t _uk;
};

struct ANGLE_FragmentOut
{
  metal::float4 _uc [[color(0)]];
  uint32_t ANGLE_metal_SampleMask [[sample_mask, function_constant(ANGLESampleMaskWriteEnabled)]];
};

metal::float2 ANGLE_sbcc(float ANGLE_sbcd, float ANGLE_sbce)
{
  metal::float2 ANGLE_sbcf = metal::float2(ANGLE_sbcd, ANGLE_sbce);
  return ANGLE_sbcf;;
}

metal::float2 ANGLE_sbc9(float ANGLE_sbca, float ANGLE_sbcb)
{
  metal::float2 ANGLE_sbd0 = metal::float2(ANGLE_sbca, ANGLE_sbcb);
  return ANGLE_sbd0;;
}

metal::float4 ANGLE_sbc7(float ANGLE_sbc8)
{
  metal::float4 ANGLE_sbd1 = metal::float4(ANGLE_sbc8, ANGLE_sbc8, ANGLE_sbc8, ANGLE_sbc8);
  return ANGLE_sbd1;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, constant ANGLE_UserUniforms & ANGLE_userUniforms, thread ANGLE_NonConstGlobals & ANGLE_nonConstGlobals)
{
  uint32_t ANGLE_sbd2 = ANGLE_ftoi<uint32_t>(ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.x);
  uint32_t ANGLE_sbd3 = (ANGLE_sbd2 * 2654435761u);
  uint32_t _uh = (ANGLE_userUniforms._uk ^ ANGLE_sbd3);
  uint32_t ANGLE_sbd5 = ANGLE_rshift(_uh, 16);
  uint32_t ANGLE_sbd6 = ANGLE_ulshift(_uh, 3);
  _uh = (ANGLE_sbd5 | ANGLE_sbd6);
  uint32_t ANGLE_sbd8 = (_uh & 255u);
  float ANGLE_sbd9 = float(ANGLE_sbd8);
  float ANGLE_sbda = (ANGLE_sbd9 / 255.0f);
  ANGLE_fragmentOut._uc = ANGLE_sbc7(ANGLE_sbda);
}

fragment ANGLE_FragmentOut main0(constant ANGLE_UserUniforms & ANGLE_userUniforms [[buffer(19)]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::float4 gl_FragCoord [[position]])
{
  ANGLE_InvocationFragmentGlobals ANGLE_invocationFragmentGlobals;
  ANGLE_invocationFragmentGlobals.gl_FragCoord = gl_FragCoord;
  {
    ANGLE_FragmentOut ANGLE_fragmentOut;
    {
      ANGLE_NonConstGlobals ANGLE_nonConstGlobals;
      {
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord = ANGLE_invocationFragmentGlobals.gl_FragCoord;
        uint32_t ANGLE_sbdc = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbdd = float(ANGLE_sbdc);
        uint32_t ANGLE_sbde = ANGLE_rshift(ANGLE_angleUniforms.ANGLE_renderArea, 16u);
        float ANGLE_sbdf = float(ANGLE_sbde);
        metal::float2 ANGLE_sbe0 = ANGLE_sbc9(ANGLE_sbdd, ANGLE_sbdf);
        metal::float2 ANGLE_sbe1 = (ANGLE_sbe0 * 0.5f);
        metal::float2 ANGLE_sbe2 = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbe1);
        metal::float4 ANGLE_sbe3 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbe4 = (ANGLE_sbe2 * ANGLE_sbe3.xy);
        uint32_t ANGLE_sbe5 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbe6 = float(ANGLE_sbe5);
        uint32_t ANGLE_sbe7 = ANGLE_rshift(ANGLE_angleUniforms.ANGLE_renderArea, 16u);
        float ANGLE_sbe8 = float(ANGLE_sbe7);
        metal::float2 ANGLE_sbe9 = ANGLE_sbcc(ANGLE_sbe6, ANGLE_sbe8);
        metal::float2 ANGLE_sbea = (ANGLE_sbe9 * 0.5f);
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbe4 + ANGLE_sbea);
        ANGLE__0_main(ANGLE_fragmentOut, ANGLE_userUniforms, ANGLE_nonConstGlobals);
        if (ANGLEMultisampledRendering)
        {
          ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
        } else {}
      }
    }
    return ANGLE_fragmentOut;;
  }
}

