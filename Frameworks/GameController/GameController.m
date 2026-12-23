/* SPDX-License-Identifier: MPL-2.0 */
#import "Headers/GameController.h"

/* -------------------------------------------------------------------------- */
/* Exported constants (verified against host macOS GameController.framework)  */
/* -------------------------------------------------------------------------- */

NSString *const GCControllerDidConnectNotification = @"GCControllerDidConnectNotification";
NSString *const GCControllerDidDisconnectNotification = @"GCControllerDidDisconnectNotification";
NSString *const GCControllerDidBecomeCurrentNotification =
    @"GCControllerDidBecomeCurrentNotification";
NSString *const GCControllerDidStopBeingCurrentNotification =
    @"GCControllerDidStopBeingCurrentNotification";
NSString *const GCControllerUserCustomizationsDidChangeNotification =
    @"GCControllerUserCustomizationsDidChangeNotification";

GCHapticsLocality const GCHapticsLocalityDefault = @"Default";
GCHapticsLocality const GCHapticsLocalityAll = @"All";
GCHapticsLocality const GCHapticsLocalityHandles = @"Handles";
GCHapticsLocality const GCHapticsLocalityLeftHandle = @"Left Handle";
GCHapticsLocality const GCHapticsLocalityRightHandle = @"Right Handle";
GCHapticsLocality const GCHapticsLocalityTriggers = @"Triggers";
GCHapticsLocality const GCHapticsLocalityLeftTrigger = @"Left Trigger";
GCHapticsLocality const GCHapticsLocalityRightTrigger = @"Right Trigger";

const float GCHapticDurationInfinite = 1000000.0f;

/* -------------------------------------------------------------------------- */
/* GCControllerElement                                                        */
/* -------------------------------------------------------------------------- */

@implementation GCControllerElement

@synthesize collection = _collection;
@synthesize analog = _analog;
@synthesize boundToSystemGesture = _boundToSystemGesture;
@synthesize sfSymbolsName = _sfSymbolsName;
@synthesize localizedName = _localizedName;

- (void)dealloc {
    [_sfSymbolsName release];
    [_localizedName release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* GCControllerAxisInput                                                      */
/* -------------------------------------------------------------------------- */

@implementation GCControllerAxisInput

@synthesize valueChangedHandler = _valueChangedHandler;
@synthesize value = _value;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _analog = YES;
        _value = 0.0f;
    }
    return self;
}

- (void)dealloc {
    [_valueChangedHandler release];
    [super dealloc];
}

- (void)setValue:(float)value {
    if (value < -1.0f) {
        value = -1.0f;
    } else if (value > 1.0f) {
        value = 1.0f;
    }
    _value = value;
}

@end

/* -------------------------------------------------------------------------- */
/* GCControllerButtonInput                                                    */
/* -------------------------------------------------------------------------- */

@implementation GCControllerButtonInput

@synthesize valueChangedHandler = _valueChangedHandler;
@synthesize pressedChangedHandler = _pressedChangedHandler;
@synthesize touchedChangedHandler = _touchedChangedHandler;
@synthesize value = _value;
@synthesize pressed = _pressed;
@synthesize touched = _touched;

- (void)dealloc {
    [_valueChangedHandler release];
    [_pressedChangedHandler release];
    [_touchedChangedHandler release];
    [super dealloc];
}

- (void)setValue:(float)value {
    if (value < 0.0f) {
        value = 0.0f;
    } else if (value > 1.0f) {
        value = 1.0f;
    }
    _value = value;
    _pressed = (value > 0.0f);
}

@end

/* -------------------------------------------------------------------------- */
/* GCControllerDirectionPad                                                   */
/* -------------------------------------------------------------------------- */

@implementation GCControllerDirectionPad

