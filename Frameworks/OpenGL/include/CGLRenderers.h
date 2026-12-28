/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef _CGLRENDERERS_H
#define _CGLRENDERERS_H

enum {
    kCGLRendererGenericID      = 0x00020200,
    kCGLRendererGenericFloatID = 0x00020400,
    kCGLRendererAppleSWID      = 0x00020600,
    kCGLRendererATIRage128ID   = 0x00021000,
    kCGLRendererATIRadeonID    = 0x00021200,
    kCGLRendererATIRageProID   = 0x00021400,
    kCGLRendererGeForce2MXID   = 0x00022000,
    kCGLRendererGeForce3ID     = 0x00022200,
    kCGLRendererGeForceFXID    = 0x00022400,
    kCGLRendererGeForce8xxxID  = 0x00022600,
    kCGLRendererGeForceID      = 0x00022700,
    kCGLRendererMesa3DFXID     = 0x00040000
};

#define kCGLRendererIDMatchingMask 0x00FE7F00

#endif /* _CGLRENDERERS_H */
