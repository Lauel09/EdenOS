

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
    thread ANGLE_TextureEnv<metal::texturecube<T>> &env,
    metal::float3 const coord)
{
    return env.texture->sample(*env.sampler, coord);
}

template <typename T>
ANGLE_ALWAYS_INLINE auto ANGLE_texture(
    thread ANGLE_TextureEnv<metal::texture2d_array<T>> &env,
    metal::float3 const coord)
{
    return env.texture->sample(*env.sampler, coord.xy, uint32_t(metal::round(coord.z)));
}

template <typename T>
ANGLE_ALWAYS_INLINE auto ANGLE_texture(
    thread ANGLE_TextureEnv<metal::texture3d<T>> &env,
    metal::float3 const coord)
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
  ANGLE_TextureEnv<metal::texturecube<float>> _ua;
  ANGLE_TextureEnv<metal::texture2d_array<float>> _ub;
  ANGLE_TextureEnv<metal::texture3d<float>> _ud;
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

metal::float2 ANGLE_sbdb(float ANGLE_sbdc, float ANGLE_sbdd)
{
  metal::float2 ANGLE_sbde = metal::float2(ANGLE_sbdc, ANGLE_sbdd);
  return ANGLE_sbde;;
}

metal::float2 ANGLE_sbd8(float ANGLE_sbd9, float ANGLE_sbda)
{
  metal::float2 ANGLE_sbdf = metal::float2(ANGLE_sbd9, ANGLE_sbda);
  return ANGLE_sbdf;;
}

metal::float3 ANGLE_sbd5(metal::float2 ANGLE_sbd6, float ANGLE_sbd7)
{
  metal::float3 ANGLE_sbe0 = metal::float3(ANGLE_sbd6.x, ANGLE_sbd6.y, ANGLE_sbd7);
  return ANGLE_sbe0;;
}

metal::float3 ANGLE_sbd2(metal::float2 ANGLE_sbd3, float ANGLE_sbd4)
{
  metal::float3 ANGLE_sbe1 = metal::float3(ANGLE_sbd3.x, ANGLE_sbd3.y, ANGLE_sbd4);
  return ANGLE_sbe1;;
}

metal::float3 ANGLE_sbcf(metal::float2 ANGLE_sbd0, float ANGLE_sbd1)
{
  metal::float3 ANGLE_sbe2 = metal::float3(ANGLE_sbd0.x, ANGLE_sbd0.y, ANGLE_sbd1);
  return ANGLE_sbe2;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn, thread ANGLE_TextureEnvs & ANGLE_textureEnvs)
{
  metal::float3 ANGLE_sbe3 = ANGLE_sbcf(ANGLE_fragmentIn._uu, 1.0f);
  metal::float4 ANGLE_sbe4 = ANGLE_texture(ANGLE_textureEnvs._ua, ANGLE_sbe3);
  metal::float3 ANGLE_sbe5 = ANGLE_sbd2(ANGLE_fragmentIn._uu, 0.0f);
  metal::float4 ANGLE_sbe6 = ANGLE_texture(ANGLE_textureEnvs._ub, ANGLE_sbe5);
  metal::float4 ANGLE_sbe7 = (ANGLE_sbe4 + ANGLE_sbe6);
  metal::float3 ANGLE_sbe8 = ANGLE_sbd5(ANGLE_fragmentIn._uu, 0.5f);
  metal::float4 ANGLE_sbe9 = ANGLE_texture(ANGLE_textureEnvs._ud, ANGLE_sbe8);
  ANGLE_fragmentOut._uc = (ANGLE_sbe7 + ANGLE_sbe9);
}

