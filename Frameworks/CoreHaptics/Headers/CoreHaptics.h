/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREHAPTICS_H
#define EDEN_COREHAPTICS_H

#import <Foundation/Foundation.h>

#if !defined(CH_EXPORT)
#if defined(__cplusplus)
#define CH_EXPORT __attribute__((visibility("default"))) extern "C"
#else
#define CH_EXPORT __attribute__((visibility("default"))) extern
#endif
#endif

typedef NSString *CHHapticEventParameterID;
typedef NSString *CHHapticDynamicParameterID;
typedef NSString *CHHapticEventType;
typedef NSString *CHHapticPatternKey;
typedef NSUInteger CHHapticAudioResourceID;

CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDHapticIntensity;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDHapticSharpness;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDAttackTime;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDDecayTime;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDReleaseTime;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDSustained;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDAudioVolume;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDAudioPitch;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDAudioPan;
CH_EXPORT CHHapticEventParameterID const CHHapticEventParameterIDAudioBrightness;

CH_EXPORT CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticIntensityControl;
CH_EXPORT CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticSharpnessControl;
CH_EXPORT CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticAttackTimeControl;
CH_EXPORT CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticDecayTimeControl;
CH_EXPORT CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticReleaseTimeControl;

CH_EXPORT CHHapticEventType const CHHapticEventTypeHapticTransient;
CH_EXPORT CHHapticEventType const CHHapticEventTypeHapticContinuous;
CH_EXPORT CHHapticEventType const CHHapticEventTypeAudioContinuous;
CH_EXPORT CHHapticEventType const CHHapticEventTypeAudioCustom;

CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyVersion;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyPattern;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyEvent;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyEventType;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyTime;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyEventDuration;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyEventParameters;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyParameter;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyParameterID;
CH_EXPORT CHHapticPatternKey const CHHapticPatternKeyParameterValue;

CH_EXPORT const NSTimeInterval CHHapticTimeImmediate;
CH_EXPORT NSString *const CoreHapticsErrorDomain;

typedef NS_ENUM(NSInteger, CHHapticErrorCode) {
    CHHapticErrorCodeEngineNotRunning = -4805,
    CHHapticErrorCodeOperationNotPermitted = -4806,
    CHHapticErrorCodeEngineStartTimeout = -4808,
    CHHapticErrorCodeNotSupported = -4809,
    CHHapticErrorCodeServerInitFailed = -4810,
    CHHapticErrorCodeServerInterrupted = -4811,
    CHHapticErrorCodeInvalidPatternPlayer = -4812,
    CHHapticErrorCodeInvalidPatternData = -4813,
    CHHapticErrorCodeInvalidPatternDictionary = -4814,
    CHHapticErrorCodeInvalidAudioSession = -4815,
    CHHapticErrorCodeInvalidEngineParameter = -4816,
    CHHapticErrorCodeInvalidParameterType = -4820,
    CHHapticErrorCodeInvalidEventType = -4821,
    CHHapticErrorCodeInvalidEventTime = -4822,
    CHHapticErrorCodeInvalidEventDuration = -4823,
    CHHapticErrorCodeInvalidAudioResource = -4824,
    CHHapticErrorCodeResourceNotAvailable = -4825,
    CHHapticErrorCodeBadEventEntry = -4830,
    CHHapticErrorCodeBadParameterEntry = -4831,
    CHHapticErrorCodeInvalidTime = -4840,
    CHHapticErrorCodeFileNotFound = -4851,
    CHHapticErrorCodeInsufficientPower = -4897,
    CHHapticErrorCodeUnknownError = -4898,
    CHHapticErrorCodeMemoryError = -4899,
};

typedef NS_ENUM(NSInteger, CHHapticEngineFinishedAction) {
    CHHapticEngineFinishedActionStopEngine = 1,
    CHHapticEngineFinishedActionLeaveEngineRunning = 2,
};

