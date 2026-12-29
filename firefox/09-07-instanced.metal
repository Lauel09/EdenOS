

#include <metal_stdlib>

#define ANGLE_ALWAYS_INLINE __attribute__((always_inline))

ANGLE_ALWAYS_INLINE int ANGLE_int_clamp(int value, int minValue, int maxValue)
{
    return ((value < minValue) ?  minValue : ((value > maxValue) ? maxValue : value));
};

#if TRANSFORM_FEEDBACK_ENABLED
    #define __VERTEX_OUT(args) void
#else
    #define __VERTEX_OUT(args) args
#endif

#pragma clang diagnostic ignored "-Wunused-value"
template <typename X, typename Y>
ANGLE_ALWAYS_INLINE X ANGLE_ilshift(X x, Y y)
{
    using UX = metal::make_unsigned_t<X>;
    return as_type<X>(UX(x) << (y & Y(31)));
}

template <typename X, typename Y>
ANGLE_ALWAYS_INLINE X ANGLE_rshift(X x, Y y)
{
    return x >> (y & Y(31));
}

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

struct ANGLE_InvocationVertexGlobals
{
  int gl_VertexID;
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

struct ANGLE_InstanceId
{
  int gl_InstanceID;
};

struct ANGLE_VertexOut
{
  int _ui;
  metal::float4 gl_Position [[position]];
  float gl_PointSize [[point_size]];
};

metal::float4 ANGLE_sbcb(float ANGLE_sbcc, float ANGLE_sbcd, float ANGLE_sbce, float ANGLE_sbcf)
{
  metal::float4 ANGLE_sbd0 = metal::float4(ANGLE_sbcc, ANGLE_sbcd, ANGLE_sbce, ANGLE_sbcf);
  return ANGLE_sbd0;;
}

metal::float4 ANGLE_sbc7(metal::float2 ANGLE_sbc8, float ANGLE_sbc9, float ANGLE_sbca)
{
  metal::float4 ANGLE_sbd1 = metal::float4(ANGLE_sbc8.x, ANGLE_sbc8.y, ANGLE_sbc9, ANGLE_sbca);
  return ANGLE_sbd1;;
}

metal::float2 ANGLE_sbc4(int ANGLE_sbc5, int ANGLE_sbc6)
{
  float ANGLE_sbd2 = float(ANGLE_sbc5);
  float ANGLE_sbd3 = float(ANGLE_sbc6);
  metal::float2 ANGLE_sbd4 = metal::float2(ANGLE_sbd2, ANGLE_sbd3);
  return ANGLE_sbd4;;
}

void ANGLE__0_main(thread ANGLE_InvocationVertexGlobals & ANGLE_invocationVertexGlobals, thread ANGLE_VertexOut & ANGLE_vertexOut, thread ANGLE_InstanceId & ANGLE_instanceId)
{
  int ANGLE_sbd5 = ANGLE_ilshift(ANGLE_invocationVertexGlobals.gl_VertexID, 1);
  int ANGLE_sbd6 = (ANGLE_sbd5 & 2);
  int ANGLE_sbd7 = (ANGLE_invocationVertexGlobals.gl_VertexID & 2);
  metal::float2 _up = ANGLE_sbc4(ANGLE_sbd6, ANGLE_sbd7);
  ANGLE_vertexOut._ui = ANGLE_instanceId.gl_InstanceID;
  metal::float2 ANGLE_sbd9 = (_up * 2.0f);
  metal::float2 ANGLE_sbda = (ANGLE_sbd9 - 1.0f);
  ANGLE_vertexOut.gl_Position = ANGLE_sbc7(ANGLE_sbda, 0.0f, 1.0f);
}

vertex __VERTEX_OUT(ANGLE_VertexOut)  main0(constant ANGLEUniformBlock & ANGLE_angleUniforms [[buffer(17)]], uint32_t ANGLE_instanceIdMod [[instance_id]], uint32_t ANGLE_baseInstance [[base_instance]], uint32_t ANGLE_vertexIDMetal [[vertex_id]]  )
{
  ANGLE_InvocationVertexGlobals ANGLE_invocationVertexGlobals;
  ANGLE_invocationVertexGlobals.gl_VertexID = as_type<int>(ANGLE_vertexIDMetal);
  {
    ANGLE_VertexOut ANGLE_vertexOut;
    {
      ANGLE_InstanceId ANGLE_instanceId;
      ANGLE_instanceId.gl_InstanceID = as_type<int>(ANGLE_instanceIdMod - ANGLE_baseInstance);
      {
        ANGLE_vertexOut.gl_PointSize = 1.0f;
        ANGLE__0_main(ANGLE_invocationVertexGlobals, ANGLE_vertexOut, ANGLE_instanceId);
        
        float ANGLE_sbdd;
        if (ANGLE_angleUniforms.ANGLE_depthRange.y < ANGLE_angleUniforms.ANGLE_depthRange.x)
        {
          ANGLE_sbdd = -1.0f;
        }
        else
        {
          ANGLE_sbdd = 1.0f;
        }
        ANGLE_vertexOut.gl_Position.z = (ANGLE_vertexOut.gl_Position.z * ANGLE_sbdd);
        uint32_t ANGLE_sbdf = ANGLE_rshift(ANGLE_angleUniforms.ANGLE_misc, 20u);
        uint32_t ANGLE_sbe0 = (ANGLE_sbdf & 1u);
        bool ANGLE_sbe1 = bool(ANGLE_sbe0);
        if (ANGLE_sbe1)
        {
          float ANGLE_sbe2 = (ANGLE_vertexOut.gl_Position.z + ANGLE_vertexOut.gl_Position.w);
          ANGLE_vertexOut.gl_Position.z = (ANGLE_sbe2 * 0.5f);
        } else {}
        metal::float4 ANGLE_sbe4 = metal::unpack_snorm4x8_to_float(ANGLE_angleUniforms.ANGLE_flipXY);
        ANGLE_vertexOut.gl_Position.y = (ANGLE_vertexOut.gl_Position.y * ANGLE_sbe4.w);
        if (ANGLERasterizerDisabled)
        {
          ANGLE_vertexOut.gl_Position = ANGLE_sbcb(-3.0f, -3.0f, -3.0f, 1.0f);
        } else {}
      }
    }
    #if TRANSFORM_FEEDBACK_ENABLED
    return;
    #else
    return ANGLE_vertexOut;
    #endif

  }
}