@synthesize valueChangedHandler = _valueChangedHandler;
@synthesize xAxis = _xAxis;
@synthesize yAxis = _yAxis;
@synthesize up = _up;
@synthesize down = _down;
@synthesize left = _left;
@synthesize right = _right;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _analog = YES;
        _xAxis = [[GCControllerAxisInput alloc] init];
        _yAxis = [[GCControllerAxisInput alloc] init];
        _up = [[GCControllerButtonInput alloc] init];
        _down = [[GCControllerButtonInput alloc] init];
        _left = [[GCControllerButtonInput alloc] init];
        _right = [[GCControllerButtonInput alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_valueChangedHandler release];
    [_xAxis release];
    [_yAxis release];
    [_up release];
    [_down release];
    [_left release];
    [_right release];
    [super dealloc];
}

- (void)setValueForXAxis:(float)xAxis yAxis:(float)yAxis {
    [_xAxis setValue:xAxis];
    [_yAxis setValue:yAxis];
    [_right setValue:(xAxis > 0.0f) ? xAxis : 0.0f];
    [_left setValue:(xAxis < 0.0f) ? -xAxis : 0.0f];
    [_up setValue:(yAxis > 0.0f) ? yAxis : 0.0f];
    [_down setValue:(yAxis < 0.0f) ? -yAxis : 0.0f];
}

@end

/* -------------------------------------------------------------------------- */
/* GCDualSenseAdaptiveTrigger                                                 */
/* -------------------------------------------------------------------------- */

@implementation GCDualSenseAdaptiveTrigger

@synthesize mode = _mode;
@synthesize status = _status;
@synthesize armPosition = _armPosition;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _analog = YES;
        _mode = 0;
        _status = 0;
        _armPosition = 0.0f;
    }
    return self;
}

- (void)setModeOff {
    _mode = 0;
}

@end

/* -------------------------------------------------------------------------- */
/* GCDeviceBattery                                                            */
/* -------------------------------------------------------------------------- */

@implementation GCDeviceBattery

@synthesize batteryLevel = _batteryLevel;
@synthesize batteryState = _batteryState;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _batteryLevel = 0.0f;
        _batteryState = GCDeviceBatteryStateUnknown;
    }
    return self;
}

@end

/* -------------------------------------------------------------------------- */
/* GCDeviceHaptics                                                            */
/* -------------------------------------------------------------------------- */

@implementation GCDeviceHaptics

@synthesize supportedLocalities = _supportedLocalities;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _supportedLocalities =
            [[NSSet alloc] initWithObjects:GCHapticsLocalityDefault, GCHapticsLocalityAll, nil];
    }
    return self;
}

- (void)dealloc {
    [_supportedLocalities release];
    [super dealloc];
}

- (CHHapticEngine *)createEngineWithLocality:(GCHapticsLocality)locality {
    (void)locality;
    return nil;
}

@end

/* -------------------------------------------------------------------------- */
/* GCPhysicalInputProfile                                                     */
/* -------------------------------------------------------------------------- */

@implementation GCPhysicalInputProfile

@synthesize device = _device;
@synthesize lastEventTimestamp = _lastEventTimestamp;
@synthesize hasRemappedElements = _hasRemappedElements;
@synthesize valueDidChangeHandler = _valueDidChangeHandler;
@synthesize elements = _elements;
@synthesize buttons = _buttons;
@synthesize axes = _axes;
@synthesize dpads = _dpads;
@synthesize touchpads = _touchpads;

- (instancetype)_initWithDevice:(id<GCDevice>)device {
    self = [super init];
    if (self != nil) {
        _device = device;
        _lastEventTimestamp = 0.0;
        _hasRemappedElements = NO;
        _elements = [[NSDictionary alloc] init];
        _buttons = [[NSDictionary alloc] init];
        _axes = [[NSDictionary alloc] init];
        _dpads = [[NSDictionary alloc] init];
        _touchpads = [[NSDictionary alloc] init];
    }
    return self;
}

- (instancetype)init {
    return [self _initWithDevice:nil];
}

- (void)dealloc {
    [_valueDidChangeHandler release];
    [_elements release];
    [_buttons release];
    [_axes release];
    [_dpads release];
    [_touchpads release];
    [super dealloc];
}

- (NSSet *)allElements {
    return [NSSet setWithArray:[_elements allValues]];
}