typedef NS_ENUM(NSInteger, CHHapticEngineStoppedReason) {
    CHHapticEngineStoppedReasonAudioSessionInterrupt = 1,
    CHHapticEngineStoppedReasonApplicationSuspended = 2,
    CHHapticEngineStoppedReasonIdleTimeout = 3,
    CHHapticEngineStoppedReasonNotifyWhenFinished = 4,
    CHHapticEngineStoppedReasonEngineDestroyed = 5,
    CHHapticEngineStoppedReasonGameControllerDisconnect = 6,
    CHHapticEngineStoppedReasonSystemError = -1,
};

typedef void (^CHHapticCompletionHandler)(NSError *error);
typedef CHHapticEngineFinishedAction (^CHHapticEngineFinishedHandler)(NSError *error);
typedef void (^CHHapticEngineStoppedHandler)(CHHapticEngineStoppedReason stoppedReason);
typedef void (^CHHapticEngineResetHandler)(void);

@protocol CHHapticParameterAttributes <NSObject>
@property(readonly) float minValue;
@property(readonly) float maxValue;
@property(readonly) float defaultValue;
@end

@protocol CHHapticDeviceCapability
@property(readonly) BOOL supportsHaptics;
@property(readonly) BOOL supportsAudio;
- (id<CHHapticParameterAttributes>)attributesForEventParameter:(CHHapticEventParameterID)inParameter
                                                     eventType:(CHHapticEventType)type
                                                         error:(NSError **)outError;
- (id<CHHapticParameterAttributes>)
    attributesForDynamicParameter:(CHHapticDynamicParameterID)inParameter
                            error:(NSError **)outError;
@end

@class CHHapticDynamicParameter;
@class CHHapticParameterCurve;
@class CHHapticPattern;

@protocol CHHapticPatternPlayer <NSObject>
- (BOOL)startAtTime:(NSTimeInterval)time error:(NSError **)outError;
- (BOOL)stopAtTime:(NSTimeInterval)time error:(NSError **)outError;
- (BOOL)sendParameters:(NSArray *)parameters atTime:(NSTimeInterval)time error:(NSError **)outError;
- (BOOL)scheduleParameterCurve:(CHHapticParameterCurve *)parameterCurve
                        atTime:(NSTimeInterval)time
                         error:(NSError **)outError;
- (BOOL)cancelAndReturnError:(NSError **)outError;
@property(readwrite) BOOL isMuted;
@end

__attribute__((visibility("default")))
@interface CHHapticEventParameter : NSObject {
  @protected
    CHHapticEventParameterID _parameterID;
    float _value;
}
@property(readonly) CHHapticEventParameterID parameterID;
@property(readwrite) float value;
- (instancetype)initWithParameterID:(CHHapticEventParameterID)parameterID value:(float)value;
@end

__attribute__((visibility("default")))
@interface CHHapticDynamicParameter : NSObject {
  @protected
    CHHapticDynamicParameterID _parameterID;
    float _value;
    NSTimeInterval _relativeTime;
}
@property(readonly) CHHapticDynamicParameterID parameterID;
@property(readwrite) float value;
@property(readwrite) NSTimeInterval relativeTime;
- (instancetype)initWithParameterID:(CHHapticDynamicParameterID)parameterID
                              value:(float)value
                       relativeTime:(NSTimeInterval)time;
@end

__attribute__((visibility("default")))
@interface CHHapticParameterCurveControlPoint : NSObject {
  @protected
    NSTimeInterval _relativeTime;
    float _value;
}
@property(readwrite) NSTimeInterval relativeTime;
@property(readwrite) float value;
- (instancetype)initWithRelativeTime:(NSTimeInterval)time value:(float)value;
@end

