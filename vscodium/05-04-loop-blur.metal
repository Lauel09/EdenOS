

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

struct ANGLE_UserUniforms
{
  metal::array<float, 5> _uw;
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

metal::float2 ANGLE_sbd7(float ANGLE_sbd8, float ANGLE_sbd9)
{
  metal::float2 ANGLE_sbda = metal::float2(ANGLE_sbd8, ANGLE_sbd9);
  return ANGLE_sbda;;
}

metal::float2 ANGLE_sbd4(float ANGLE_sbd5, float ANGLE_sbd6)
{
  metal::float2 ANGLE_sbdb = metal::float2(ANGLE_sbd5, ANGLE_sbd6);
  return ANGLE_sbdb;;
}

metal::float2 ANGLE_sbd1(float ANGLE_sbd2, float ANGLE_sbd3)
{
  metal::float2 ANGLE_sbdc = metal::float2(ANGLE_sbd2, ANGLE_sbd3);
  return ANGLE_sbdc;;
}

void ANGLE__0_main(thread ANGLE_FragmentOut & ANGLE_fragmentOut, thread ANGLE_FragmentIn & ANGLE_fragmentIn, constant ANGLE_UserUniforms & ANGLE_userUniforms, thread ANGLE_TextureEnvs & ANGLE_textureEnvs)
{
  metal::float4 _ua = metal::float4(0.0f, 0.0f, 0.0f, 0.0f);
  {
    int _ui = 0;
    bool ANGLE_sbc0 = (_ui < 5);
    while (ANGLE_sbc0)
    {
      {
        float ANGLE_sbde = float(_ui);
        float ANGLE_sbdf = (ANGLE_sbde * 0.00999999978f);
        metal::float2 ANGLE_sbe0 = ANGLE_sbd1(ANGLE_sbdf, 0.0f);
        metal::float2 ANGLE_sbe1 = (ANGLE_fragmentIn._uu + ANGLE_sbe0);
        metal::float4 ANGLE_sbe2 = ANGLE_texture(ANGLE_textureEnvs._us, ANGLE_sbe1);
        metal::float4 ANGLE_sbe3 = (ANGLE_sbe2 * ANGLE_userUniforms._uw[ANGLE_int_clamp(_ui, 0, 4)]);
        _ua += ANGLE_sbe3;
      }
      _ui++;
      ANGLE_sbc0 = (_ui < 5);
    }
  }
  ANGLE_fragmentOut._uc = _ua;
}

fragment ANGLE_FragmentOut main0(ANGLE_FragmentIn ANGLE_fragmentIn [[stage_in]], constant ANGLE_UserUniforms & ANGLE_userUniforms [[buffer(19)]], constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], metal::texture2d<float> ANGLE__1_s_texture [[texture(0)]], metal::sampler ANGLE__2_s_sampler [[sampler(0)]], metal::float4 gl_FragCoord [[position]])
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
          uint32_t ANGLE_sbe5 = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
          float ANGLE_sbe6 = float(ANGLE_sbe5);
          uint32_t ANGLE_sbe7 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
          float ANGLE_sbe8 = float(ANGLE_sbe7);
          metal::float2 ANGLE_sbe9 = ANGLE_sbd4(ANGLE_sbe6, ANGLE_sbe8);
          metal::float2 ANGLE_sbea = (ANGLE_sbe9 * 0.5f);
          metal::float2 ANGLE_sbeb = (ANGLE_invocationFragmentGlobals.gl_FragCoord.xy - ANGLE_sbea);
          metal::float4 ANGLE_sbec = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
          metal::float2 ANGLE_sbed = (ANGLE_sbeb * ANGLE_sbec.xy);
          uint32_t ANGLE_sbee = (ANGLE_angleUniforms.ANGLE_renderArea & 65535u);
          float ANGLE_sbef = float(ANGLE_sbee);
          uint32_t ANGLE_sbf0 = (ANGLE_angleUniforms.ANGLE_renderArea >> 16u);
          float ANGLE_sbf1 = float(ANGLE_sbf0);
          metal::float2 ANGLE_sbf2 = ANGLE_sbd7(ANGLE_sbef, ANGLE_sbf1);
          metal::float2 ANGLE_sbf3 = (ANGLE_sbf2 * 0.5f);
          ANGLE_nonConstGlobals.ANGLE_flippedFragCoord.xy = (ANGLE_sbed + ANGLE_sbf3);
          ANGLE__0_main(ANGLE_fragmentOut, ANGLE_fragmentIn, ANGLE_userUniforms, ANGLE_textureEnvs);
          if (ANGLEMultisampledRendering)
          {
            ANGLE_fragmentOut.ANGLE_metal_SampleMask = ANGLE_angleUniforms.ANGLE_coverageMask;
            if (ANGLEEmulateAlphaToCoverage)
            {
              uint32_t ANGLE_sbf5 = (ANGLE_angleUniforms.ANGLE_misc >> 21u);
              uint32_t ANGLE_sbf6 = (ANGLE_sbf5 & 1u);
              bool ANGLE_sbf7 = bool(ANGLE_sbf6);
              if (ANGLE_sbf7)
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
                uint32_t ANGLE_sbfa = metal::get_num_samples();
                switch (ANGLE_sbfa)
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
    }
    return ANGLE_fragmentOut;;
  }
}