- (NSSet *)allButtons {
    return [NSSet setWithArray:[_buttons allValues]];
}

- (NSSet *)allAxes {
    return [NSSet setWithArray:[_axes allValues]];
}

- (NSSet *)allDpads {
    return [NSSet setWithArray:[_dpads allValues]];
}

- (NSSet *)allTouchpads {
    return [NSSet setWithArray:[_touchpads allValues]];
}

- (GCControllerElement *)objectForKeyedSubscript:(NSString *)key {
    if (key == nil) {
        return nil;
    }
    return [_elements objectForKey:key];
}

- (instancetype)capture {
    return [[[self class] alloc] init];
}

- (void)setStateFromPhysicalInput:(GCPhysicalInputProfile *)physicalInput {
    (void)physicalInput;
}

- (NSString *)mappedElementAliasForPhysicalInputName:(NSString *)inputName {
    return inputName ? inputName : @"";
}

- (NSSet *)mappedPhysicalInputNamesForElementAlias:(NSString *)elementAlias {
    if (elementAlias == nil) {
        return [NSSet set];
    }
    return [NSSet setWithObject:elementAlias];
}

@end

/* -------------------------------------------------------------------------- */
/* GCExtendedGamepad                                                          */
/* -------------------------------------------------------------------------- */

@implementation GCExtendedGamepad

@synthesize valueChangedHandler = _valueChangedHandler;
@synthesize dpad = _dpad;
@synthesize buttonA = _buttonA;
@synthesize buttonB = _buttonB;
@synthesize buttonX = _buttonX;
@synthesize buttonY = _buttonY;
@synthesize buttonMenu = _buttonMenu;
@synthesize buttonOptions = _buttonOptions;
@synthesize buttonHome = _buttonHome;
@synthesize leftThumbstick = _leftThumbstick;
@synthesize rightThumbstick = _rightThumbstick;
@synthesize leftShoulder = _leftShoulder;
@synthesize rightShoulder = _rightShoulder;
@synthesize leftTrigger = _leftTrigger;
@synthesize rightTrigger = _rightTrigger;
@synthesize leftThumbstickButton = _leftThumbstickButton;
@synthesize rightThumbstickButton = _rightThumbstickButton;

