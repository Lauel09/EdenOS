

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

metal::float4 ANGLE_sbcd(float ANGLE_sbce)
{
  metal::float4 ANGLE_sbd7 = metal::float4(ANGLE_sbce, ANGLE_sbce, ANGLE_sbce, ANGLE_sbce);
  return ANGLE_sbd7;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, constant ANGLE_UserUniforms & ANGLE_userUniforms, thread ANGLE_NonConstGlobals & ANGLE_nonConstGlobals)
{
  uint32_t ANGLE_sbd8 = uint32_t(ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.x);
  uint32_t ANGLE_sbd9 = (ANGLE_sbd8 * 2654435761u);
  uint32_t _uh = (ANGLE_userUniforms._uk ^ ANGLE_sbd9);
  uint32_t ANGLE_sbdb = (_uh >> 16);
  uint32_t ANGLE_sbdc = (_uh << 3);
  _uh = (ANGLE_sbdb | ANGLE_sbdc);
  uint32_t ANGLE_sbde = (_uh & 255u);
  float ANGLE_sbdf = float(ANGLE_sbde);
  float ANGLE_sbe0 = (ANGLE_sbdf / 255.0f);
  ANGLE_fragmentOut._uc = ANGLE_sbcd(ANGLE_sbe0);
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
        uint32_t ANGLE_sbe2 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbe3 = float(ANGLE_sbe2);
        uint32_t ANGLE_sbe4 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbe5 = float(ANGLE_sbe4);
        metal::float2 ANGLE_sbe6 = ANGLE_sbcf(ANGLE_sbe3, ANGLE_sbe5);
        metal::float2 ANGLE_sbe7 = (ANGLE_sbe6 * 0.5f);
        metal::float2 ANGLE_sbe8 = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbe7);
        metal::float4 ANGLE_sbe9 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbea = (ANGLE_sbe8 * ANGLE_sbe9.xy);
        uint32_t ANGLE_sbeb = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbec = float(ANGLE_sbeb);
        uint32_t ANGLE_sbed = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbee = float(ANGLE_sbed);
        metal::float2 ANGLE_sbef = ANGLE_sbd2(ANGLE_sbec, ANGLE_sbee);
        metal::float2 ANGLE_sbf0 = (ANGLE_sbef * 0.5f);
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbea + ANGLE_sbf0);
        ANGLE__0_main(ANGLE_fragmentOut, ANGLE_userUniforms, ANGLE_nonConstGlobals);
        if (ANGLEMultisampledRendering)
        {
          ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
          if (ANGLEEmulateAlphaToCoverage)
          {
            uint32_t ANGLE_sbf2 = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
            uint32_t ANGLE_sbf3 = (ANGLE_sbf2 & 1u);
            bool ANGLE_sbf4 = bool(ANGLE_sbf3);
            if (ANGLE_sbf4)
            {
              int ANGLE_sbc6 = gl_FragCoord.x;
              int ANGLE_sbc7 = gl_FragCoord.y;
              ANGLE_sbc6 <<= 1;
              ANGLE_sbc7 &= 1;
              ANGLE_sbc6 -= ANGLE_sbc7;
              ANGLE_sbc6 &= 3;
              float ANGLE_sbc9 = metal::saturate(ANGLE_ALPHA0);
              ANGLE_sbc9 *= 510.0f;
              int ANGLE_sbca = int(ANGLE_sbc9);
              uint32_t ANGLE_sbf7 = metal::get_num_samples();
              switch (ANGLE_sbf7)
              {
                case 2:
                  ANGLE_sbc6 <<= 6;
                  ANGLE_sbca += 225;
                  ANGLE_sbca -= ANGLE_sbc6;
                  ANGLE_sbca >>= 8;
                  ANGLE_sbca *= 3;
                  ANGLE_sbca >>= 1;
                  break;
                case 4:
                  ANGLE_sbc6 <<= 5;
                  ANGLE_sbca += 113;
                  ANGLE_sbca -= ANGLE_sbc6;
                  ANGLE_sbca >>= 7;
                  ANGLE_sbca <<= 2;
                  ANGLE_sbca = (1030416 >> ANGLE_sbca);
                  break;
                case 8:
                  ANGLE_sbc6 <<= 4;
                  ANGLE_sbca += 57;
                  ANGLE_sbca -= ANGLE_sbc6;
                  ANGLE_sbca >>= 6;
                  ANGLE_sbca = (4294967295u << ANGLE_sbca);
                  ANGLE_sbca = (~ANGLE_sbca);
                  break;
              }
              ANGLE_fragmentOut.ANGLE_metal_SampleMask &= ANGLE_sbca;
            } else {}
          } else {}
        } else {}
      }
    }
    return ANGLE_fragmentOut;;
  }
}

