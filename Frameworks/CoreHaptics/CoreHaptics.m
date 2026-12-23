/* SPDX-License-Identifier: MPL-2.0 */
#import "Headers/CoreHaptics.h"
#include <dispatch/dispatch.h>

/* -------------------------------------------------------------------------- */
/* Exported constants (verified against host macOS CoreHaptics.framework)     */
/* -------------------------------------------------------------------------- */

CHHapticEventParameterID const CHHapticEventParameterIDHapticIntensity = @"HapticIntensity";
CHHapticEventParameterID const CHHapticEventParameterIDHapticSharpness = @"HapticSharpness";
CHHapticEventParameterID const CHHapticEventParameterIDAttackTime = @"AttackTime";
CHHapticEventParameterID const CHHapticEventParameterIDDecayTime = @"DecayTime";
CHHapticEventParameterID const CHHapticEventParameterIDReleaseTime = @"ReleaseTime";
CHHapticEventParameterID const CHHapticEventParameterIDSustained = @"Sustained";
CHHapticEventParameterID const CHHapticEventParameterIDAudioVolume = @"AudioVolume";
CHHapticEventParameterID const CHHapticEventParameterIDAudioPitch = @"AudioPitch";
CHHapticEventParameterID const CHHapticEventParameterIDAudioPan = @"AudioPan";
CHHapticEventParameterID const CHHapticEventParameterIDAudioBrightness = @"AudioBrightness";

CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticIntensityControl =
    @"HapticIntensityControl";
CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticSharpnessControl =
    @"HapticSharpnessControl";
CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticAttackTimeControl =
    @"HapticAttackTimeControl";
CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticDecayTimeControl =
    @"HapticDecayTimeControl";
CHHapticDynamicParameterID const CHHapticDynamicParameterIDHapticReleaseTimeControl =
    @"HapticReleaseTimeControl";

CHHapticEventType const CHHapticEventTypeHapticTransient = @"HapticTransient";
CHHapticEventType const CHHapticEventTypeHapticContinuous = @"HapticContinuous";
CHHapticEventType const CHHapticEventTypeAudioContinuous = @"AudioContinuous";
CHHapticEventType const CHHapticEventTypeAudioCustom = @"AudioCustom";

CHHapticPatternKey const CHHapticPatternKeyVersion = @"Version";
CHHapticPatternKey const CHHapticPatternKeyPattern = @"Pattern";
CHHapticPatternKey const CHHapticPatternKeyEvent = @"Event";
CHHapticPatternKey const CHHapticPatternKeyEventType = @"EventType";
CHHapticPatternKey const CHHapticPatternKeyTime = @"Time";
CHHapticPatternKey const CHHapticPatternKeyEventDuration = @"EventDuration";
CHHapticPatternKey const CHHapticPatternKeyEventParameters = @"EventParameters";
CHHapticPatternKey const CHHapticPatternKeyParameter = @"Parameter";
CHHapticPatternKey const CHHapticPatternKeyParameterID = @"ParameterID";
CHHapticPatternKey const CHHapticPatternKeyParameterValue = @"ParameterValue";

const NSTimeInterval CHHapticTimeImmediate = 0.0;
NSString *const CoreHapticsErrorDomain = @"com.apple.CoreHaptics";

static NSError *ch_make_error(CHHapticErrorCode code) {
    return [NSError errorWithDomain:CoreHapticsErrorDomain code:code userInfo:nil];
}

/* -------------------------------------------------------------------------- */
/* Internal capability & parameter attribute objects                          */
/* -------------------------------------------------------------------------- */

@interface _CHHapticParameterAttributes : NSObject <CHHapticParameterAttributes> {
    float _minValue;
    float _maxValue;
    float _defaultValue;
}
- (instancetype)initWithMin:(float)minVal max:(float)maxVal defaultValue:(float)defVal;
@end

@implementation _CHHapticParameterAttributes

- (instancetype)initWithMin:(float)minVal max:(float)maxVal defaultValue:(float)defVal {
    self = [super init];
    if (self != nil) {
        _minValue = minVal;
        _maxValue = maxVal;
        _defaultValue = defVal;
    }
    return self;
}