fragment ANGLE_FragmentOut main0(ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::texturecube<float> ANGLE__1_a_texture [[texture(0)]], metal::sampler ANGLE__2_a_sampler [[sampler(0)]], metal::texture2d_array<float> ANGLE__3_b_texture [[texture(1)]], metal::sampler ANGLE__4_b_sampler [[sampler(1)]], metal::texture3d<float> ANGLE__5_d_texture [[texture(2)]], metal::sampler ANGLE__6_d_sampler [[sampler(2)]], metal::float4 gl_FragCoord [[position]])
{
  ANGLE_InvocationFragmentGlobals ANGLE_invocationFragmentGlobals;
  ANGLE_invocationFragmentGlobals.gl_FragCoord = gl_FragCoord;
  {
    ANGLE_FragmentOut ANGLE_fragmentOut;
    {
      ANGLE_NonConstGlobals ANGLE_nonConstGlobals;
      {
        ANGLE_TextureEnvs ANGLE_textureEnvs;
        ANGLE_textureEnvs._ua.texture = ANGLE_addressof(ANGLE__1_a_texture);
        ANGLE_textureEnvs._ua.sampler = ANGLE_addressof(ANGLE__2_a_sampler);
        ANGLE_textureEnvs._ub.texture = ANGLE_addressof(ANGLE__3_b_texture);
        ANGLE_textureEnvs._ub.sampler = ANGLE_addressof(ANGLE__4_b_sampler);
        ANGLE_textureEnvs._ud.texture = ANGLE_addressof(ANGLE__5_d_texture);
        ANGLE_textureEnvs._ud.sampler = ANGLE_addressof(ANGLE__6_d_sampler);
        {
          if (ANGLEWriteHelperSampleMask)
          {
            ANGLE_fragmentOut.ANGLE_metal_SampleMask = 4294967295u;
          } else {}
          ANGLE_nonConstGlobals.ANGLE_flippedFragCoord = ANGLE_invocationFragmentGlobals.gl_FragCoord;
          uint32_t ANGLE_sbeb = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
          float ANGLE_sbec = float(ANGLE_sbeb);
          uint32_t ANGLE_sbed = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
          float ANGLE_sbee = float(ANGLE_sbed);
          metal::float2 ANGLE_sbef = ANGLE_sbd8(ANGLE_sbec, ANGLE_sbee);
          metal::float2 ANGLE_sbf0 = (ANGLE_sbef * 0.5f);
          metal::float2 ANGLE_sbf1 = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbf0);
          metal::float4 ANGLE_sbf2 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
          metal::float2 ANGLE_sbf3 = (ANGLE_sbf1 * ANGLE_sbf2.xy);
          uint32_t ANGLE_sbf4 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
          float ANGLE_sbf5 = float(ANGLE_sbf4);
          uint32_t ANGLE_sbf6 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
          float ANGLE_sbf7 = float(ANGLE_sbf6);
          metal::float2 ANGLE_sbf8 = ANGLE_sbdb(ANGLE_sbf5, ANGLE_sbf7);
          metal::float2 ANGLE_sbf9 = (ANGLE_sbf8 * 0.5f);
          ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbf3 + ANGLE_sbf9);
          ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn, ANGLE_textureEnvs);
          if (ANGLEMultisampledRendering)
          {
            ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
            if (ANGLEEmulateAlphaToCoverage)
            {
              uint32_t ANGLE_sbfb = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
              uint32_t ANGLE_sbfc = (ANGLE_sbfb & 1u);
              bool ANGLE_sbfd = bool(ANGLE_sbfc);
              if (ANGLE_sbfd)
              {
                int ANGLE_sbc8 = gl_FragCoord.x;
                int ANGLE_sbc9 = gl_FragCoord.y;
                ANGLE_sbc8 <<= 1;
                ANGLE_sbc9 &= 1;
                ANGLE_sbc8 -= ANGLE_sbc9;
                ANGLE_sbc8 &= 3;
                float ANGLE_sbcb = metal::saturate(ANGLE_ALPHA0);
                ANGLE_sbcb *= 510.0f;
                int ANGLE_sbcc = int(ANGLE_sbcb);
                uint32_t ANGLE_sc00 = metal::get_num_samples();
                switch (ANGLE_sc00)
                {
                  case 2:
                    ANGLE_sbc8 <<= 6;
                    ANGLE_sbcc += 225;
                    ANGLE_sbcc -= ANGLE_sbc8;
                    ANGLE_sbcc >>= 8;
                    ANGLE_sbcc *= 3;
                    ANGLE_sbcc >>= 1;
                    break;
                  case 4:
                    ANGLE_sbc8 <<= 5;
                    ANGLE_sbcc += 113;
                    ANGLE_sbcc -= ANGLE_sbc8;
                    ANGLE_sbcc >>= 7;
                    ANGLE_sbcc <<= 2;
                    ANGLE_sbcc = (1030416 >> ANGLE_sbcc);
                    break;
                  case 8:
                    ANGLE_sbc8 <<= 4;
                    ANGLE_sbcc += 57;
                    ANGLE_sbcc -= ANGLE_sbc8;
                    ANGLE_sbcc >>= 6;
                    ANGLE_sbcc = (4294967295u << ANGLE_sbcc);
                    ANGLE_sbcc = (~ANGLE_sbcc);
                    break;
                }
                ANGLE_fragmentOut.ANGLE_metal_SampleMask &= ANGLE_sbcc;
              } else {}
            } else {}
          } else {}
        }
      }
    }
    return ANGLE_fragmentOut;;
  }
}

