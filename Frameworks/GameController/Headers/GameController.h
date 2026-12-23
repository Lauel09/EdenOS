/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_GAMECONTROLLER_H
#define EDEN_GAMECONTROLLER_H

#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>

#if !defined(GAMECONTROLLER_EXTERN)
#if defined(__cplusplus)
#define GAMECONTROLLER_EXTERN extern "C"
#else
#define GAMECONTROLLER_EXTERN extern
#endif
#endif

#if !defined(GAMECONTROLLER_EXPORT)
#define GAMECONTROLLER_EXPORT __attribute__((visibility("default"))) GAMECONTROLLER_EXTERN
#endif

@class CHHapticEngine;
@class GCController;
@class GCControllerAxisInput;
@class GCControllerButtonInput;
@class GCControllerDirectionPad;
@class GCControllerElement;
@class GCDeviceBattery;
@class GCDeviceHaptics;
@class GCExtendedGamepad;
@class GCPhysicalInputProfile;

/* Notifications */
GAMECONTROLLER_EXPORT NSString *const GCControllerDidConnectNotification;
GAMECONTROLLER_EXPORT NSString *const GCControllerDidDisconnectNotification;
GAMECONTROLLER_EXPORT NSString *const GCControllerDidBecomeCurrentNotification;
GAMECONTROLLER_EXPORT NSString *const GCControllerDidStopBeingCurrentNotification;
GAMECONTROLLER_EXPORT NSString *const GCControllerUserCustomizationsDidChangeNotification;

/* Haptics localities & duration */
typedef NSString *GCHapticsLocality;

GAMECONTROLLER_EXPORT GCHapticsLocality const GCHapticsLocalityDefault;
GAMECONTROLLER_EXPORT GCHapticsLocality const GCHapticsLocalityAll;
GAMECONTROLLER_EXPORT GCHapticsLocality const GCHapticsLocalityHandles;
GAMECONTROLLER_EXPORT GCHapticsLocality const GCHapticsLocalityLeftHandle;
GAMECONTROLLER_EXPORT GCHapticsLocality const GCHapticsLocalityRightHandle;
GAMECONTROLLER_EXPORT GCHapticsLocality const GCHapticsLocalityTriggers;
GAMECONTROLLER_EXPORT GCHapticsLocality const GCHapticsLocalityLeftTrigger;
GAMECONTROLLER_EXPORT GCHapticsLocality const GCHapticsLocalityRightTrigger;

GAMECONTROLLER_EXPORT const float GCHapticDurationInfinite;

typedef NS_ENUM(NSInteger, GCControllerPlayerIndex) {
    GCControllerPlayerIndexUnset = -1,
    GCControllerPlayerIndex1 = 0,
    GCControllerPlayerIndex2,
    GCControllerPlayerIndex3,
    GCControllerPlayerIndex4,
};

typedef NS_ENUM(NSInteger, GCDeviceBatteryState) {
    GCDeviceBatteryStateUnknown = -1,
    GCDeviceBatteryStateDischarging,
    GCDeviceBatteryStateCharging,
    GCDeviceBatteryStateFull,
};

@protocol GCDevice <NSObject>
@property(nonatomic, strong) dispatch_queue_t handlerQueue;
@property(nonatomic, readonly, copy) NSString *vendorName;
@property(nonatomic, readonly) NSString *productCategory;
@property(nonatomic, strong, readonly) GCPhysicalInputProfile *physicalInputProfile;
@end

__attribute__((visibility("default")))
@interface GCControllerElement : NSObject {
  @protected
    GCControllerElement *_collection;
    BOOL _analog;
    BOOL _boundToSystemGesture;
    NSString *_sfSymbolsName;
    NSString *_localizedName;
}
@property(nonatomic, readonly, assign) GCControllerElement *collection;
@property(nonatomic, readonly, getter=isAnalog) BOOL analog;
@property(nonatomic, readonly, getter=isBoundToSystemGesture) BOOL boundToSystemGesture;
@property(nonatomic, copy) NSString *sfSymbolsName;
@property(nonatomic, copy) NSString *localizedName;
@end

typedef void (^GCControllerAxisValueChangedHandler)(GCControllerAxisInput *axis, float value);

