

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

metal::float3 ANGLE_sbce(metal::float2 ANGLE_sbcf, float ANGLE_sbd0)
{
  metal::float3 ANGLE_sbd1 = metal::float3(ANGLE_sbcf.x, ANGLE_sbcf.y, ANGLE_sbd0);
  return ANGLE_sbd1;;
}

metal::float3 ANGLE_sbcb(metal::float2 ANGLE_sbcc, float ANGLE_sbcd)
{
  metal::float3 ANGLE_sbd2 = metal::float3(ANGLE_sbcc.x, ANGLE_sbcc.y, ANGLE_sbcd);
  return ANGLE_sbd2;;
}

metal::float3 ANGLE_sbc8(metal::float2 ANGLE_sbc9, float ANGLE_sbca)
{
  metal::float3 ANGLE_sbd3 = metal::float3(ANGLE_sbc9.x, ANGLE_sbc9.y, ANGLE_sbca);
  return ANGLE_sbd3;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn, thread ANGLE_TextureEnvs & ANGLE_textureEnvs)
{
  metal::float3 ANGLE_sbd4 = ANGLE_sbc8(ANGLE_fragmentIn._uu, 1.0f);
  metal::float4 ANGLE_sbd5 = ANGLE_texture(ANGLE_textureEnvs._ua, ANGLE_sbd4);
  metal::float3 ANGLE_sbd6 = ANGLE_sbcb(ANGLE_fragmentIn._uu, 0.0f);
  metal::float4 ANGLE_sbd7 = ANGLE_texture(ANGLE_textureEnvs._ub, ANGLE_sbd6);
  metal::float4 ANGLE_sbd8 = (ANGLE_sbd5 + ANGLE_sbd7);
  metal::float3 ANGLE_sbd9 = ANGLE_sbce(ANGLE_fragmentIn._uu, 0.5f);
  metal::float4 ANGLE_sbda = ANGLE_texture(ANGLE_textureEnvs._ud, ANGLE_sbd9);
  ANGLE_fragmentOut._uc = (ANGLE_sbd8 + ANGLE_sbda);
}

fragment ANGLE_FragmentOut main0(ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::texturecube<float> ANGLE__1_a_texture [[texture(0)]], metal::sampler ANGLE__2_a_sampler [[sampler(0)]], metal::texture2d_array<float> ANGLE__3_b_texture [[texture(1)]], metal::sampler ANGLE__4_b_sampler [[sampler(1)]], metal::texture3d<float> ANGLE__5_d_texture [[texture(2)]], metal::sampler ANGLE__6_d_sampler [[sampler(2)]])
{
  ANGLE_FragmentOut ANGLE_fragmentOut;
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
      ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn, ANGLE_textureEnvs);
      if (ANGLEMultisampledRendering)
      {
        ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
      } else {}
    }
  }
  return ANGLE_fragmentOut;;
}

