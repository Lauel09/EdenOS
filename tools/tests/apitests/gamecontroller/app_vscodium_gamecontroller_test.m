// SPDX-License-Identifier: MPL-2.0
//
// Differential parity test for APP-VSCODIUM-GAMECONTROLLER-1
// (GameController.framework). Compiles and runs identically against host
// macOS MacOSX.sdk and EdenOS GameController.framework.

#import <Foundation/Foundation.h>
#import <GameController/GameController.h>
#include <math.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, NSString *actual, const char *expected) {
    g_checks++;
    const char *act = actual ? [actual UTF8String] : "(nil)";
    int ok = (actual != nil && strcmp(act, expected) == 0);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, act);
}

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    if (actual != expected) {
        g_fails++;
    }
    printf("CHECK %s: %ld\n", key, actual);
}

static void check_bool(const char *key, BOOL actual, BOOL expected) {
    g_checks++;
    if ((actual ? 1 : 0) != (expected ? 1 : 0)) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, actual ? 1 : 0);
}

int main(void) {
    @autoreleasepool {
        // 1. Exported notification and haptics locality string constants
        check_str("notif_did_connect", GCControllerDidConnectNotification,
                  "GCControllerDidConnectNotification");
        check_str("notif_did_disconnect", GCControllerDidDisconnectNotification,
                  "GCControllerDidDisconnectNotification");
        check_str("notif_did_become_current", GCControllerDidBecomeCurrentNotification,
                  "GCControllerDidBecomeCurrentNotification");
        check_str("notif_did_stop_current", GCControllerDidStopBeingCurrentNotification,
                  "GCControllerDidStopBeingCurrentNotification");

        check_str("locality_default", GCHapticsLocalityDefault, "Default");
        check_str("locality_all", GCHapticsLocalityAll, "All");
        check_str("locality_handles", GCHapticsLocalityHandles, "Handles");
        check_str("locality_left_handle", GCHapticsLocalityLeftHandle, "Left Handle");
        check_str("locality_right_handle", GCHapticsLocalityRightHandle, "Right Handle");
        check_str("locality_triggers", GCHapticsLocalityTriggers, "Triggers");
        check_str("locality_left_trigger", GCHapticsLocalityLeftTrigger, "Left Trigger");
        check_str("locality_right_trigger", GCHapticsLocalityRightTrigger, "Right Trigger");

        // 2. GCHapticDurationInfinite constant
        g_checks++;
        int dur_ok = (fabsf(GCHapticDurationInfinite - 1000000.0f) < 1.0f);
        if (!dur_ok) {
            g_fails++;
        }
        printf("CHECK haptic_duration_infinite: %.0f\n", (double)GCHapticDurationInfinite);

        // 3. ObjC classes and superclass hierarchy
        Class c_ctrl = NSClassFromString(@"GCController");
        Class c_profile = NSClassFromString(@"GCPhysicalInputProfile");
        Class c_ext = NSClassFromString(@"GCExtendedGamepad");
        Class c_dualsense = NSClassFromString(@"GCDualSenseGamepad");
        Class c_dualshock = NSClassFromString(@"GCDualShockGamepad");
        Class c_xbox = NSClassFromString(@"GCXboxGamepad");

        check_bool("class_GCController", c_ctrl == [GCController class], YES);
        check_bool("class_GCPhysicalInputProfile", c_profile == [GCPhysicalInputProfile class],
                   YES);
        check_bool("class_GCExtendedGamepad", c_ext == [GCExtendedGamepad class], YES);
        check_bool("class_GCDualSenseGamepad", c_dualsense == [GCDualSenseGamepad class], YES);
        check_bool("class_GCDualShockGamepad", c_dualshock == [GCDualShockGamepad class], YES);
        check_bool("class_GCXboxGamepad", c_xbox == [GCXboxGamepad class], YES);

        check_str("super_GCController", NSStringFromClass([GCController superclass]), "NSObject");
        check_str("super_GCPhysicalInputProfile",
                  NSStringFromClass([GCPhysicalInputProfile superclass]), "NSObject");
        check_str("super_GCExtendedGamepad", NSStringFromClass([GCExtendedGamepad superclass]),
                  "GCPhysicalInputProfile");
        check_str("super_GCDualSenseGamepad", NSStringFromClass([GCDualSenseGamepad superclass]),
                  "GCExtendedGamepad");
        check_str("super_GCDualShockGamepad", NSStringFromClass([GCDualShockGamepad superclass]),
                  "GCExtendedGamepad");
        check_str("super_GCXboxGamepad", NSStringFromClass([GCXboxGamepad superclass]),
                  "GCExtendedGamepad");

        // 4. Class-level controller state and discovery APIs
        NSArray<GCController *> *controllers = [GCController controllers];
        check_bool("controllers_nonnil", controllers != nil, YES);
        check_int("controllers_count", (long)[controllers count], 0);
        check_bool("current_is_nil", [GCController current] == nil, YES);

        check_bool("monitor_bg_default", [GCController shouldMonitorBackgroundEvents], NO);
        [GCController setShouldMonitorBackgroundEvents:YES];
        check_bool("monitor_bg_yes", [GCController shouldMonitorBackgroundEvents], YES);
        [GCController setShouldMonitorBackgroundEvents:NO];
        check_bool("monitor_bg_no", [GCController shouldMonitorBackgroundEvents], NO);

        [GCController startWirelessControllerDiscoveryWithCompletionHandler:^{
        }];
        [GCController stopWirelessControllerDiscovery];
        check_bool("discovery_start_stop", YES, YES);

        // 5. Snapshot controller and extended gamepad property defaults
        GCController *ctrl = [GCController controllerWithExtendedGamepad];
        check_bool("ctrl_nonnil", ctrl != nil, YES);
        check_bool("ctrl_is_snapshot", [ctrl isSnapshot], YES);
        check_bool("ctrl_attached", [ctrl isAttachedToDevice], NO);
        check_int("ctrl_player_index", (long)[ctrl playerIndex], (long)GCControllerPlayerIndex1);
        check_str("ctrl_vendor_name", ctrl.vendorName, "ExtendedGamepad");
        check_str("ctrl_product_category", ctrl.productCategory, "MFi");
        check_bool("ctrl_handler_queue_nonnil", ctrl.handlerQueue != nil, YES);
        check_bool("ctrl_battery_nil", ctrl.battery == nil, YES);
        check_bool("ctrl_haptics_nil", ctrl.haptics == nil, YES);
        check_bool("ctrl_light_nil", ctrl.light == nil, YES);

        GCExtendedGamepad *eg = ctrl.extendedGamepad;
        check_bool("ctrl_ext_gamepad_nonnil", eg != nil, YES);
        check_bool("ctrl_phys_eq_ext", ctrl.physicalInputProfile == eg, YES);
        check_bool("eg_controller_eq", eg.controller == ctrl, YES);
        check_bool("eg_device_eq", eg.device == ctrl, YES);

        check_bool("eg_dpad_nonnil", eg.dpad != nil, YES);
        check_bool("eg_dpad_up_nonnil", eg.dpad.up != nil, YES);
        check_bool("eg_dpad_xaxis_nonnil", eg.dpad.xAxis != nil, YES);
        check_bool("eg_buttonA_nonnil", eg.buttonA != nil, YES);
        check_bool("eg_buttonA_pressed", eg.buttonA.isPressed, NO);
        check_int("eg_buttonA_value_zero", (eg.buttonA.value == 0.0f) ? 1 : 0, 1);
        check_bool("eg_buttonB_nonnil", eg.buttonB != nil, YES);
        check_bool("eg_buttonX_nonnil", eg.buttonX != nil, YES);
        check_bool("eg_buttonY_nonnil", eg.buttonY != nil, YES);
        check_bool("eg_buttonMenu_nonnil", eg.buttonMenu != nil, YES);
        check_bool("eg_buttonOptions_nonnil", eg.buttonOptions != nil, YES);
        check_bool("eg_buttonHome_nonnil", eg.buttonHome != nil, YES);
        check_bool("eg_leftStick_nonnil", eg.leftThumbstick != nil, YES);
        check_bool("eg_rightStick_nonnil", eg.rightThumbstick != nil, YES);
        check_bool("eg_leftShoulder_nonnil", eg.leftShoulder != nil, YES);
        check_bool("eg_rightShoulder_nonnil", eg.rightShoulder != nil, YES);
        check_bool("eg_leftTrigger_nonnil", eg.leftTrigger != nil, YES);
        check_bool("eg_rightTrigger_nonnil", eg.rightTrigger != nil, YES);
        check_bool("eg_leftStickBtn_nonnil", eg.leftThumbstickButton != nil, YES);
        check_bool("eg_rightStickBtn_nonnil", eg.rightThumbstickButton != nil, YES);

        GCController *captured = [ctrl capture];
        check_bool("ctrl_capture_nonnil", captured != nil, YES);
        check_bool("ctrl_capture_snapshot", [captured isSnapshot], YES);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VSCODIUM-GAMECONTROLLER-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