- (float)minValue {
    return _minValue;
}

- (float)maxValue {
    return _maxValue;
}

- (float)defaultValue {
    return _defaultValue;
}

@end

@interface _CHHapticDeviceCapability : NSObject <CHHapticDeviceCapability>
@end

@implementation _CHHapticDeviceCapability

- (BOOL)supportsHaptics {
    return NO;
}

- (BOOL)supportsAudio {
    return NO;
}

- (id<CHHapticParameterAttributes>)attributesForEventParameter:(CHHapticEventParameterID)inParameter
                                                     eventType:(CHHapticEventType)type
                                                         error:(NSError **)outError {
    (void)inParameter;
    (void)type;
    if (outError != NULL) {
        *outError = nil;
    }
    return [[[_CHHapticParameterAttributes alloc] initWithMin:0.0f max:1.0f
                                                 defaultValue:0.5f] autorelease];
}

- (id<CHHapticParameterAttributes>)
    attributesForDynamicParameter:(CHHapticDynamicParameterID)inParameter
                            error:(NSError **)outError {
    (void)inParameter;
    if (outError != NULL) {
        *outError = nil;
    }
    return [[[_CHHapticParameterAttributes alloc] initWithMin:0.0f max:1.0f
                                                 defaultValue:1.0f] autorelease];
}

@end

/* -------------------------------------------------------------------------- */
/* CHHapticEventParameter                                                     */
/* -------------------------------------------------------------------------- */

@implementation CHHapticEventParameter

@synthesize parameterID = _parameterID;
@synthesize value = _value;

- (instancetype)initWithParameterID:(CHHapticEventParameterID)parameterID value:(float)value {
    self = [super init];
    if (self != nil) {
        _parameterID = [parameterID copy];
        _value = value;
    }
    return self;
}

