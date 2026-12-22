/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _ACCESSIBILITY_AXSETTINGS_H_
#define _ACCESSIBILITY_AXSETTINGS_H_

#import <Foundation/Foundation.h>

#ifndef AX_EXTERN
#ifdef __cplusplus
#define AX_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define AX_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

NS_ASSUME_NONNULL_BEGIN

AX_EXTERN BOOL AXPrefersHorizontalTextLayout(void);
AX_EXTERN NSNotificationName const AXPrefersHorizontalTextLayoutDidChangeNotification;

AX_EXTERN BOOL AXAnimatedImagesEnabled(void);
AX_EXTERN NSNotificationName const AXAnimatedImagesEnabledDidChangeNotification;

AX_EXTERN BOOL AXAssistiveAccessEnabled(void);

AX_EXTERN BOOL AXPrefersNonBlinkingTextInsertionIndicator(void);
AX_EXTERN NSNotificationName const AXPrefersNonBlinkingTextInsertionIndicatorDidChangeNotification;

typedef NS_ENUM(NSInteger, AXSettingsFeature) {
    AXSettingsFeaturePersonalVoiceAllowAppsToRequestToUse = 1,
    AXSettingsFeatureAllowAppsToAddAudioToCalls = 2,
    AXSettingsFeatureAssistiveTouch = 3,
    AXSettingsFeatureAssistiveTouchDevices = 4,
    AXSettingsFeatureDwellControl = 5,
};

AX_EXTERN void AXOpenSettingsFeature(AXSettingsFeature feature,
                                     void (^_Nullable completionHandler)(NSError *_Nullable error));

NS_ASSUME_NONNULL_END

#endif /* _ACCESSIBILITY_AXSETTINGS_H_ */
