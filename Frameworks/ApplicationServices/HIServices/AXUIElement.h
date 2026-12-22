/* SPDX-License-Identifier: MPL-2.0 */
#ifndef HISERVICES_AXUIELEMENT_H
#define HISERVICES_AXUIELEMENT_H

#include <CoreFoundation/CoreFoundation.h>
#include <sys/types.h>
#include <stdint.h>

#include <HIServices/AXError.h>
#include <HIServices/AXValue.h>

#ifdef __cplusplus
extern "C" {
#endif

/* FREEDOM Accessibility Trust APIs */
extern CFStringRef kAXTrustedCheckOptionPrompt;
extern Boolean AXAPIEnabled(void);
extern Boolean AXIsProcessTrusted(void);
extern Boolean AXIsProcessTrustedWithOptions(CFDictionaryRef options);

/* AXUIElementRef */
typedef const struct __AXUIElement *AXUIElementRef;

typedef uint32_t AXCopyMultipleAttributeOptions;
enum {
    kAXCopyMultipleAttributeOptionStopOnError = 0x1
};

extern CFTypeID AXUIElementGetTypeID(void);
extern AXUIElementRef AXUIElementCreateSystemWide(void);
extern AXUIElementRef AXUIElementCreateApplication(pid_t pid);
extern AXError AXUIElementGetPid(AXUIElementRef element, pid_t *pid);

extern AXError AXUIElementCopyAttributeNames(AXUIElementRef element, CFArrayRef *names);
extern AXError AXUIElementCopyAttributeValue(AXUIElementRef element, CFStringRef attribute, CFTypeRef *value);
extern AXError AXUIElementGetAttributeValueCount(AXUIElementRef element, CFStringRef attribute, CFIndex *count);
extern AXError AXUIElementCopyAttributeValues(AXUIElementRef element, CFStringRef attribute, CFIndex index, CFIndex maxValues, CFArrayRef *values);
extern AXError AXUIElementIsAttributeSettable(AXUIElementRef element, CFStringRef attribute, Boolean *settable);
extern AXError AXUIElementSetAttributeValue(AXUIElementRef element, CFStringRef attribute, CFTypeRef value);
extern AXError AXUIElementCopyMultipleAttributeValues(AXUIElementRef element, CFArrayRef attributes, AXCopyMultipleAttributeOptions options, CFArrayRef *values);

extern AXError AXUIElementCopyParameterizedAttributeNames(AXUIElementRef element, CFArrayRef *names);
extern AXError AXUIElementCopyParameterizedAttributeValue(AXUIElementRef element, CFStringRef parameterizedAttribute, CFTypeRef parameter, CFTypeRef *result);

extern AXError AXUIElementCopyActionNames(AXUIElementRef element, CFArrayRef *names);
extern AXError AXUIElementCopyActionDescription(AXUIElementRef element, CFStringRef action, CFStringRef *description);
extern AXError AXUIElementPerformAction(AXUIElementRef element, CFStringRef action);

extern AXError AXUIElementCopyElementAtPosition(AXUIElementRef application, float x, float y, AXUIElementRef *element);
extern AXError AXUIElementSetMessagingTimeout(AXUIElementRef element, float timeoutInSeconds);
extern AXError AXUIElementPostKeyboardEvent(AXUIElementRef application, uint16_t keyChar, uint16_t virtualKey, Boolean keyDown);

/* AXObserverRef */
typedef struct __AXObserver *AXObserverRef;

typedef void (*AXObserverCallback)(AXObserverRef observer, AXUIElementRef element, CFStringRef notification, void *refcon);
typedef void (*AXObserverCallbackWithInfo)(AXObserverRef observer, AXUIElementRef element, CFStringRef notification, CFDictionaryRef info, void *refcon);

extern CFTypeID AXObserverGetTypeID(void);
extern AXError AXObserverCreate(pid_t application, AXObserverCallback callback, AXObserverRef *outObserver);
extern AXError AXObserverCreateWithInfoCallback(pid_t application, AXObserverCallbackWithInfo callback, AXObserverRef *outObserver);
extern AXError AXObserverAddNotification(AXObserverRef observer, AXUIElementRef element, CFStringRef notification, void *refcon);
extern AXError AXObserverRemoveNotification(AXObserverRef observer, AXUIElementRef element, CFStringRef notification);
extern CFRunLoopSourceRef AXObserverGetRunLoopSource(AXObserverRef observer);

/* AXTextMarkerRef & AXTextMarkerRangeRef (CFRuntime types) */
typedef const struct __AXTextMarker *AXTextMarkerRef;
typedef const struct __AXTextMarkerRange *AXTextMarkerRangeRef;

extern CFTypeID AXTextMarkerGetTypeID(void);
extern AXTextMarkerRef AXTextMarkerCreate(CFAllocatorRef allocator, const UInt8 *bytes, CFIndex length);
extern CFIndex AXTextMarkerGetLength(AXTextMarkerRef marker);
extern const UInt8 *AXTextMarkerGetBytePtr(AXTextMarkerRef marker);

extern CFTypeID AXTextMarkerRangeGetTypeID(void);
extern AXTextMarkerRangeRef AXTextMarkerRangeCreate(CFAllocatorRef allocator, AXTextMarkerRef startMarker, AXTextMarkerRef endMarker);
extern AXTextMarkerRef AXTextMarkerRangeCopyStartMarker(AXTextMarkerRangeRef textMarkerRange);
extern AXTextMarkerRef AXTextMarkerRangeCopyEndMarker(AXTextMarkerRangeRef textMarkerRange);

/* Canonical AX Attribute Constants */
#define kAXRoleAttribute                     CFSTR("AXRole")
#define kAXSubroleAttribute                  CFSTR("AXSubrole")
#define kAXRoleDescriptionAttribute          CFSTR("AXRoleDescription")
#define kAXHelpAttribute                     CFSTR("AXHelp")
#define kAXTitleAttribute                    CFSTR("AXTitle")
#define kAXValueAttribute                    CFSTR("AXValue")
#define kAXMinValueAttribute                 CFSTR("AXMinValue")
#define kAXMaxValueAttribute                 CFSTR("AXMaxValue")
#define kAXEnabledAttribute                  CFSTR("AXEnabled")
#define kAXFocusedAttribute                  CFSTR("AXFocused")
#define kAXParentAttribute                   CFSTR("AXParent")
#define kAXChildrenAttribute                 CFSTR("AXChildren")
#define kAXSelectedChildrenAttribute         CFSTR("AXSelectedChildren")
#define kAXVisibleChildrenAttribute          CFSTR("AXVisibleChildren")
#define kAXWindowAttribute                   CFSTR("AXWindow")
#define kAXTopLevelUIElementAttribute        CFSTR("AXTopLevelUIElement")
#define kAXPositionAttribute                 CFSTR("AXPosition")
#define kAXSizeAttribute                     CFSTR("AXSize")
#define kAXFrameAttribute                    CFSTR("AXFrame")
#define kAXDescriptionAttribute              CFSTR("AXDescription")
#define kAXIdentifierAttribute               CFSTR("AXIdentifier")
#define kAXSelectedTextAttribute             CFSTR("AXSelectedText")
#define kAXSelectedTextRangeAttribute        CFSTR("AXSelectedTextRange")
#define kAXNumberOfCharactersAttribute       CFSTR("AXNumberOfCharacters")
#define kAXMainAttribute                     CFSTR("AXMain")
#define kAXMinimizedAttribute                CFSTR("AXMinimized")
#define kAXModalAttribute                    CFSTR("AXModal")
#define kAXCloseButtonAttribute              CFSTR("AXCloseButton")
#define kAXZoomButtonAttribute               CFSTR("AXZoomButton")
#define kAXMinimizeButtonAttribute           CFSTR("AXMinimizeButton")
#define kAXDefaultButtonAttribute            CFSTR("AXDefaultButton")
#define kAXCancelButtonAttribute             CFSTR("AXCancelButton")
#define kAXMenuBarAttribute                  CFSTR("AXMenuBar")
#define kAXWindowsAttribute                  CFSTR("AXWindows")
#define kAXFrontmostAttribute                CFSTR("AXFrontmost")
#define kAXHiddenAttribute                   CFSTR("AXHidden")
#define kAXMainWindowAttribute               CFSTR("AXMainWindow")
#define kAXFocusedWindowAttribute            CFSTR("AXFocusedWindow")
#define kAXFocusedUIElementAttribute         CFSTR("AXFocusedUIElement")
#define kAXFocusedApplicationAttribute       CFSTR("AXFocusedApplication")
#define kAXRowsAttribute                     CFSTR("AXRows")
#define kAXColumnsAttribute                  CFSTR("AXColumns")
#define kAXSelectedRowsAttribute             CFSTR("AXSelectedRows")
#define kAXHeaderAttribute                   CFSTR("AXHeader")
#define kAXContentsAttribute                 CFSTR("AXContents")

/* Canonical AX Role & Subrole Constants */
#define kAXApplicationRole                   CFSTR("AXApplication")
#define kAXSystemWideRole                    CFSTR("AXSystemWide")
#define kAXWindowRole                        CFSTR("AXWindow")
#define kAXSheetRole                         CFSTR("AXSheet")
#define kAXDrawerRole                        CFSTR("AXDrawer")
#define kAXGrowAreaRole                      CFSTR("AXGrowArea")
#define kAXImageRole                         CFSTR("AXImage")
#define kAXUnknownRole                       CFSTR("AXUnknown")
#define kAXButtonRole                        CFSTR("AXButton")
#define kAXRadioButtonRole                   CFSTR("AXRadioButton")
#define kAXCheckBoxRole                      CFSTR("AXCheckBox")
#define kAXPopUpButtonRole                   CFSTR("AXPopUpButton")
#define kAXMenuButtonRole                    CFSTR("AXMenuButton")
#define kAXTabGroupRole                      CFSTR("AXTabGroup")
#define kAXTableRole                         CFSTR("AXTable")
#define kAXColumnRole                        CFSTR("AXColumn")
#define kAXRowRole                           CFSTR("AXRow")
#define kAXOutlineRole                       CFSTR("AXOutline")
#define kAXBrowserRole                       CFSTR("AXBrowser")
#define kAXScrollAreaRole                    CFSTR("AXScrollArea")
#define kAXScrollBarRole                     CFSTR("AXScrollBar")
#define kAXRadioGroupRole                    CFSTR("AXRadioGroup")
#define kAXListRole                          CFSTR("AXList")
#define kAXGroupRole                         CFSTR("AXGroup")
#define kAXValueIndicatorRole                CFSTR("AXValueIndicator")
#define kAXComboBoxRole                      CFSTR("AXComboBox")
#define kAXSliderRole                        CFSTR("AXSlider")
#define kAXIncrementorRole                   CFSTR("AXIncrementor")
#define kAXBusyIndicatorRole                 CFSTR("AXBusyIndicator")
#define kAXProgressIndicatorRole             CFSTR("AXProgressIndicator")
#define kAXRelevanceIndicatorRole            CFSTR("AXRelevanceIndicator")
#define kAXToolbarRole                       CFSTR("AXToolbar")
#define kAXDisclosureTriangleRole            CFSTR("AXDisclosureTriangle")
#define kAXTextFieldRole                     CFSTR("AXTextField")
#define kAXTextAreaRole                      CFSTR("AXTextArea")
#define kAXStaticTextRole                    CFSTR("AXStaticText")
#define kAXMenuBarRole                       CFSTR("AXMenuBar")
#define kAXMenuBarItemRole                   CFSTR("AXMenuBarItem")
#define kAXMenuRole                          CFSTR("AXMenu")
#define kAXMenuItemRole                      CFSTR("AXMenuItem")
#define kAXSplitGroupRole                    CFSTR("AXSplitGroup")
#define kAXSplitterRole                      CFSTR("AXSplitter")
#define kAXColorWellRole                     CFSTR("AXColorWell")
#define kAXStandardWindowSubrole             CFSTR("AXStandardWindow")
#define kAXDialogSubrole                     CFSTR("AXDialog")
#define kAXSystemDialogSubrole               CFSTR("AXSystemDialog")
#define kAXFloatingWindowSubrole             CFSTR("AXFloatingWindow")
#define kAXSecureTextFieldSubrole            CFSTR("AXSecureTextField")
#define kAXSearchFieldSubrole                CFSTR("AXSearchField")

/* Canonical AX Action Constants */
#define kAXPressAction                       CFSTR("AXPress")
#define kAXIncrementAction                   CFSTR("AXIncrement")
#define kAXDecrementAction                   CFSTR("AXDecrement")
#define kAXConfirmAction                     CFSTR("AXConfirm")
#define kAXCancelAction                      CFSTR("AXCancel")
#define kAXRaiseAction                       CFSTR("AXRaise")
#define kAXShowMenuAction                    CFSTR("AXShowMenu")
#define kAXPickAction                        CFSTR("AXPick")

/* Canonical AX Notification Constants */
#define kAXMainWindowChangedNotification          CFSTR("AXMainWindowChanged")
#define kAXFocusedWindowChangedNotification       CFSTR("AXFocusedWindowChanged")
#define kAXFocusedUIElementChangedNotification    CFSTR("AXFocusedUIElementChanged")
#define kAXApplicationActivatedNotification       CFSTR("AXApplicationActivated")
#define kAXApplicationDeactivatedNotification     CFSTR("AXApplicationDeactivated")
#define kAXApplicationHiddenNotification          CFSTR("AXApplicationHidden")
#define kAXApplicationShownNotification           CFSTR("AXApplicationShown")
#define kAXWindowCreatedNotification              CFSTR("AXWindowCreated")
#define kAXWindowMovedNotification                CFSTR("AXWindowMoved")
#define kAXWindowResizedNotification              CFSTR("AXWindowResized")
#define kAXWindowMiniaturizedNotification         CFSTR("AXWindowMiniaturized")
#define kAXWindowDeminiaturizedNotification       CFSTR("AXWindowDeminiaturized")
#define kAXUIElementDestroyedNotification         CFSTR("AXUIElementDestroyed")
#define kAXValueChangedNotification               CFSTR("AXValueChanged")
#define kAXTitleChangedNotification               CFSTR("AXTitleChanged")
#define kAXSelectedTextChangedNotification        CFSTR("AXSelectedTextChanged")
#define kAXSelectedChildrenChangedNotification    CFSTR("AXSelectedChildrenChanged")
#define kAXSelectedRowsChangedNotification        CFSTR("AXSelectedRowsChanged")
#define kAXRowCountChangedNotification            CFSTR("AXRowCountChanged")

#ifdef __cplusplus
}
#endif

#endif /* HISERVICES_AXUIELEMENT_H */