__attribute__((visibility("default")))
@interface GCControllerAxisInput : GCControllerElement {
  @protected
    float _value;
    GCControllerAxisValueChangedHandler _valueChangedHandler;
}
@property(nonatomic, copy) GCControllerAxisValueChangedHandler valueChangedHandler;
@property(nonatomic, readonly) float value;
- (void)setValue:(float)value;
@end

typedef void (^GCControllerButtonValueChangedHandler)(GCControllerButtonInput *button, float value,
                                                      BOOL pressed);

__attribute__((visibility("default")))
@interface GCControllerButtonInput : GCControllerElement {
  @protected
    float _value;
    BOOL _pressed;
    BOOL _touched;
    GCControllerButtonValueChangedHandler _valueChangedHandler;
    GCControllerButtonValueChangedHandler _pressedChangedHandler;
    GCControllerButtonValueChangedHandler _touchedChangedHandler;
}
@property(nonatomic, copy) GCControllerButtonValueChangedHandler valueChangedHandler;
@property(nonatomic, copy) GCControllerButtonValueChangedHandler pressedChangedHandler;
@property(nonatomic, copy) GCControllerButtonValueChangedHandler touchedChangedHandler;
@property(nonatomic, readonly) float value;
@property(nonatomic, readonly, getter=isPressed) BOOL pressed;
@property(nonatomic, readonly, getter=isTouched) BOOL touched;
- (void)setValue:(float)value;
@end

typedef void (^GCControllerDirectionPadValueChangedHandler)(GCControllerDirectionPad *dpad,
                                                            float xValue, float yValue);

__attribute__((visibility("default")))
@interface GCControllerDirectionPad : GCControllerElement {
  @protected
    GCControllerAxisInput *_xAxis;
    GCControllerAxisInput *_yAxis;
    GCControllerButtonInput *_up;
    GCControllerButtonInput *_down;
    GCControllerButtonInput *_left;
    GCControllerButtonInput *_right;
    GCControllerDirectionPadValueChangedHandler _valueChangedHandler;
}
@property(nonatomic, copy) GCControllerDirectionPadValueChangedHandler valueChangedHandler;
@property(nonatomic, readonly) GCControllerAxisInput *xAxis;
@property(nonatomic, readonly) GCControllerAxisInput *yAxis;
@property(nonatomic, readonly) GCControllerButtonInput *up;
@property(nonatomic, readonly) GCControllerButtonInput *down;
@property(nonatomic, readonly) GCControllerButtonInput *left;
@property(nonatomic, readonly) GCControllerButtonInput *right;
- (void)setValueForXAxis:(float)xAxis yAxis:(float)yAxis;
@end

__attribute__((visibility("default")))
@interface GCDualSenseAdaptiveTrigger : GCControllerButtonInput {
  @protected
    NSInteger _mode;
    NSInteger _status;
    float _armPosition;
}
@property(nonatomic, readonly) NSInteger mode;
@property(nonatomic, readonly) NSInteger status;
@property(nonatomic, readonly) float armPosition;
- (void)setModeOff;
@end

__attribute__((visibility("default")))
@interface GCDeviceBattery : NSObject {
  @protected
    float _batteryLevel;
    GCDeviceBatteryState _batteryState;
}
@property(nonatomic, readonly) float batteryLevel;
@property(nonatomic, readonly) GCDeviceBatteryState batteryState;
@end

__attribute__((visibility("default")))
@interface GCDeviceHaptics : NSObject {
  @protected
    NSSet *_supportedLocalities;
}
@property(nonatomic, strong, readonly) NSSet *supportedLocalities;
- (CHHapticEngine *)createEngineWithLocality:(GCHapticsLocality)locality;
@end

__attribute__((visibility("default")))
@interface GCPhysicalInputProfile : NSObject {
  @protected
    id<GCDevice> _device;
    NSTimeInterval _lastEventTimestamp;
    BOOL _hasRemappedElements;
    void (^_valueDidChangeHandler)(GCPhysicalInputProfile *profile, GCControllerElement *element);
    NSDictionary *_elements;
    NSDictionary *_buttons;
    NSDictionary *_axes;
    NSDictionary *_dpads;
    NSDictionary *_touchpads;
}
@property(nonatomic, readonly, assign) id<GCDevice> device;
@property(atomic, readonly) NSTimeInterval lastEventTimestamp;
@property(nonatomic, readonly) BOOL hasRemappedElements;
@property(nonatomic, copy) void (^valueDidChangeHandler)(GCPhysicalInputProfile *profile,
                                                         GCControllerElement *element);