- (void)dealloc {
    [_parameterID release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* CHHapticDynamicParameter                                                   */
/* -------------------------------------------------------------------------- */

@implementation CHHapticDynamicParameter

@synthesize parameterID = _parameterID;
@synthesize value = _value;
@synthesize relativeTime = _relativeTime;

- (instancetype)initWithParameterID:(CHHapticDynamicParameterID)parameterID
                              value:(float)value
                       relativeTime:(NSTimeInterval)time {
    self = [super init];
    if (self != nil) {
        _parameterID = [parameterID copy];
        _value = value;
        _relativeTime = time;
    }
    return self;
}

- (void)dealloc {
    [_parameterID release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* CHHapticParameterCurveControlPoint & CHHapticParameterCurve                */
/* -------------------------------------------------------------------------- */

@implementation CHHapticParameterCurveControlPoint

@synthesize relativeTime = _relativeTime;
@synthesize value = _value;

- (instancetype)initWithRelativeTime:(NSTimeInterval)time value:(float)value {
    self = [super init];
    if (self != nil) {
        _relativeTime = time;
        _value = value;
    }
    return self;
}

@end

@implementation CHHapticParameterCurve

@synthesize parameterID = _parameterID;
@synthesize relativeTime = _relativeTime;
@synthesize controlPoints = _controlPoints;

- (instancetype)initWithParameterID:(CHHapticDynamicParameterID)parameterID
                      controlPoints:(NSArray *)controlPoints
                       relativeTime:(NSTimeInterval)relativeTime {
    self = [super init];
    if (self != nil) {
        _parameterID = [parameterID copy];
        _controlPoints = controlPoints ? [controlPoints copy] : [[NSArray alloc] init];
        _relativeTime = relativeTime;
    }
    return self;
}

- (void)dealloc {
    [_parameterID release];
    [_controlPoints release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* CHHapticEvent                                                              */
/* -------------------------------------------------------------------------- */

@implementation CHHapticEvent

@synthesize type = _type;
@synthesize eventParameters = _eventParameters;
@synthesize relativeTime = _relativeTime;
@synthesize duration = _duration;

- (instancetype)initWithEventType:(CHHapticEventType)type
                       parameters:(NSArray *)eventParams
                     relativeTime:(NSTimeInterval)time
                         duration:(NSTimeInterval)duration {
    self = [super init];
    if (self != nil) {
        _type = [type copy];
        _eventParameters = eventParams ? [eventParams copy] : [[NSArray alloc] init];
        _relativeTime = time;
        _duration = duration;
    }
    return self;
}

- (instancetype)initWithEventType:(CHHapticEventType)type
                       parameters:(NSArray *)eventParams
                     relativeTime:(NSTimeInterval)time {
    return [self initWithEventType:type parameters:eventParams relativeTime:time duration:0.0];
}

- (void)dealloc {
    [_type release];
    [_eventParameters release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* CHHapticPattern                                                            */
/* -------------------------------------------------------------------------- */

@implementation CHHapticPattern

@synthesize duration = _duration;

- (void)_computeDuration {
    NSTimeInterval maxEnd = 0.0;
    for (CHHapticEvent *ev in _events) {
        NSTimeInterval end = ev.relativeTime + ev.duration;
        if (end > maxEnd) {
            maxEnd = end;
        }
    }
    _duration = maxEnd;
}

- (instancetype)initWithEvents:(NSArray *)events
                    parameters:(NSArray *)parameters
                         error:(NSError **)outError {
    if (outError != NULL) {
        *outError = nil;
    }
    self = [super init];
    if (self != nil) {
        _events = events ? [events copy] : [[NSArray alloc] init];
        _parameters = parameters ? [parameters copy] : [[NSArray alloc] init];
        _parameterCurves = [[NSArray alloc] init];
        [self _computeDuration];
    }
    return self;
}

- (instancetype)initWithEvents:(NSArray *)events
               parameterCurves:(NSArray *)parameterCurves
                         error:(NSError **)outError {
    if (outError != NULL) {
        *outError = nil;
    }
    self = [super init];
    if (self != nil) {
        _events = events ? [events copy] : [[NSArray alloc] init];
        _parameters = [[NSArray alloc] init];
        _parameterCurves = parameterCurves ? [parameterCurves copy] : [[NSArray alloc] init];
        [self _computeDuration];
    }
    return self;
}

- (instancetype)initWithDictionary:(NSDictionary *)patternDict error:(NSError **)outError {
    if (patternDict == nil || ![patternDict isKindOfClass:[NSDictionary class]]) {
        if (outError != NULL) {
            *outError = ch_make_error(CHHapticErrorCodeInvalidPatternDictionary);
        }
        [self release];
        return nil;
    }
    return [self initWithEvents:[NSArray array] parameters:[NSArray array] error:outError];
}

- (instancetype)initWithContentsOfURL:(NSURL *)ahapURL error:(NSError **)outError {
    if (ahapURL == nil) {
        if (outError != NULL) {
            *outError = ch_make_error(CHHapticErrorCodeFileNotFound);
        }
        [self release];
        return nil;
    }
    NSData *data = [NSData dataWithContentsOfURL:ahapURL options:0 error:outError];
    if (data == nil) {
        [self release];
        return nil;
    }
    id obj = [NSJSONSerialization JSONObjectWithData:data options:0 error:outError];
    if (![obj isKindOfClass:[NSDictionary class]]) {
        if (outError != NULL && *outError == nil) {
            *outError = ch_make_error(CHHapticErrorCodeInvalidPatternData);
        }
        [self release];
        return nil;
    }
    return [self initWithDictionary:(NSDictionary *)obj error:outError];
}

- (void)dealloc {
    [_events release];
    [_parameters release];
    [_parameterCurves release];
    [super dealloc];
}

- (NSDictionary *)exportDictionaryAndReturnError:(NSError **)outError {
    if (outError != NULL) {
        *outError = nil;
    }
    NSMutableArray *entries = [NSMutableArray array];
    for (CHHapticEvent *ev in _events) {
        NSMutableArray *epList = [NSMutableArray array];
        for (CHHapticEventParameter *ep in ev.eventParameters) {
            NSDictionary *epDict = [NSDictionary
                dictionaryWithObjectsAndKeys:ep.parameterID, CHHapticPatternKeyParameterID,
                                             [NSNumber numberWithFloat:ep.value],
                                             CHHapticPatternKeyParameterValue, nil];
            [epList addObject:epDict];
        }
        NSMutableDictionary *evDict = [NSMutableDictionary
            dictionaryWithObjectsAndKeys:ev.type, CHHapticPatternKeyEventType,
                                         [NSNumber numberWithDouble:ev.relativeTime],
                                         CHHapticPatternKeyTime, epList,
                                         CHHapticPatternKeyEventParameters, nil];
        if (ev.duration > 0.0) {
            [evDict setObject:[NSNumber numberWithDouble:ev.duration]
                       forKey:CHHapticPatternKeyEventDuration];
        }
        [entries addObject:[NSDictionary dictionaryWithObject:evDict
                                                       forKey:CHHapticPatternKeyEvent]];
    }
    for (CHHapticDynamicParameter *dp in _parameters) {
        NSDictionary *dpDict = [NSDictionary
            dictionaryWithObjectsAndKeys:dp.parameterID, CHHapticPatternKeyParameterID,
                                         [NSNumber numberWithFloat:dp.value],
                                         CHHapticPatternKeyParameterValue,
                                         [NSNumber numberWithDouble:dp.relativeTime],
                                         CHHapticPatternKeyTime, nil];
        [entries addObject:[NSDictionary dictionaryWithObject:dpDict
                                                       forKey:CHHapticPatternKeyParameter]];
    }
    return [NSDictionary dictionaryWithObject:entries forKey:CHHapticPatternKeyPattern];
}

@end

/* -------------------------------------------------------------------------- */
/* CHHapticEngine                                                             */
/* -------------------------------------------------------------------------- */

@implementation CHHapticEngine

@synthesize stoppedHandler = _stoppedHandler;
@synthesize resetHandler = _resetHandler;
@synthesize playsHapticsOnly = _playsHapticsOnly;
@synthesize playsAudioOnly = _playsAudioOnly;
@synthesize isMutedForAudio = _isMutedForAudio;
@synthesize isMutedForHaptics = _isMutedForHaptics;
@synthesize autoShutdownEnabled = _autoShutdownEnabled;

+ (id<CHHapticDeviceCapability>)capabilitiesForHardware {
    static _CHHapticDeviceCapability *sCaps = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sCaps = [[_CHHapticDeviceCapability alloc] init];
    });
    return sCaps;
}

- (instancetype)initAndReturnError:(NSError **)outError {
    if (outError != NULL) {
        *outError = ch_make_error(CHHapticErrorCodeNotSupported);
    }
    [self release];
    return nil;
}

- (void)dealloc {
    [_stoppedHandler release];
    [_resetHandler release];
    [super dealloc];
}

- (NSTimeInterval)currentTime {
    return 0.0;
}

- (void)startWithCompletionHandler:(CHHapticCompletionHandler)completionHandler {
    if (completionHandler != nil) {
        completionHandler(ch_make_error(CHHapticErrorCodeNotSupported));
    }
}

- (BOOL)startAndReturnError:(NSError **)outError {
    if (outError != NULL) {
        *outError = ch_make_error(CHHapticErrorCodeNotSupported);
    }
    return NO;
}

- (void)stopWithCompletionHandler:(CHHapticCompletionHandler)completionHandler {
    if (completionHandler != nil) {
        completionHandler(nil);
    }
}

- (void)notifyWhenPlayersFinished:(CHHapticEngineFinishedHandler)finishedHandler {
    (void)finishedHandler;
}

- (id<CHHapticPatternPlayer>)createPlayerWithPattern:(CHHapticPattern *)pattern
                                               error:(NSError **)outError {
    (void)pattern;
    if (outError != NULL) {
        *outError = ch_make_error(CHHapticErrorCodeNotSupported);
    }
    return nil;
}

@end
