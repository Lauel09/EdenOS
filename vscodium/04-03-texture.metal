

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

constant bool ANGLESampleMaskWriteEnabled = ANGLEMultisampledRendering || ANGLEWriteHelperSampleMask;
#pragma clang diagnostic ignored "-Wunused-value"
template <typename T>
struct ANGLE_TextureEnv
{
    thread T *texture;
    thread metal::sampler *sampler;
};

template <typename T>
ANGLE_ALWAYS_INLINE auto ANGLE_texture(
    thread ANGLE_TextureEnv<metal::texture2d<T>> &env,
    metal::float2 const coord)
{
    return env.texture->sample(*env.sampler, coord);
}

template <typename T>
ANGLE_ALWAYS_INLINE thread T * ANGLE_addressof(thread T &ref)
{
    return &ref;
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

struct ANGLE_TextureEnvs
{
  ANGLE_TextureEnv<metal::texture2d<float>> _us;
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

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn, thread ANGLE_TextureEnvs & ANGLE_textureEnvs)
{
  ANGLE_fragmentOut._uc = ANGLE_texture(ANGLE_textureEnvs._us, ANGLE_fragmentIn._uu);
}

fragment ANGLE_FragmentOut main0(ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::texture2d<float> ANGLE__1_s_texture [[texture(0)]], metal::sampler ANGLE__2_s_sampler [[sampler(0)]], metal::float4 gl_FragCoord [[position]])
{
  ANGLE_InvocationFragmentGlobals ANGLE_invocationFragmentGlobals;
  ANGLE_invocationFragmentGlobals.gl_FragCoord = gl_FragCoord;
  {
    ANGLE_FragmentOut ANGLE_fragmentOut;
    {
      ANGLE_NonConstGlobals ANGLE_nonConstGlobals;
      {
        ANGLE_TextureEnvs ANGLE_textureEnvs;
        ANGLE_textureEnvs._us.texture = ANGLE_addressof(ANGLE__1_s_texture);
        ANGLE_textureEnvs._us.sampler = ANGLE_addressof(ANGLE__2_s_sampler);
        {
          if (ANGLEWriteHelperSampleMask)
          {
            ANGLE_fragmentOut.ANGLE_metal_SampleMask = 4294967295u;
          } else {}
          ANGLE_nonConstGlobals.ANGLE_flippedFragCoord = ANGLE_invocationFragmentGlobals.gl_FragCoord;
          uint32_t ANGLE_sbd6 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
          float ANGLE_sbd7 = float(ANGLE_sbd6);
          uint32_t ANGLE_sbd8 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
          float ANGLE_sbd9 = float(ANGLE_sbd8);
          metal::float2 ANGLE_sbda = ANGLE_sbcd(ANGLE_sbd7, ANGLE_sbd9);
          metal::float2 ANGLE_sbdb = (ANGLE_sbda * 0.5f);
          metal::float2 ANGLE_sbdc = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbdb);
          metal::float4 ANGLE_sbdd = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
          metal::float2 ANGLE_sbde = (ANGLE_sbdc * ANGLE_sbdd.xy);
          uint32_t ANGLE_sbdf = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
          float ANGLE_sbe0 = float(ANGLE_sbdf);
          uint32_t ANGLE_sbe1 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
          float ANGLE_sbe2 = float(ANGLE_sbe1);
          metal::float2 ANGLE_sbe3 = ANGLE_sbd0(ANGLE_sbe0, ANGLE_sbe2);
          metal::float2 ANGLE_sbe4 = (ANGLE_sbe3 * 0.5f);
          ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbde + ANGLE_sbe4);
          ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn, ANGLE_textureEnvs);
          if (ANGLEMultisampledRendering)
          {
            ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
            if (ANGLEEmulateAlphaToCoverage)
            {
              uint32_t ANGLE_sbe6 = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
              uint32_t ANGLE_sbe7 = (ANGLE_sbe6 & 1u);
              bool ANGLE_sbe8 = bool(ANGLE_sbe7);
              if (ANGLE_sbe8)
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
                uint32_t ANGLE_sbeb = metal::get_num_samples();
                switch (ANGLE_sbeb)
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
    }
    return ANGLE_fragmentOut;;
  }
}

