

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

struct _uB
{
  metal::array<metal::float4, 4> _uk;
  metal::float4x4 _um;
};

struct ANGLE_UniformBuffer
{
  constant _uB * _ub[[id(0)]];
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

metal::float2 ANGLE_sbd0(float ANGLE_sbd1, float ANGLE_sbd2)
{
  metal::float2 ANGLE_sbd3 = metal::float2(ANGLE_sbd1, ANGLE_sbd2);
  return ANGLE_sbd3;;
}

metal::float2 ANGLE_sbcd(float ANGLE_sbce, float ANGLE_sbcf)
{
  metal::float2 ANGLE_sbd4 = metal::float2(ANGLE_sbce, ANGLE_sbcf);
  return ANGLE_sbd4;;
}

void ANGLE__0_main(constant ANGLE_UniformBuffer & ANGLE_uniformBuffer, thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn)
{
  int ANGLE_sbd5 = int(ANGLE_fragmentIn._uu.x);
  int ANGLE_sbd6 = (ANGLE_sbd5 & 3);
  ANGLE_fragmentOut._uc = ((*ANGLE_uniformBuffer._ub)._um * (*ANGLE_uniformBuffer._ub)._uk[ANGLE_int_clamp(ANGLE_sbd6, 0, 3)]);
}

fragment ANGLE_FragmentOut main0(constant ANGLE_UniformBuffer & ANGLE_uniformBuffer [[buffer(25)]], ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::float4 gl_FragCoord [[position]])
{
  ANGLE_InvocationFragmentGlobals ANGLE_invocationFragmentGlobals;
  ANGLE_invocationFragmentGlobals.gl_FragCoord = gl_FragCoord;
  {
    ANGLE_FragmentOut ANGLE_fragmentOut;
    {
      ANGLE_NonConstGlobals ANGLE_nonConstGlobals;
      {
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord = ANGLE_invocationFragmentGlobals.gl_FragCoord;
        uint32_t ANGLE_sbd8 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbd9 = float(ANGLE_sbd8);
        uint32_t ANGLE_sbda = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbdb = float(ANGLE_sbda);
        metal::float2 ANGLE_sbdc = ANGLE_sbcd(ANGLE_sbd9, ANGLE_sbdb);
        metal::float2 ANGLE_sbdd = (ANGLE_sbdc * 0.5f);
        metal::float2 ANGLE_sbde = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbdd);
        metal::float4 ANGLE_sbdf = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        metal::float2 ANGLE_sbe0 = (ANGLE_sbde * ANGLE_sbdf.xy);
        uint32_t ANGLE_sbe1 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
        float ANGLE_sbe2 = float(ANGLE_sbe1);
        uint32_t ANGLE_sbe3 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
        float ANGLE_sbe4 = float(ANGLE_sbe3);
        metal::float2 ANGLE_sbe5 = ANGLE_sbd0(ANGLE_sbe2, ANGLE_sbe4);
        metal::float2 ANGLE_sbe6 = (ANGLE_sbe5 * 0.5f);
        ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbe0 + ANGLE_sbe6);
        ANGLE__0_main(ANGLE_uniformBuffer, ANGLE_fragmentOut, ANGLE_fragmentIn);
        if (ANGLEMultisampledRendering)
        {
          ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
          if (ANGLEEmulateAlphaToCoverage)
          {
            uint32_t ANGLE_sbe8 = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
            uint32_t ANGLE_sbe9 = (ANGLE_sbe8 & 1u);
            bool ANGLE_sbea = bool(ANGLE_sbe9);
            if (ANGLE_sbea)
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
              uint32_t ANGLE_sbed = metal::get_num_samples();
              switch (ANGLE_sbed)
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

