/*
 * MTLShaderCompiler.h - Internal MSL preprocessor & lazy per-function
 *                       normalizer for EdenOS Metal.framework.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef EDEN_MTL_SHADER_COMPILER_H
#define EDEN_MTL_SHADER_COMPILER_H

#import <Foundation/Foundation.h>
#import <Metal/MTLCompat.h>

BOOL _EdenMTLConstantValueForIndex(MTLFunctionConstantValues *vals,
                                   NSUInteger index,
                                   MTLDataType *outType,
                                   const void **outBytes,
                                   size_t *outLen);

BOOL _EdenMSLHasEntryPoint(NSString *source);
NSArray *_EdenMSLListEntryFunctions(NSString *source);
NSString *_EdenMSLNormalizeForFunction(NSString *source,
                                       NSString *funcName,
                                       NSDictionary *macros,
                                       MTLFunctionConstantValues *constants);

#endif /* EDEN_MTL_SHADER_COMPILER_H */
