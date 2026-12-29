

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
  int _um;
};

struct ANGLE_FragmentOut
{
  metal::float4 _uc [[color(0)]];
  uint32_t ANGLE_metal_SampleMask [[sample_mask, function_constant(ANGLESampleMaskWriteEnabled)]];
};

struct _uS
{
  metal::float4 _ua;
  float _ub;
};

metal::float2 ANGLE_sbd5(float ANGLE_sbd6, float ANGLE_sbd7)
{
  metal::float2 ANGLE_sbd8 = metal::float2(ANGLE_sbd6, ANGLE_sbd7);
  return ANGLE_sbd8;;
}

metal::float2 ANGLE_sbd2(float ANGLE_sbd3, float ANGLE_sbd4)
{
  metal::float2 ANGLE_sbd9 = metal::float2(ANGLE_sbd3, ANGLE_sbd4);
  return ANGLE_sbd9;;
}

_uS _uf(int _uk)
{
  _uS _us = _uS{metal::float4(0.0f, 0.0f, 0.0f, 0.0f), 0.0f};
  _us._ua = metal::float4(0.0f, 0.0f, 0.0f, 0.0f);
  _us._ub = 1.0f;
  switch (_uk)
  {
    case 0:
      _us._ua = metal::float4(1.0f, 1.0f, 1.0f, 1.0f);
      break;
    case 1:
      _us._ua.x = 0.5f;
      break;
    default:

      _us._ub = 0.0f;
      break;
  }
  return _us;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, constant ANGLE_UserUniforms & ANGLE_userUniforms)
{
  _uS _us = _uf(ANGLE_userUniforms._um);
  ANGLE_fragmentOut._uc = (_us._ua * _us._ub);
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
        uint32_t ANGLE_sbdd = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbde = float(ANGLE_sbdd);
        uint32_t ANGLE_sbdf = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbe0 = float(ANGLE_sbdf);
        metal::float2 ANGLE_sbe1 = ANGLE_sbd2(ANGLE_sbde, ANGLE_sbe0);
        metal::float2 ANGLE_sbe2 = (ANGLE_sbe1 * 0.5f);
        metal::float2 ANGLE_sbe3 = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbe2);
        metal::float4 ANGLE_sbe4 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbe5 = (ANGLE_sbe3 * ANGLE_sbe4.xy);
        uint32_t ANGLE_sbe6 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbe7 = float(ANGLE_sbe6);
        uint32_t ANGLE_sbe8 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbe9 = float(ANGLE_sbe8);
        metal::float2 ANGLE_sbea = ANGLE_sbd5(ANGLE_sbe7, ANGLE_sbe9);
        metal::float2 ANGLE_sbeb = (ANGLE_sbea * 0.5f);
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbe5 + ANGLE_sbeb);
        ANGLE__0_main(ANGLE_fragmentOut, ANGLE_userUniforms);
        if (ANGLEMultisampledRendering)
        {
          ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
          if (ANGLEEmulateAlphaToCoverage)
          {
            uint32_t ANGLE_sbed = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
            uint32_t ANGLE_sbee = (ANGLE_sbed & 1u);
            bool ANGLE_sbef = bool(ANGLE_sbee);
            if (ANGLE_sbef)
            {
              int ANGLE_sbcb = gl_FragCoord.x;
              int ANGLE_sbcc = gl_FragCoord.y;
              ANGLE_sbcb <<= 1;
              ANGLE_sbcc &= 1;
              ANGLE_sbcb -= ANGLE_sbcc;
              ANGLE_sbcb &= 3;
              float ANGLE_sbce = metal::saturate(ANGLE_ALPHA0);
              ANGLE_sbce *= 510.0f;
              int ANGLE_sbcf = int(ANGLE_sbce);
              uint32_t ANGLE_sbf2 = metal::get_num_samples();
              switch (ANGLE_sbf2)
              {
                case 2:
                  ANGLE_sbcb <<= 6;
                  ANGLE_sbcf += 225;
                  ANGLE_sbcf -= ANGLE_sbcb;
                  ANGLE_sbcf >>= 8;
                  ANGLE_sbcf *= 3;
                  ANGLE_sbcf >>= 1;
                  break;
                case 4:
                  ANGLE_sbcb <<= 5;
                  ANGLE_sbcf += 113;
                  ANGLE_sbcf -= ANGLE_sbcb;
                  ANGLE_sbcf >>= 7;
                  ANGLE_sbcf <<= 2;
                  ANGLE_sbcf = (1030416 >> ANGLE_sbcf);
                  break;
                case 8:
                  ANGLE_sbcb <<= 4;
                  ANGLE_sbcf += 57;
                  ANGLE_sbcf -= ANGLE_sbcb;
                  ANGLE_sbcf >>= 6;
                  ANGLE_sbcf = (4294967295u << ANGLE_sbcf);
                  ANGLE_sbcf = (~ANGLE_sbcf);
                  break;
              }
              ANGLE_fragmentOut.ANGLE_metal_SampleMask &= ANGLE_sbcf;
            } else {}
          } else {}
        } else {}
      }
    }
    return ANGLE_fragmentOut;;
  }
}