__attribute__((visibility("default")))
@interface CHHapticParameterCurve : NSObject {
  @protected
    CHHapticDynamicParameterID _parameterID;
    NSTimeInterval _relativeTime;
    NSArray *_controlPoints;
}
@property(readonly) CHHapticDynamicParameterID parameterID;
@property(readwrite) NSTimeInterval relativeTime;
@property(readonly) NSArray *controlPoints;
- (instancetype)initWithParameterID:(CHHapticDynamicParameterID)parameterID
                      controlPoints:(NSArray *)controlPoints
                       relativeTime:(NSTimeInterval)relativeTime;
@end

__attribute__((visibility("default")))
@interface CHHapticEvent : NSObject {
  @protected
    CHHapticEventType _type;
    NSArray *_eventParameters;
    NSTimeInterval _relativeTime;
    NSTimeInterval _duration;
}
@property(readonly) CHHapticEventType type;
@property(readonly) NSArray *eventParameters;
@property(readwrite) NSTimeInterval relativeTime;
@property(readwrite) NSTimeInterval duration;
- (instancetype)initWithEventType:(CHHapticEventType)type
                       parameters:(NSArray *)eventParams
                     relativeTime:(NSTimeInterval)time;
- (instancetype)initWithEventType:(CHHapticEventType)type
                       parameters:(NSArray *)eventParams
                     relativeTime:(NSTimeInterval)time
                         duration:(NSTimeInterval)duration;
@end

__attribute__((visibility("default")))
@interface CHHapticPattern : NSObject {
  @protected
    NSArray *_events;
    NSArray *_parameters;
    NSArray *_parameterCurves;
    NSTimeInterval _duration;
}
@property(readonly, nonatomic) NSTimeInterval duration;
- (instancetype)initWithEvents:(NSArray *)events
                    parameters:(NSArray *)parameters
                         error:(NSError **)outError;
- (instancetype)initWithEvents:(NSArray *)events
               parameterCurves:(NSArray *)parameterCurves
                         error:(NSError **)outError;
- (instancetype)initWithDictionary:(NSDictionary *)patternDict error:(NSError **)outError;
- (instancetype)initWithContentsOfURL:(NSURL *)ahapURL error:(NSError **)outError;
- (NSDictionary *)exportDictionaryAndReturnError:(NSError **)outError;
@end

__attribute__((visibility("default")))
@interface CHHapticEngine : NSObject {
  @protected
    CHHapticEngineStoppedHandler _stoppedHandler;
    CHHapticEngineResetHandler _resetHandler;
    BOOL _playsHapticsOnly;
    BOOL _playsAudioOnly;
    BOOL _isMutedForAudio;
    BOOL _isMutedForHaptics;
    BOOL _autoShutdownEnabled;
}
+ (id<CHHapticDeviceCapability>)capabilitiesForHardware;
@property(readonly) NSTimeInterval currentTime;
@property(readwrite, copy) CHHapticEngineStoppedHandler stoppedHandler;
@property(readwrite, copy) CHHapticEngineResetHandler resetHandler;
@property(readwrite, nonatomic) BOOL playsHapticsOnly;
@property(readwrite, nonatomic) BOOL playsAudioOnly;
@property(readwrite, nonatomic) BOOL isMutedForAudio;
@property(readwrite, nonatomic) BOOL isMutedForHaptics;
@property(nonatomic, getter=isAutoShutdownEnabled) BOOL autoShutdownEnabled;
- (instancetype)initAndReturnError:(NSError **)outError;
- (void)startWithCompletionHandler:(CHHapticCompletionHandler)completionHandler;
- (BOOL)startAndReturnError:(NSError **)outError;
- (void)stopWithCompletionHandler:(CHHapticCompletionHandler)completionHandler;
- (void)notifyWhenPlayersFinished:(CHHapticEngineFinishedHandler)finishedHandler;
- (id<CHHapticPatternPlayer>)createPlayerWithPattern:(CHHapticPattern *)pattern
                                               error:(NSError **)outError;
@end

#endif /* EDEN_COREHAPTICS_H */
