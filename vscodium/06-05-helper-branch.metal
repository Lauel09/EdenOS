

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

struct ANGLE_FragmentOut
{
  metal::float4 _uc [[color(0)]];
  uint32_t ANGLE_metal_SampleMask [[sample_mask, function_constant(ANGLESampleMaskWriteEnabled)]];
};

struct ANGLE_FragmentIn
{
  metal::float2 _uu;
};

metal::float2 ANGLE_sbd6(float ANGLE_sbd7, float ANGLE_sbd8)
{
  metal::float2 ANGLE_sbd9 = metal::float2(ANGLE_sbd7, ANGLE_sbd8);
  return ANGLE_sbd9;;
}

metal::float2 ANGLE_sbd3(float ANGLE_sbd4, float ANGLE_sbd5)
{
  metal::float2 ANGLE_sbda = metal::float2(ANGLE_sbd4, ANGLE_sbd5);
  return ANGLE_sbda;;
}

metal::float4 ANGLE_sbd1(float ANGLE_sbd2)
{
  metal::float4 ANGLE_sbdb = metal::float4(ANGLE_sbd2, ANGLE_sbd2, ANGLE_sbd2, ANGLE_sbd2);
  return ANGLE_sbdb;;
}

float _usd(metal::float2 _up, metal::float2 _ub, float _ur)
{
  metal::float2 ANGLE_sbdc = metal::abs(_up);
  metal::float2 ANGLE_sbdd = (ANGLE_sbdc - _ub);
  metal::float2 _uq = (ANGLE_sbdd + _ur);
  bool ANGLE_sbdf = (_uq.x > _uq.y);
  if (ANGLE_sbdf)
  {
    float ANGLE_sbe0 = (_uq.x - _ur);
    return ANGLE_sbe0;;
  } else {}
  metal::float2 ANGLE_sbe1 = metal::max(_uq, 0.0f);
  float ANGLE_sbe2 = metal::length(ANGLE_sbe1);
  float ANGLE_sbe3 = (ANGLE_sbe2 - _ur);
  return ANGLE_sbe3;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn)
{
  metal::float2 ANGLE_sbe4 = (ANGLE_fragmentIn._uu - 0.5f);
  float _ud = _usd(ANGLE_sbe4, metal::float2(0.400000006f, 0.400000006f), 0.100000001f);
  float ANGLE_sbe6 = metal::smoothstep(0.0f, 0.00999999978f, _ud);
  ANGLE_fragmentOut._uc = ANGLE_sbd1(ANGLE_sbe6);
}

fragment ANGLE_FragmentOut main0(ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::float4 gl_FragCoord [[position]])
{
  ANGLE_InvocationFragmentGlobals ANGLE_invocationFragmentGlobals;
  ANGLE_invocationFragmentGlobals.gl_FragCoord = gl_FragCoord;
  {
    ANGLE_FragmentOut ANGLE_fragmentOut;
    {
      ANGLE_NonConstGlobals ANGLE_nonConstGlobals;
      {
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord = ANGLE_invocationFragmentGlobals.gl_FragCoord;
        uint32_t ANGLE_sbe8 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbe9 = float(ANGLE_sbe8);
        uint32_t ANGLE_sbea = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbeb = float(ANGLE_sbea);
        metal::float2 ANGLE_sbec = ANGLE_sbd3(ANGLE_sbe9, ANGLE_sbeb);
        metal::float2 ANGLE_sbed = (ANGLE_sbec * 0.5f);
        metal::float2 ANGLE_sbee = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbed);
        metal::float4 ANGLE_sbef = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbf0 = (ANGLE_sbee * ANGLE_sbef.xy);
        uint32_t ANGLE_sbf1 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbf2 = float(ANGLE_sbf1);
        uint32_t ANGLE_sbf3 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbf4 = float(ANGLE_sbf3);
        metal::float2 ANGLE_sbf5 = ANGLE_sbd6(ANGLE_sbf2, ANGLE_sbf4);
        metal::float2 ANGLE_sbf6 = (ANGLE_sbf5 * 0.5f);
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbf0 + ANGLE_sbf6);
        ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn);
        if (ANGLEMultisampledRendering)
        {
          ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
          if (ANGLEEmulateAlphaToCoverage)
          {
            uint32_t ANGLE_sbf8 = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
            uint32_t ANGLE_sbf9 = (ANGLE_sbf8 & 1u);
            bool ANGLE_sbfa = bool(ANGLE_sbf9);
            if (ANGLE_sbfa)
            {
              int ANGLE_sbca = gl_FragCoord.x;
              int ANGLE_sbcb = gl_FragCoord.y;
              ANGLE_sbca <<= 1;
              ANGLE_sbcb &= 1;
              ANGLE_sbca -= ANGLE_sbcb;
              ANGLE_sbca &= 3;
              float ANGLE_sbcd = metal::saturate(ANGLE_ALPHA0);
              ANGLE_sbcd *= 510.0f;
              int ANGLE_sbce = int(ANGLE_sbcd);
              uint32_t ANGLE_sbfd = metal::get_num_samples();
              switch (ANGLE_sbfd)
              {
                case 2:
                  ANGLE_sbca <<= 6;
                  ANGLE_sbce += 225;
                  ANGLE_sbce -= ANGLE_sbca;
                  ANGLE_sbce >>= 8;
                  ANGLE_sbce *= 3;
                  ANGLE_sbce >>= 1;
                  break;
                case 4:
                  ANGLE_sbca <<= 5;
                  ANGLE_sbce += 113;
                  ANGLE_sbce -= ANGLE_sbca;
                  ANGLE_sbce >>= 7;
                  ANGLE_sbce <<= 2;
                  ANGLE_sbce = (1030416 >> ANGLE_sbce);
                  break;
                case 8:
                  ANGLE_sbca <<= 4;
                  ANGLE_sbce += 57;
                  ANGLE_sbce -= ANGLE_sbca;
                  ANGLE_sbce >>= 6;
                  ANGLE_sbce = (4294967295u << ANGLE_sbce);
                  ANGLE_sbce = (~ANGLE_sbce);
                  break;
              }
              ANGLE_fragmentOut.ANGLE_metal_SampleMask &= ANGLE_sbce;
            } else {}
          } else {}
        } else {}
      }
    }
    return ANGLE_fragmentOut;;
  }
}