@property(nonatomic, readonly, strong) NSDictionary *elements;
@property(nonatomic, readonly, strong) NSDictionary *buttons;
@property(nonatomic, readonly, strong) NSDictionary *axes;
@property(nonatomic, readonly, strong) NSDictionary *dpads;
@property(nonatomic, readonly, strong) NSDictionary *touchpads;
@property(nonatomic, readonly, strong) NSSet *allElements;
@property(nonatomic, readonly, strong) NSSet *allButtons;
@property(nonatomic, readonly, strong) NSSet *allAxes;
@property(nonatomic, readonly, strong) NSSet *allDpads;
@property(nonatomic, readonly, strong) NSSet *allTouchpads;
- (GCControllerElement *)objectForKeyedSubscript:(NSString *)key;
- (instancetype)capture;
- (void)setStateFromPhysicalInput:(GCPhysicalInputProfile *)physicalInput;
- (NSString *)mappedElementAliasForPhysicalInputName:(NSString *)inputName;
- (NSSet *)mappedPhysicalInputNamesForElementAlias:(NSString *)elementAlias;
@end

typedef void (^GCExtendedGamepadValueChangedHandler)(GCExtendedGamepad *gamepad,
                                                     GCControllerElement *element);

__attribute__((visibility("default")))
@interface GCExtendedGamepad : GCPhysicalInputProfile {
  @protected
    GCExtendedGamepadValueChangedHandler _valueChangedHandler;
    GCControllerDirectionPad *_dpad;
    GCControllerButtonInput *_buttonA;
    GCControllerButtonInput *_buttonB;
    GCControllerButtonInput *_buttonX;
    GCControllerButtonInput *_buttonY;
    GCControllerButtonInput *_buttonMenu;
    GCControllerButtonInput *_buttonOptions;
    GCControllerButtonInput *_buttonHome;
    GCControllerDirectionPad *_leftThumbstick;
    GCControllerDirectionPad *_rightThumbstick;
    GCControllerButtonInput *_leftShoulder;
    GCControllerButtonInput *_rightShoulder;
    GCControllerButtonInput *_leftTrigger;
    GCControllerButtonInput *_rightTrigger;
    GCControllerButtonInput *_leftThumbstickButton;
    GCControllerButtonInput *_rightThumbstickButton;
}
@property(nonatomic, readonly, assign) GCController *controller;
@property(nonatomic, copy) GCExtendedGamepadValueChangedHandler valueChangedHandler;
@property(nonatomic, readonly) GCControllerDirectionPad *dpad;
@property(nonatomic, readonly) GCControllerButtonInput *buttonA;
@property(nonatomic, readonly) GCControllerButtonInput *buttonB;
@property(nonatomic, readonly) GCControllerButtonInput *buttonX;
@property(nonatomic, readonly) GCControllerButtonInput *buttonY;
@property(nonatomic, readonly) GCControllerButtonInput *buttonMenu;
@property(nonatomic, readonly) GCControllerButtonInput *buttonOptions;
@property(nonatomic, readonly) GCControllerButtonInput *buttonHome;
@property(nonatomic, readonly) GCControllerDirectionPad *leftThumbstick;
@property(nonatomic, readonly) GCControllerDirectionPad *rightThumbstick;
@property(nonatomic, readonly) GCControllerButtonInput *leftShoulder;
@property(nonatomic, readonly) GCControllerButtonInput *rightShoulder;
@property(nonatomic, readonly) GCControllerButtonInput *leftTrigger;
@property(nonatomic, readonly) GCControllerButtonInput *rightTrigger;
@property(nonatomic, readonly) GCControllerButtonInput *leftThumbstickButton;
@property(nonatomic, readonly) GCControllerButtonInput *rightThumbstickButton;
- (void)setStateFromExtendedGamepad:(GCExtendedGamepad *)extendedGamepad;
@end

