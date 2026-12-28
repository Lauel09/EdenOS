/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 OpenGL parity probe: CGL renderer info and context update. */
#include <OpenGL/OpenGL.h>
#include <OpenGL/CGLRenderers.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    setbuf(stdout, NULL);
    CGLRendererInfoObj ri = NULL; GLint n = -1;
    CGLError e = CGLQueryRendererInfo(0xffffffff, &ri, &n);
    printf("CHECK query_all: e=%d n_pos=%d nonnull=%d\n", (int)e, n > 0, ri != NULL);
    if (ri && n > 0) {
        GLint cnt = 0;
        e = CGLDescribeRenderer(ri, 0, kCGLRPRendererCount, &cnt);
        printf("CHECK desc_count: e=%d pos=%d\n", (int)e, cnt > 0);
        GLint id = 0, accel = -1, online = -1, vram = -1, texmem = -1, major = -1;
        CGLDescribeRenderer(ri, 0, kCGLRPRendererID, &id);
        CGLDescribeRenderer(ri, 0, kCGLRPAccelerated, &accel);
        CGLDescribeRenderer(ri, 0, kCGLRPOnline, &online);
        CGLDescribeRenderer(ri, 0, kCGLRPVideoMemoryMegabytes, &vram);
        CGLDescribeRenderer(ri, 0, kCGLRPTextureMemoryMegabytes, &texmem);
        CGLDescribeRenderer(ri, 0, kCGLRPMajorGLVersion, &major);
        printf("CHECK desc_fields: id_pos=%d accel=%d online=%d vram_pos=%d tex_pos=%d ver_pos=%d\n",
               id != 0, accel, online, vram > 0, texmem > 0, major >= 0);
        GLint badv = 7;
        e = CGLDescribeRenderer(ri, 999, kCGLRPRendererCount, &badv);
        printf("CHECK desc_badidx: e=%d unchanged=%d\n", (int)e, badv == 7);
        e = CGLDescribeRenderer(ri, 0, (CGLRendererProperty)99999, &badv);
        printf("CHECK desc_badprop: e=%d\n", (int)e);
        CGLRendererInfoObj ri2 = NULL; GLint n2 = -1;
        e = CGLQueryRendererInfo(0x0, &ri2, &n2);
        printf("CHECK query_mask0: e=%d n=%d null=%d\n", (int)e, (int)n2, ri2 == NULL);
        if (ri2) CGLDestroyRendererInfo(ri2);
        e = CGLDestroyRendererInfo(ri);
        printf("CHECK destroy: e=%d\n", (int)e);
    }
    printf("CHECK update_null: e=%d\n", (int)CGLUpdateContext(NULL));

    CGLPixelFormatAttribute attrs[] = {
        kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFADepthSize, 24,
        kCGLPFAOpenGLProfile, kCGLOGLPVersion_Legacy, 0
    };
    CGLPixelFormatObj pf = NULL; GLint ns = 0;
    e = CGLChoosePixelFormat(attrs, &pf, &ns);
    printf("CHECK pf_choose: e=%d nonnull=%d ns_pos=%d\n", (int)e, pf != NULL, ns > 0);
    if (pf) {
        CGLContextObj ctx = NULL;
        e = CGLCreateContext(pf, NULL, &ctx);
        printf("CHECK ctx_create: e=%d nonnull=%d\n", (int)e, ctx != NULL);
        if (ctx) {
            e = CGLSetCurrentContext(ctx);
            printf("CHECK ctx_setcur: e=%d\n", (int)e);
            e = CGLUpdateContext(ctx);
            printf("CHECK update_valid: e=%d\n", (int)e);
            CGLSetCurrentContext(NULL);
            CGLDestroyContext(ctx);
        }
        CGLDestroyPixelFormat(pf);
    }
    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-OPENGL-DONE\n");
    return 0;
}
