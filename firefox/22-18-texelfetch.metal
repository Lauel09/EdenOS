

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

constant bool ANGLESampleMaskWriteEnabled = ANGLEMultisampledRendering;
#pragma clang diagnostic ignored "-Wunused-value"
template <typename T>
struct ANGLE_TextureEnv
{
    thread T *texture;
    thread metal::sampler *sampler;
};

template <typename X, typename Y>
ANGLE_ALWAYS_INLINE X ANGLE_ftoi(Y y)
{
    Y min = Y(metal::numeric_limits<X>::min());
    Y max = Y(metal::numeric_limits<X>::max()) * Y(1.0f - 0x1.0p-24f);
    return X(metal::clamp(y, min, max));
}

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

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn, thread ANGLE_TextureEnvs & ANGLE_textureEnvs)
{
  metal::int2 ANGLE_sbc5 = ANGLE_ftoi<metal::int2>(ANGLE_fragmentIn._uu);
  metal::float4 ANGLE_sbc6 = ANGLE_texelFetch(ANGLE_textureEnvs._us, ANGLE_sbc5, 0);
  metal::float4 ANGLE_sbc7 = ANGLE_textureLod(ANGLE_textureEnvs._us, ANGLE_fragmentIn._uu, 1.0f);
  ANGLE_fragmentOut._uc = (ANGLE_sbc6 + ANGLE_sbc7);
}

fragment ANGLE_FragmentOut main0(ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::texture2d<float> ANGLE__1_s_texture [[texture(0)]], metal::sampler ANGLE__2_s_sampler [[sampler(0)]])
{
  ANGLE_FragmentOut ANGLE_fragmentOut;
  {
    ANGLE_TextureEnvs ANGLE_textureEnvs;
    ANGLE_textureEnvs._us.texture = ANGLE_addressof(ANGLE__1_s_texture);
    ANGLE_textureEnvs._us.sampler = ANGLE_addressof(ANGLE__2_s_sampler);
    {
      ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn, ANGLE_textureEnvs);
      if (ANGLEMultisampledRendering)
      {
        ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
      } else {}
    }
  }
  return ANGLE_fragmentOut;;
}

