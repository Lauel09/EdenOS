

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

#define ANGLE_ALPHA0 ANGLE_fragmentOut._uc.a

constant bool ANGLESampleMaskWriteEnabled = ANGLEMultisampledRendering;
#pragma clang diagnostic ignored "-Wunused-value"
struct ANGLE_InvocationFragmentGlobals
{
  metal::float2 gl_PointCoord;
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
  metal::float2 ANGLE_flippedPointCoord;
};

struct ANGLE_FragmentOut
{
  metal::float4 _uc [[color(0)]];
  uint32_t ANGLE_metal_SampleMask [[sample_mask, function_constant(ANGLESampleMaskWriteEnabled)]];
};

metal::float2 ANGLE_sbd2(float ANGLE_sbd3, float ANGLE_sbd4)
{
  metal::float2 ANGLE_sbd5 = metal::float2(ANGLE_sbd3, ANGLE_sbd4);
  return ANGLE_sbd5;;
}

metal::float2 ANGLE_sbcf(float ANGLE_sbd0, float ANGLE_sbd1)
{
  metal::float2 ANGLE_sbd6 = metal::float2(ANGLE_sbd0, ANGLE_sbd1);
  return ANGLE_sbd6;;
}

metal::float4 ANGLE_sbcb(metal::float2 ANGLE_sbcc, float ANGLE_sbcd, float ANGLE_sbce)
{
  metal::float4 ANGLE_sbd7 = metal::float4(ANGLE_sbcc.x, ANGLE_sbcc.y, ANGLE_sbcd, ANGLE_sbce);
  return ANGLE_sbd7;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_NonConstGlobals & ANGLE_nonConstGlobals)
{
  ANGLE_fragmentOut._uc = ANGLE_sbcb(ANGLE_nonConstGlobals.ANGLE_flippedPointCoord, 0.0f, 1.0f);
}

fragment ANGLE_FragmentOut main0(constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::float2 gl_PointCoord [[point_coord]], metal::float4 gl_FragCoord [[position]])
{
  ANGLE_InvocationFragmentGlobals ANGLE_invocationFragmentGlobals;
  ANGLE_invocationFragmentGlobals.gl_PointCoord = gl_PointCoord;
  ANGLE_invocationFragmentGlobals.gl_FragCoord = gl_FragCoord;
  {
    ANGLE_FragmentOut ANGLE_fragmentOut;
    {
      ANGLE_NonConstGlobals ANGLE_nonConstGlobals;
      {
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord = ANGLE_invocationFragmentGlobals.gl_FragCoord;
        uint32_t ANGLE_sbd9 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbda = float(ANGLE_sbd9);
        uint32_t ANGLE_sbdb = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbdc = float(ANGLE_sbdb);
        metal::float2 ANGLE_sbdd = ANGLE_sbcf(ANGLE_sbda, ANGLE_sbdc);
        metal::float2 ANGLE_sbde = (ANGLE_sbdd * 0.5f);
        metal::float2 ANGLE_sbdf = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbde);
        metal::float4 ANGLE_sbe0 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbe1 = (ANGLE_sbdf * ANGLE_sbe0.xy);
        uint32_t ANGLE_sbe2 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbe3 = float(ANGLE_sbe2);
        uint32_t ANGLE_sbe4 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbe5 = float(ANGLE_sbe4);
        metal::float2 ANGLE_sbe6 = ANGLE_sbd2(ANGLE_sbe3, ANGLE_sbe5);
        metal::float2 ANGLE_sbe7 = (ANGLE_sbe6 * 0.5f);
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbe1 + ANGLE_sbe7);
        ANGLE_nonConstGlobals.ANGLE_flippedPointCoord = ANGLE_invocationFragmentGlobals.gl_PointCoord;
        metal::float2 ANGLE_sbe9 = (ANGLE_invocationFragmentGlobals.gl_PointCoord.xy - 0.5f);
        metal::float4 ANGLE_sbea = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbeb = (ANGLE_sbea.xy * metal::float2(1.0f, -1.0f));
        metal::float2 ANGLE_sbec = (ANGLE_sbe9 * ANGLE_sbeb);
        ANGLE_nonConstGlobals.ANGLE_flippedPointCoord.xy = (ANGLE_sbec + 0.5f);
        ANGLE__0_main(ANGLE_fragmentOut, ANGLE_nonConstGlobals);
        if (ANGLEMultisampledRendering)
        {
          ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
          if (ANGLEEmulateAlphaToCoverage)
          {
            uint32_t ANGLE_sbee = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
            uint32_t ANGLE_sbef = (ANGLE_sbee & 1u);
            bool ANGLE_sbf0 = bool(ANGLE_sbef);
            if (ANGLE_sbf0)
            {
              int ANGLE_sbc4 = gl_FragCoord.x;
              int ANGLE_sbc5 = gl_FragCoord.y;
              ANGLE_sbc4 <<= 1;
              ANGLE_sbc5 &= 1;
              ANGLE_sbc4 -= ANGLE_sbc5;
              ANGLE_sbc4 &= 3;
              float ANGLE_sbc7 = metal::saturate(ANGLE_ALPHA0);
              ANGLE_sbc7 *= 510.0f;
              int ANGLE_sbc8 = int(ANGLE_sbc7);
              uint32_t ANGLE_sbf3 = metal::get_num_samples();
              switch (ANGLE_sbf3)
              {
                case 2:
                  ANGLE_sbc4 <<= 6;
                  ANGLE_sbc8 += 225;
                  ANGLE_sbc8 -= ANGLE_sbc4;
                  ANGLE_sbc8 >>= 8;
                  ANGLE_sbc8 *= 3;
                  ANGLE_sbc8 >>= 1;
                  break;
                case 4:
                  ANGLE_sbc4 <<= 5;
                  ANGLE_sbc8 += 113;
                  ANGLE_sbc8 -= ANGLE_sbc4;
                  ANGLE_sbc8 >>= 7;
                  ANGLE_sbc8 <<= 2;
                  ANGLE_sbc8 = (1030416 >> ANGLE_sbc8);
                  break;
                case 8:
                  ANGLE_sbc4 <<= 4;
                  ANGLE_sbc8 += 57;
                  ANGLE_sbc8 -= ANGLE_sbc4;
                  ANGLE_sbc8 >>= 6;
                  ANGLE_sbc8 = (4294967295u << ANGLE_sbc8);
                  ANGLE_sbc8 = (~ANGLE_sbc8);
                  break;
              }
              ANGLE_fragmentOut.ANGLE_metal_SampleMask &= ANGLE_sbc8;
            } else {}
          } else {}
        } else {}
      }
    }
    return ANGLE_fragmentOut;;
  }
}

