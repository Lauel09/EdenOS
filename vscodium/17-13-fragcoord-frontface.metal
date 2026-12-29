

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

metal::float2 ANGLE_sbce(float ANGLE_sbcf, float ANGLE_sbd0)
{
  metal::float2 ANGLE_sbd1 = metal::float2(ANGLE_sbcf, ANGLE_sbd0);
  return ANGLE_sbd1;;
}

metal::float2 ANGLE_sbcb(float ANGLE_sbcc, float ANGLE_sbcd)
{
  metal::float2 ANGLE_sbd2 = metal::float2(ANGLE_sbcc, ANGLE_sbcd);
  return ANGLE_sbd2;;
}

void ANGLE__0_main(thread ANGLE_InvocationFragmentGlobals & ANGLE_invocationFragmentGlobals, thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_NonConstGlobals & ANGLE_nonConstGlobals)
{
  metal::float4 ANGLE_sbd4;
  if (ANGLE_invocationFragmentGlobals.gl_FrontFacing)
  {
    ANGLE_sbd4 = (ANGLE_nonConstGlobals.ANGLE_flippedFragCoord / 64.0f);
  }
  else
  {
    ANGLE_sbd4 = metal::float4(0.0f, 0.0f, 0.0f, 0.0f);
  }
  ANGLE_fragmentOut._uc = ANGLE_sbd4;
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
        uint32_t ANGLE_sbd5 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbd6 = float(ANGLE_sbd5);
        uint32_t ANGLE_sbd7 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbd8 = float(ANGLE_sbd7);
        metal::float2 ANGLE_sbd9 = ANGLE_sbcb(ANGLE_sbd6, ANGLE_sbd8);
        metal::float2 ANGLE_sbda = (ANGLE_sbd9 * 0.5f);
        metal::float2 ANGLE_sbdb = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbda);
        metal::float4 ANGLE_sbdc = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbdd = (ANGLE_sbdb * ANGLE_sbdc.xy);
        uint32_t ANGLE_sbde = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbdf = float(ANGLE_sbde);
        uint32_t ANGLE_sbe0 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbe1 = float(ANGLE_sbe0);
        metal::float2 ANGLE_sbe2 = ANGLE_sbce(ANGLE_sbdf, ANGLE_sbe1);
        metal::float2 ANGLE_sbe3 = (ANGLE_sbe2 * 0.5f);
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbdd + ANGLE_sbe3);
        ANGLE__0_main(ANGLE_invocationFragmentGlobals, ANGLE_fragmentOut, ANGLE_nonConstGlobals);
        if (ANGLEMultisampledRendering)
        {
          ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
          if (ANGLEEmulateAlphaToCoverage)
          {
            uint32_t ANGLE_sbe5 = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
            uint32_t ANGLE_sbe6 = (ANGLE_sbe5 & 1u);
            bool ANGLE_sbe7 = bool(ANGLE_sbe6);
            if (ANGLE_sbe7)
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
              uint32_t ANGLE_sbea = metal::get_num_samples();
              switch (ANGLE_sbea)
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

