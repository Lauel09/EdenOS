/*
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/NSObject.h>

@class NSAppleEventDescriptor;
@class NSCoder;
@class NSDictionary;
@class NSMutableDictionary;
@class NSScriptCommandDescription;
@class NSScriptObjectSpecifier;
@class NSString;

enum {
    NSNoScriptError = 0,
    NSReceiverEvaluationScriptError = 1,
    NSKeySpecifierEvaluationScriptError = 2,
    NSArgumentEvaluationScriptError = 3,
    NSReceiversCantHandleCommandScriptError = 4,
    NSRequiredArgumentsMissingScriptError = 5,
    NSArgumentsWrongScriptError = 6,
    NSUnknownKeyScriptError = 7,
    NSInternalScriptError = 8,
    NSOperationNotSupportedForKeyScriptError = 9,
    NSCannotCreateScriptCommandError = 10
};

@interface NSScriptCommand : NSObject <NSCoding> {
@private
    NSScriptCommandDescription *_commandDescription;
    id _directParameter;
    NSScriptObjectSpecifier *_receiversSpecifier;
    id _evaluatedReceivers;
    NSDictionary *_arguments;
    NSMutableDictionary *_evaluatedArguments;
    struct {
        unsigned int hasEvaluatedReceivers : 1;
        unsigned int hasEvaluatedArguments : 1;
        unsigned int isSuspended : 1;
        unsigned int RESERVED : 29;
    } _flags;
    NSInteger _scriptErrorNumber;
    NSString *_scriptErrorString;
    NSAppleEventDescriptor *_scriptErrorOffendingObjectDescriptor;
    NSAppleEventDescriptor *_scriptErrorExpectedTypeDescriptor;
    NSAppleEventDescriptor *_appleEvent;
    id _suspendedResult;
}

- (instancetype)initWithCommandDescription:(NSScriptCommandDescription *)commandDef;
- (instancetype)initWithCoder:(NSCoder *)inCoder;

- (NSScriptCommandDescription *)commandDescription;

- (id)directParameter;
- (void)setDirectParameter:(id)directParameter;

- (NSScriptObjectSpecifier *)receiversSpecifier;
- (void)setReceiversSpecifier:(NSScriptObjectSpecifier *)receiversRef;

- (id)evaluatedReceivers;

- (NSDictionary *)arguments;
- (void)setArguments:(NSDictionary *)args;

- (NSDictionary *)evaluatedArguments;

- (BOOL)isWellFormed;

- (id)performDefaultImplementation;
- (id)executeCommand;

- (NSInteger)scriptErrorNumber;
- (void)setScriptErrorNumber:(NSInteger)errorNumber;

- (NSAppleEventDescriptor *)scriptErrorOffendingObjectDescriptor;
- (void)setScriptErrorOffendingObjectDescriptor:(NSAppleEventDescriptor *)errorOffendingObjectDescriptor;

- (NSAppleEventDescriptor *)scriptErrorExpectedTypeDescriptor;
- (void)setScriptErrorExpectedTypeDescriptor:(NSAppleEventDescriptor *)errorExpectedTypeDescriptor;

- (NSString *)scriptErrorString;
- (void)setScriptErrorString:(NSString *)errorString;

- (NSAppleEventDescriptor *)appleEvent;

+ (NSScriptCommand *)currentCommand;

- (void)suspendExecution;
- (void)resumeExecutionWithResult:(id)result;

@end
