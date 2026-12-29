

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
template <typename T>
struct ANGLE_TextureEnv
{
    thread T *texture;
    thread metal::sampler *sampler;
};

template <typename T>
ANGLE_ALWAYS_INLINE auto ANGLE_texelFetch(
    thread ANGLE_TextureEnv<metal::texture2d<T>> &env,
    metal::int2 const coord,
    int const level)
{
    return env.texture->read(uint2(coord), uint32_t(level));
}

template <typename T>
ANGLE_ALWAYS_INLINE auto ANGLE_textureLod(
    thread ANGLE_TextureEnv<metal::texture2d<T>> &env,
    metal::float2 const coord,
    float const level)
{
    return env.texture->sample(*env.sampler, coord, metal::level(level));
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

metal::float2 ANGLE_sbcf(float ANGLE_sbd0, float ANGLE_sbd1)
{
  metal::float2 ANGLE_sbd2 = metal::float2(ANGLE_sbd0, ANGLE_sbd1);
  return ANGLE_sbd2;;
}

metal::float2 ANGLE_sbcc(float ANGLE_sbcd, float ANGLE_sbce)
{
  metal::float2 ANGLE_sbd3 = metal::float2(ANGLE_sbcd, ANGLE_sbce);
  return ANGLE_sbd3;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn, thread ANGLE_TextureEnvs & ANGLE_textureEnvs)
{
  metal::int2 ANGLE_sbd4 = metal::int2(ANGLE_fragmentIn._uu);
  metal::float4 ANGLE_sbd5 = ANGLE_texelFetch(ANGLE_textureEnvs._us, ANGLE_sbd4, 0);
  metal::float4 ANGLE_sbd6 = ANGLE_textureLod(ANGLE_textureEnvs._us, ANGLE_fragmentIn._uu, 1.0f);
  ANGLE_fragmentOut._uc = (ANGLE_sbd5 + ANGLE_sbd6);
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
          ANGLE_nonConstGlobals.ANGLE_flippedFragCoord = ANGLE_invocationFragmentGlobals.gl_FragCoord;
          uint32_t ANGLE_sbd8 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
          float ANGLE_sbd9 = float(ANGLE_sbd8);
          uint32_t ANGLE_sbda = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
          float ANGLE_sbdb = float(ANGLE_sbda);
          metal::float2 ANGLE_sbdc = ANGLE_sbcc(ANGLE_sbd9, ANGLE_sbdb);
          metal::float2 ANGLE_sbdd = (ANGLE_sbdc * 0.5f);
          metal::float2 ANGLE_sbde = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbdd);
          metal::float4 ANGLE_sbdf = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
          metal::float2 ANGLE_sbe0 = (ANGLE_sbde * ANGLE_sbdf.xy);
          uint32_t ANGLE_sbe1 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
          float ANGLE_sbe2 = float(ANGLE_sbe1);
          uint32_t ANGLE_sbe3 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
          float ANGLE_sbe4 = float(ANGLE_sbe3);
          metal::float2 ANGLE_sbe5 = ANGLE_sbcf(ANGLE_sbe2, ANGLE_sbe4);
          metal::float2 ANGLE_sbe6 = (ANGLE_sbe5 * 0.5f);
          ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbe0 + ANGLE_sbe6);
          ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn, ANGLE_textureEnvs);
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
                int ANGLE_sbc5 = gl_FragCoord.x;
                int ANGLE_sbc6 = gl_FragCoord.y;
                ANGLE_sbc5 <<= 1;
                ANGLE_sbc6 &= 1;
                ANGLE_sbc5 -= ANGLE_sbc6;
                ANGLE_sbc5 &= 3;
                float ANGLE_sbc8 = metal::saturate(ANGLE_ALPHA0);
                ANGLE_sbc8 *= 510.0f;
                int ANGLE_sbc9 = int(ANGLE_sbc8);
                uint32_t ANGLE_sbed = metal::get_num_samples();
                switch (ANGLE_sbed)
                {
                  case 2:
                    ANGLE_sbc5 <<= 6;
                    ANGLE_sbc9 += 225;
                    ANGLE_sbc9 -= ANGLE_sbc5;
                    ANGLE_sbc9 >>= 8;
                    ANGLE_sbc9 *= 3;
                    ANGLE_sbc9 >>= 1;
                    break;
                  case 4:
                    ANGLE_sbc5 <<= 5;
                    ANGLE_sbc9 += 113;
                    ANGLE_sbc9 -= ANGLE_sbc5;
                    ANGLE_sbc9 >>= 7;
                    ANGLE_sbc9 <<= 2;
                    ANGLE_sbc9 = (1030416 >> ANGLE_sbc9);
                    break;
                  case 8:
                    ANGLE_sbc5 <<= 4;
                    ANGLE_sbc9 += 57;
                    ANGLE_sbc9 -= ANGLE_sbc5;
                    ANGLE_sbc9 >>= 6;
                    ANGLE_sbc9 = (4294967295u << ANGLE_sbc9);
                    ANGLE_sbc9 = (~ANGLE_sbc9);
                    break;
                }
                ANGLE_fragmentOut.ANGLE_metal_SampleMask &= ANGLE_sbc9;
              } else {}
            } else {}
          } else {}
        }
      }
    }
    return ANGLE_fragmentOut;;
  }
}