- (instancetype)_initWithDevice:(id<GCDevice>)device {
    self = [super _initWithDevice:device];
    if (self != nil) {
        _dpad = [[GCControllerDirectionPad alloc] init];
        _buttonA = [[GCControllerButtonInput alloc] init];
        _buttonB = [[GCControllerButtonInput alloc] init];
        _buttonX = [[GCControllerButtonInput alloc] init];
        _buttonY = [[GCControllerButtonInput alloc] init];
        _buttonMenu = [[GCControllerButtonInput alloc] init];
        _buttonOptions = [[GCControllerButtonInput alloc] init];
        _buttonHome = [[GCControllerButtonInput alloc] init];
        _leftThumbstick = [[GCControllerDirectionPad alloc] init];
        _rightThumbstick = [[GCControllerDirectionPad alloc] init];
        _leftShoulder = [[GCControllerButtonInput alloc] init];
        _rightShoulder = [[GCControllerButtonInput alloc] init];
        _leftTrigger = [[GCControllerButtonInput alloc] init];
        _rightTrigger = [[GCControllerButtonInput alloc] init];
        _leftThumbstickButton = [[GCControllerButtonInput alloc] init];
        _rightThumbstickButton = [[GCControllerButtonInput alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_valueChangedHandler release];
    [_dpad release];
    [_buttonA release];
    [_buttonB release];
    [_buttonX release];
    [_buttonY release];
    [_buttonMenu release];
    [_buttonOptions release];
    [_buttonHome release];
    [_leftThumbstick release];
    [_rightThumbstick release];
    [_leftShoulder release];
    [_rightShoulder release];
    [_leftTrigger release];
    [_rightTrigger release];
    [_leftThumbstickButton release];
    [_rightThumbstickButton release];
    [super dealloc];
}

- (GCController *)controller {
    return (GCController *)_device;
}

- (void)setStateFromExtendedGamepad:(GCExtendedGamepad *)extendedGamepad {
    if (extendedGamepad == nil) {
        return;
    }
    [_buttonA setValue:extendedGamepad.buttonA.value];
    [_buttonB setValue:extendedGamepad.buttonB.value];
    [_buttonX setValue:extendedGamepad.buttonX.value];
    [_buttonY setValue:extendedGamepad.buttonY.value];
    [_buttonMenu setValue:extendedGamepad.buttonMenu.value];
    [_buttonOptions setValue:extendedGamepad.buttonOptions.value];
    [_buttonHome setValue:extendedGamepad.buttonHome.value];
    [_leftShoulder setValue:extendedGamepad.leftShoulder.value];
    [_rightShoulder setValue:extendedGamepad.rightShoulder.value];
    [_leftTrigger setValue:extendedGamepad.leftTrigger.value];
    [_rightTrigger setValue:extendedGamepad.rightTrigger.value];
    [_leftThumbstickButton setValue:extendedGamepad.leftThumbstickButton.value];
    [_rightThumbstickButton setValue:extendedGamepad.rightThumbstickButton.value];
    [_dpad setValueForXAxis:extendedGamepad.dpad.xAxis.value
                      yAxis:extendedGamepad.dpad.yAxis.value];
    [_leftThumbstick setValueForXAxis:extendedGamepad.leftThumbstick.xAxis.value
                                yAxis:extendedGamepad.leftThumbstick.yAxis.value];
    [_rightThumbstick setValueForXAxis:extendedGamepad.rightThumbstick.xAxis.value
                                 yAxis:extendedGamepad.rightThumbstick.yAxis.value];
}

@end

/* -------------------------------------------------------------------------- */
/* GCDualSenseGamepad                                                         */
/* -------------------------------------------------------------------------- */

@implementation GCDualSenseGamepad

@synthesize touchpadButton = _touchpadButton;
@synthesize touchpadPrimary = _touchpadPrimary;
@synthesize touchpadSecondary = _touchpadSecondary;

- (instancetype)_initWithDevice:(id<GCDevice>)device {
    self = [super _initWithDevice:device];
    if (self != nil) {
        _touchpadButton = [[GCControllerButtonInput alloc] init];
        _touchpadPrimary = [[GCControllerDirectionPad alloc] init];
        _touchpadSecondary = [[GCControllerDirectionPad alloc] init];
        _dsLeftTrigger = [[GCDualSenseAdaptiveTrigger alloc] init];
        _dsRightTrigger = [[GCDualSenseAdaptiveTrigger alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_touchpadButton release];
    [_touchpadPrimary release];
    [_touchpadSecondary release];
    [_dsLeftTrigger release];
    [_dsRightTrigger release];
    [super dealloc];
}

- (GCDualSenseAdaptiveTrigger *)leftTrigger {
    return _dsLeftTrigger;
}

- (GCDualSenseAdaptiveTrigger *)rightTrigger {
    return _dsRightTrigger;
}

@end

/* -------------------------------------------------------------------------- */
/* GCDualShockGamepad                                                         */
/* -------------------------------------------------------------------------- */

@implementation GCDualShockGamepad

@synthesize touchpadButton = _touchpadButton;
@synthesize touchpadPrimary = _touchpadPrimary;
@synthesize touchpadSecondary = _touchpadSecondary;

- (instancetype)_initWithDevice:(id<GCDevice>)device {
    self = [super _initWithDevice:device];
    if (self != nil) {
        _touchpadButton = [[GCControllerButtonInput alloc] init];
        _touchpadPrimary = [[GCControllerDirectionPad alloc] init];
        _touchpadSecondary = [[GCControllerDirectionPad alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_touchpadButton release];
    [_touchpadPrimary release];
    [_touchpadSecondary release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* GCXboxGamepad                                                              */
/* -------------------------------------------------------------------------- */

@implementation GCXboxGamepad

@synthesize paddleButton1 = _paddleButton1;
@synthesize paddleButton2 = _paddleButton2;
@synthesize paddleButton3 = _paddleButton3;
@synthesize paddleButton4 = _paddleButton4;
@synthesize buttonShare = _buttonShare;

- (instancetype)_initWithDevice:(id<GCDevice>)device {
    self = [super _initWithDevice:device];
    if (self != nil) {
        _buttonShare = [[GCControllerButtonInput alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_paddleButton1 release];
    [_paddleButton2 release];
    [_paddleButton3 release];
    [_paddleButton4 release];
    [_buttonShare release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* GCController                                                               */
/* -------------------------------------------------------------------------- */

static BOOL g_shouldMonitorBackgroundEvents = NO;

@implementation GCController

@synthesize vendorName = _vendorName;
@synthesize productCategory = _productCategory;
@synthesize controllerPausedHandler = _controllerPausedHandler;
@synthesize attachedToDevice = _attachedToDevice;
@synthesize snapshot = _snapshot;
@synthesize playerIndex = _playerIndex;
@synthesize battery = _battery;
@synthesize extendedGamepad = _extendedGamepad;
@synthesize light = _light;
@synthesize haptics = _haptics;
@synthesize motion = _motion;

+ (NSArray *)controllers {
    return [NSArray array];
}

+ (GCController *)current {
    return nil;
}

+ (BOOL)shouldMonitorBackgroundEvents {
    @synchronized(self) {
        return g_shouldMonitorBackgroundEvents;
    }
}

+ (void)setShouldMonitorBackgroundEvents:(BOOL)shouldMonitor {
    @synchronized(self) {
        g_shouldMonitorBackgroundEvents = shouldMonitor;
    }
}

+ (BOOL)supportsHIDDevice:(void *)device {
    (void)device;
    return NO;
}

+ (void)startWirelessControllerDiscoveryWithCompletionHandler:(void (^)(void))completionHandler {
    (void)completionHandler;
}

+ (void)stopWirelessControllerDiscovery {
}

- (instancetype)_initSnapshotWithVendorName:(NSString *)vendorName {
    self = [super init];
    if (self != nil) {
        _handlerQueue = dispatch_get_main_queue();
        dispatch_retain(_handlerQueue);
        _vendorName = [vendorName copy];
        _productCategory = [@"MFi" copy];
        _playerIndex = GCControllerPlayerIndex1;
        _attachedToDevice = NO;
        _snapshot = YES;
        _extendedGamepad = [[GCExtendedGamepad alloc] _initWithDevice:self];
    }
    return self;
}

+ (GCController *)controllerWithExtendedGamepad {
    return [[[GCController alloc] _initSnapshotWithVendorName:@"ExtendedGamepad"] autorelease];
}

+ (GCController *)controllerWithMicroGamepad {
    return [[[GCController alloc] _initSnapshotWithVendorName:@"MicroGamepad"] autorelease];
}

- (void)dealloc {
    if (_handlerQueue != NULL) {
        dispatch_release(_handlerQueue);
    }
    [_vendorName release];
    [_productCategory release];
    [_controllerPausedHandler release];
    [_battery release];
    [_extendedGamepad release];
    [_light release];
    [_haptics release];
    [_motion release];
    [super dealloc];
}

- (dispatch_queue_t)handlerQueue {
    @synchronized(self) {
        return _handlerQueue;
    }
}

- (void)setHandlerQueue:(dispatch_queue_t)handlerQueue {
    @synchronized(self) {
        dispatch_queue_t next = handlerQueue ? handlerQueue : dispatch_get_main_queue();
        if (next != _handlerQueue) {
            dispatch_retain(next);
            if (_handlerQueue != NULL) {
                dispatch_release(_handlerQueue);
            }
            _handlerQueue = next;
        }
    }
}

- (GCPhysicalInputProfile *)physicalInputProfile {
    return _extendedGamepad;
}

- (id)gamepad {
    return nil;
}

- (id)microGamepad {
    return nil;
}

- (GCController *)capture {
    GCController *copy = [GCController controllerWithExtendedGamepad];
    [copy.extendedGamepad setStateFromExtendedGamepad:_extendedGamepad];
    return copy;
}

@end