__attribute__((visibility("default")))
@interface GCDualSenseGamepad : GCExtendedGamepad {
  @protected
    GCControllerButtonInput *_touchpadButton;
    GCControllerDirectionPad *_touchpadPrimary;
    GCControllerDirectionPad *_touchpadSecondary;
    GCDualSenseAdaptiveTrigger *_dsLeftTrigger;
    GCDualSenseAdaptiveTrigger *_dsRightTrigger;
}
@property(nonatomic, readonly) GCControllerButtonInput *touchpadButton;
@property(nonatomic, readonly) GCControllerDirectionPad *touchpadPrimary;
@property(nonatomic, readonly) GCControllerDirectionPad *touchpadSecondary;
@property(nonatomic, readonly) GCDualSenseAdaptiveTrigger *leftTrigger;
@property(nonatomic, readonly) GCDualSenseAdaptiveTrigger *rightTrigger;
@end

__attribute__((visibility("default")))
@interface GCDualShockGamepad : GCExtendedGamepad {
  @protected
    GCControllerButtonInput *_touchpadButton;
    GCControllerDirectionPad *_touchpadPrimary;
    GCControllerDirectionPad *_touchpadSecondary;
}
@property(nonatomic, readonly) GCControllerButtonInput *touchpadButton;
@property(nonatomic, readonly) GCControllerDirectionPad *touchpadPrimary;
@property(nonatomic, readonly) GCControllerDirectionPad *touchpadSecondary;
@end

__attribute__((visibility("default")))
@interface GCXboxGamepad : GCExtendedGamepad {
  @protected
    GCControllerButtonInput *_paddleButton1;
    GCControllerButtonInput *_paddleButton2;
    GCControllerButtonInput *_paddleButton3;
    GCControllerButtonInput *_paddleButton4;
    GCControllerButtonInput *_buttonShare;
}
@property(nonatomic, readonly) GCControllerButtonInput *paddleButton1;
@property(nonatomic, readonly) GCControllerButtonInput *paddleButton2;
@property(nonatomic, readonly) GCControllerButtonInput *paddleButton3;
@property(nonatomic, readonly) GCControllerButtonInput *paddleButton4;
@property(nonatomic, readonly) GCControllerButtonInput *buttonShare;
@end

__attribute__((visibility("default")))
@interface GCController : NSObject <GCDevice> {
  @protected
    dispatch_queue_t _handlerQueue;
    NSString *_vendorName;
    NSString *_productCategory;
    GCControllerPlayerIndex _playerIndex;
    BOOL _attachedToDevice;
    BOOL _snapshot;
    void (^_controllerPausedHandler)(GCController *controller);
    GCDeviceBattery *_battery;
    GCExtendedGamepad *_extendedGamepad;
    GCDeviceHaptics *_haptics;
    id _light;
    id _motion;
}
+ (NSArray *)controllers;
+ (GCController *)current;
+ (BOOL)shouldMonitorBackgroundEvents;
+ (void)setShouldMonitorBackgroundEvents:(BOOL)shouldMonitor;
+ (BOOL)supportsHIDDevice:(void *)device;
+ (GCController *)controllerWithExtendedGamepad;
+ (GCController *)controllerWithMicroGamepad;
+ (void)startWirelessControllerDiscoveryWithCompletionHandler:(void (^)(void))completionHandler;
+ (void)stopWirelessControllerDiscovery;

@property(nonatomic, strong) dispatch_queue_t handlerQueue;
@property(nonatomic, readonly, copy) NSString *vendorName;
@property(nonatomic, readonly) NSString *productCategory;
@property(nonatomic, copy) void (^controllerPausedHandler)(GCController *controller);
@property(nonatomic, readonly, getter=isAttachedToDevice) BOOL attachedToDevice;
@property(nonatomic, readonly, getter=isSnapshot) BOOL snapshot;
@property(nonatomic) GCControllerPlayerIndex playerIndex;
@property(nonatomic, copy, readonly) GCDeviceBattery *battery;
@property(nonatomic, strong, readonly) GCPhysicalInputProfile *physicalInputProfile;
@property(nonatomic, strong, readonly) GCExtendedGamepad *extendedGamepad;
@property(nonatomic, strong, readonly) id gamepad;
@property(nonatomic, strong, readonly) id microGamepad;
@property(nonatomic, strong, readonly) id motion;
@property(nonatomic, retain, readonly) id light;
@property(nonatomic, retain, readonly) GCDeviceHaptics *haptics;
- (GCController *)capture;
@end

#endif /* EDEN_GAMECONTROLLER_H */
