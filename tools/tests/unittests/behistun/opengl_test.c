/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific CGL renderer description behavior (#183): fields reflect
 * the live EGL/GL backend and unavailable properties stay zero.
 */
#include <OpenGL/OpenGL.h>
#include <OpenGL/CGLRenderers.h>
#include <OpenGL/CGLTypes.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

int main(void) {
    setbuf(stdout, NULL);
    CGLRendererInfoObj ri = NULL;
    GLint n = -1;
    CGLError e = CGLQueryRendererInfo(0xffffffffu, &ri, &n);
    ck("query_st", e, kCGLNoError);
    ck("query_count_pos", n > 0 ? 1 : 0, 1);
    ck("query_nonnull", ri != NULL ? 1 : 0, 1);
    if (ri && n > 0) {
        GLint online = -1, accel = -1, id = 0, major = -1;
        GLint color = 0, depth = 0, stencil = 0, buffer = 0;
        GLint sample_modes = 0, max_samples = 0, sample_alpha = -1;
        GLint accum = -1, aux = -1, backing = -1, robust = -1, mp = -1;
        GLint multi = -1, full = -1, removable = -1, reglow = -1, reghigh = -1;
        GLint vp = -1, fp = -1, display_mask = 0;
        CGLDescribeRenderer(ri, 0, kCGLRPOnline, &online);
        CGLDescribeRenderer(ri, 0, kCGLRPAccelerated, &accel);
        CGLDescribeRenderer(ri, 0, kCGLRPRendererID, &id);
        CGLDescribeRenderer(ri, 0, kCGLRPMajorGLVersion, &major);
        CGLDescribeRenderer(ri, 0, kCGLRPColorModes, &color);
        CGLDescribeRenderer(ri, 0, kCGLRPDepthModes, &depth);
        CGLDescribeRenderer(ri, 0, kCGLRPStencilModes, &stencil);
        CGLDescribeRenderer(ri, 0, kCGLRPBufferModes, &buffer);
        CGLDescribeRenderer(ri, 0, kCGLRPSampleModes, &sample_modes);
        CGLDescribeRenderer(ri, 0, kCGLRPMaxSamples, &max_samples);
        CGLDescribeRenderer(ri, 0, kCGLRPSampleAlpha, &sample_alpha);
        CGLDescribeRenderer(ri, 0, kCGLRPAccumModes, &accum);
        CGLDescribeRenderer(ri, 0, kCGLRPMaxAuxBuffers, &aux);
        CGLDescribeRenderer(ri, 0, kCGLRPBackingStore, &backing);
        CGLDescribeRenderer(ri, 0, kCGLRPRobust, &robust);
        CGLDescribeRenderer(ri, 0, kCGLRPMPSafe, &mp);
        CGLDescribeRenderer(ri, 0, kCGLRPMultiScreen, &multi);
        CGLDescribeRenderer(ri, 0, kCGLRPFullScreen, &full);
        CGLDescribeRenderer(ri, 0, kCGLRPRemovable, &removable);
        CGLDescribeRenderer(ri, 0, kCGLRPRegistryIDLow, &reglow);
        CGLDescribeRenderer(ri, 0, kCGLRPRegistryIDHigh, &reghigh);
        CGLDescribeRenderer(ri, 0, kCGLRPGPUVertProcCapable, &vp);
        CGLDescribeRenderer(ri, 0, kCGLRPGPUFragProcCapable, &fp);
        CGLDescribeRenderer(ri, 0, kCGLRPDisplayMask, &display_mask);

        ck("online", online, 1);
        ck("accel_bool", accel == 0 || accel == 1 ? 1 : 0, 1);
        ck("software_classification",
           (id == kCGLRendererGenericFloatID && accel == 0) ||
           (id != kCGLRendererGenericFloatID && accel == 1) ? 1 : 0, 1);
        ck("major_version_nonneg", major >= 0 ? 1 : 0, 1);
        ck("programmable_matches_version",
           (vp == (major >= 2 ? 1 : 0) && fp == (major >= 2 ? 1 : 0)) ? 1 : 0, 1);
        ck("color_modes_mapped", color != 0 ? 1 : 0, 1);
        ck("depth_modes_mapped", depth != 0 ? 1 : 0, 1);
        ck("stencil_modes_mapped", stencil != 0 ? 1 : 0, 1);
        ck("buffer_modes_mapped",
           (buffer & kCGLMonoscopicBit) &&
           (buffer & (kCGLDoubleBufferBit | kCGLSingleBufferBit)) ? 1 : 0, 1);
        ck("max_samples_nonneg", max_samples >= 0 ? 1 : 0, 1);
        ck("sample_modes_match",
           sample_modes == (max_samples > 0 ? kCGLMultisampleBit : 0) ? 1 : 0, 1);
        ck("sample_alpha_bool", sample_alpha == 0 || sample_alpha == 1 ? 1 : 0, 1);
        ck("display_mask", (long)(unsigned int)display_mask, 0xffffffffL);
        ck("unavailable_zero",
           accum == 0 && aux == 0 && backing == 0 && robust == 0 && mp == 0 &&
           multi == 0 && full == 0 && removable == 0 && reglow == 0 && reghigh == 0 ? 1 : 0, 1);

        GLint badv = 7;
        ck("bad_index", CGLDescribeRenderer(ri, 999, kCGLRPRendererCount, &badv),
           kCGLBadValue);
        ck("bad_index_unchanged", badv, 7);
        ck("bad_property", CGLDescribeRenderer(ri, 0, (CGLRendererProperty)99999, &badv),
           kCGLBadProperty);
        ck("destroy", CGLDestroyRendererInfo(ri), kCGLNoError);
    }
    ck("update_null", CGLUpdateContext(NULL), kCGLBadContext);
    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-OPENGL-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
