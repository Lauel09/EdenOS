/*
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/NSCoder.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSScriptCommand.h>
#import <Foundation/NSString.h>
#import <Foundation/NSThread.h>

static NSString *const kNSCurrentScriptCommandThreadKey = @"_NSCurrentScriptCommand";

@interface NSObject (NSScriptObjectSpecifierEvaluation)
- (id)objectsByEvaluatingSpecifier;
@end

@implementation NSScriptCommand

- (instancetype)init {
    return [self initWithCommandDescription:nil];
}

- (instancetype)initWithCommandDescription:(NSScriptCommandDescription *)commandDef {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _commandDescription = [commandDef retain];
    _scriptErrorNumber = NSNoScriptError;
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)inCoder {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    if ([inCoder allowsKeyedCoding]) {
        _commandDescription = [[inCoder decodeObjectForKey:@"NSCommandDescription"] retain];
        _directParameter = [[inCoder decodeObjectForKey:@"NSDirectParameter"] retain];
        _receiversSpecifier = [[inCoder decodeObjectForKey:@"NSReceiversSpecifier"] retain];
        _arguments = [[inCoder decodeObjectForKey:@"NSArguments"] copy];
        _scriptErrorNumber = [inCoder decodeIntegerForKey:@"NSScriptErrorNumber"];
        _scriptErrorString = [[inCoder decodeObjectForKey:@"NSScriptErrorString"] copy];
    } else {
        _commandDescription = [[inCoder decodeObject] retain];
        _directParameter = [[inCoder decodeObject] retain];
        _receiversSpecifier = [[inCoder decodeObject] retain];
        _arguments = [[inCoder decodeObject] copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        if (_commandDescription != nil) {
            [coder encodeObject:_commandDescription forKey:@"NSCommandDescription"];
        }
        if (_directParameter != nil) {
            [coder encodeObject:_directParameter forKey:@"NSDirectParameter"];
        }
        if (_receiversSpecifier != nil) {
            [coder encodeObject:_receiversSpecifier forKey:@"NSReceiversSpecifier"];
        }
        if (_arguments != nil) {
            [coder encodeObject:_arguments forKey:@"NSArguments"];
        }
        if (_scriptErrorNumber != NSNoScriptError) {
            [coder encodeInteger:_scriptErrorNumber forKey:@"NSScriptErrorNumber"];
        }
        if (_scriptErrorString != nil) {
            [coder encodeObject:_scriptErrorString forKey:@"NSScriptErrorString"];
        }
    } else {
        [coder encodeObject:_commandDescription];
        [coder encodeObject:_directParameter];
        [coder encodeObject:_receiversSpecifier];
        [coder encodeObject:_arguments];
    }
}

- (void)dealloc {
    [_commandDescription release];
    [_directParameter release];
    [_receiversSpecifier release];
    [_evaluatedReceivers release];
    [_arguments release];
    [_evaluatedArguments release];
    [_scriptErrorString release];
    [_scriptErrorOffendingObjectDescriptor release];
    [_scriptErrorExpectedTypeDescriptor release];
    [_appleEvent release];
    [_suspendedResult release];
    [super dealloc];
}

- (NSScriptCommandDescription *)commandDescription {
    return _commandDescription;
}

- (id)directParameter {
    return _directParameter;
}

- (void)setDirectParameter:(id)directParameter {
    if (_directParameter != directParameter) {
        [_directParameter release];
        _directParameter = [directParameter retain];
    }
}

- (NSScriptObjectSpecifier *)receiversSpecifier {
    return _receiversSpecifier;
}

- (void)setReceiversSpecifier:(NSScriptObjectSpecifier *)receiversRef {
    if (_receiversSpecifier != receiversRef) {
        [_receiversSpecifier release];
        _receiversSpecifier = [receiversRef retain];
        [_evaluatedReceivers release];
        _evaluatedReceivers = nil;
        _flags.hasEvaluatedReceivers = 0;
    }
}

- (id)evaluatedReceivers {
    if (!_flags.hasEvaluatedReceivers) {
        [_evaluatedReceivers release];
        _evaluatedReceivers = nil;
        if (_receiversSpecifier != nil &&
            [_receiversSpecifier respondsToSelector:@selector(objectsByEvaluatingSpecifier)]) {
            _evaluatedReceivers = [[_receiversSpecifier objectsByEvaluatingSpecifier] retain];
        }
        _flags.hasEvaluatedReceivers = 1;
    }
    return _evaluatedReceivers;
}

- (NSDictionary *)arguments {
    return _arguments;
}

- (void)setArguments:(NSDictionary *)args {
    if (_arguments != args) {
        [_arguments release];
        _arguments = [args copy];
        [_evaluatedArguments release];
        _evaluatedArguments = nil;
        _flags.hasEvaluatedArguments = 0;
    }
}

- (NSDictionary *)evaluatedArguments {
    if (_arguments == nil) {
        return nil;
    }
    if (!_flags.hasEvaluatedArguments) {
        [_evaluatedArguments release];
        _evaluatedArguments = [[NSMutableDictionary alloc] initWithCapacity:[_arguments count]];
        NSEnumerator *keyEnum = [_arguments keyEnumerator];
        id key = nil;
        while ((key = [keyEnum nextObject]) != nil) {
            id val = [_arguments objectForKey:key];
            if ([val respondsToSelector:@selector(objectsByEvaluatingSpecifier)]) {
                id evaluated = [val objectsByEvaluatingSpecifier];
                if (evaluated != nil) {
                    [_evaluatedArguments setObject:evaluated forKey:key];
                }
            } else if (val != nil) {
                [_evaluatedArguments setObject:val forKey:key];
            }
        }
        _flags.hasEvaluatedArguments = 1;
    }
    return [[_evaluatedArguments copy] autorelease];
}

- (BOOL)isWellFormed {
    return YES;
}

- (id)performDefaultImplementation {
    return nil;
}

- (id)executeCommand {
    NSMutableDictionary *threadDict = [[NSThread currentThread] threadDictionary];
    NSScriptCommand *previous = [[threadDict objectForKey:kNSCurrentScriptCommandThreadKey] retain];
    [threadDict setObject:self forKey:kNSCurrentScriptCommandThreadKey];
    id result = nil;
    @try {
        (void)[self evaluatedReceivers];
        (void)[self evaluatedArguments];
        if (![self isWellFormed]) {
            if (_scriptErrorNumber == NSNoScriptError) {
                _scriptErrorNumber = NSArgumentsWrongScriptError;
            }
            return nil;
        }
        result = [self performDefaultImplementation];
    } @finally {
        if (previous != nil) {
            [threadDict setObject:previous forKey:kNSCurrentScriptCommandThreadKey];
            [previous release];
        } else {
            [threadDict removeObjectForKey:kNSCurrentScriptCommandThreadKey];
        }
    }
    return result;
}

- (NSInteger)scriptErrorNumber {
    return _scriptErrorNumber;
}

- (void)setScriptErrorNumber:(NSInteger)errorNumber {
    _scriptErrorNumber = errorNumber;
}

- (NSAppleEventDescriptor *)scriptErrorOffendingObjectDescriptor {
    return _scriptErrorOffendingObjectDescriptor;
}

- (void)setScriptErrorOffendingObjectDescriptor:
    (NSAppleEventDescriptor *)errorOffendingObjectDescriptor {
    if (_scriptErrorOffendingObjectDescriptor != errorOffendingObjectDescriptor) {
        [_scriptErrorOffendingObjectDescriptor release];
        _scriptErrorOffendingObjectDescriptor = [errorOffendingObjectDescriptor retain];
    }
}

- (NSAppleEventDescriptor *)scriptErrorExpectedTypeDescriptor {
    return _scriptErrorExpectedTypeDescriptor;
}

- (void)setScriptErrorExpectedTypeDescriptor:(NSAppleEventDescriptor *)errorExpectedTypeDescriptor {
    if (_scriptErrorExpectedTypeDescriptor != errorExpectedTypeDescriptor) {
        [_scriptErrorExpectedTypeDescriptor release];
        _scriptErrorExpectedTypeDescriptor = [errorExpectedTypeDescriptor retain];
    }
}

- (NSString *)scriptErrorString {
    return _scriptErrorString;
}

- (void)setScriptErrorString:(NSString *)errorString {
    if (_scriptErrorString != errorString) {
        [_scriptErrorString release];
        _scriptErrorString = [errorString copy];
    }
}

- (NSAppleEventDescriptor *)appleEvent {
    return [[_appleEvent copy] autorelease];
}

+ (NSScriptCommand *)currentCommand {
    NSMutableDictionary *threadDict = [[NSThread currentThread] threadDictionary];
    return [threadDict objectForKey:kNSCurrentScriptCommandThreadKey];
}

- (void)suspendExecution {
    @synchronized(self) {
        _flags.isSuspended = 1;
    }
}

- (void)resumeExecutionWithResult:(id)result {
    @synchronized(self) {
        if (_flags.isSuspended) {
            [_suspendedResult release];
            _suspendedResult = [result retain];
            _flags.isSuspended = 0;
        }
    }
}

@end
