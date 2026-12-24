// SPDX-License-Identifier: MPL-2.0
//
// NSAccessibility.m
// EdenOS AppKit — Canonical macOS AX wire constants and helpers
//

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>
#import <AppKit/NSAccessibility.h>
#import <objc/runtime.h>

extern void _NSAccessibilityServerPostNotification(id element, NSString *notification);

NSString * const NSAccessibilityChildrenAttribute = @"AXChildren";
NSString * const NSAccessibilityContentsAttribute = @"AXContents";
NSString * const NSAccessibilityDescriptionAttribute = @"AXDescription";
NSString * const NSAccessibilityEnabledAttribute = @"AXEnabled";
NSString * const NSAccessibilityFocusedAttribute = @"AXFocused";
NSString * const NSAccessibilityFullScreenButtonAttribute = @"AXFullScreenButton";
NSString * const NSAccessibilityHelpAttribute = @"AXHelp";
NSString * const NSAccessibilityMaxValueAttribute = @"AXMaxValue";
NSString * const NSAccessibilityMinValueAttribute = @"AXMinValue";
NSString * const NSAccessibilityParentAttribute = @"AXParent";
NSString * const NSAccessibilityPositionAttribute = @"AXPosition";
NSString * const NSAccessibilityRoleAttribute = @"AXRole";
NSString * const NSAccessibilityRoleDescriptionAttribute = @"AXRoleDescription";
NSString * const NSAccessibilitySelectedChildrenAttribute = @"AXSelectedChildren";
NSString * const NSAccessibilityShownMenuAttribute = @"AXShownMenu";
NSString * const NSAccessibilitySizeAttribute = @"AXSize";
NSString * const NSAccessibilitySubroleAttribute = @"AXSubrole";
NSString * const NSAccessibilityTitleAttribute = @"AXTitle";
NSString * const NSAccessibilityTopLevelUIElementAttribute = @"AXTopLevelUIElement";
NSString * const NSAccessibilityValueAttribute = @"AXValue";
NSString * const NSAccessibilityValueDescriptionAttribute = @"AXValueDescription";
NSString * const NSAccessibilityVisibleChildrenAttribute = @"AXVisibleChildren";
NSString * const NSAccessibilityWindowAttribute = @"AXWindow";

NSString * const NSAccessibilityInsertionPointLineNumberAttribute = @"AXInsertionPointLineNumber";
NSString * const NSAccessibilityNumberOfCharactersAttribute = @"AXNumberOfCharacters";
NSString * const NSAccessibilitySelectedTextAttribute = @"AXSelectedText";
NSString * const NSAccessibilitySelectedTextRangeAttribute = @"AXSelectedTextRange";
NSString * const NSAccessibilitySelectedTextRangesAttribute = @"AXSelectedTextRanges";
NSString * const NSAccessibilitySharedCharacterRangeAttribute = @"AXSharedCharacterRange";
NSString * const NSAccessibilitySharedTextUIElementsAttribute = @"AXSharedTextUIElements";
NSString * const NSAccessibilityVisibleCharacterRangeAttribute = @"AXVisibleCharacterRange";

NSString * const NSAccessibilityAttributedStringForRangeParameterizedAttribute = @"AXAttributedStringForRange";
NSString * const NSAccessibilityBoundsForRangeParameterizedAttribute = @"AXBoundsForRange";
NSString * const NSAccessibilityLineForIndexParameterizedAttribute = @"AXLineForIndex";
NSString * const NSAccessibilityRTFForRangeParameterizedAttribute = @"AXRTFForRange";
NSString * const NSAccessibilityRangeForIndexParameterizedAttribute = @"AXRangeForIndex";
NSString * const NSAccessibilityRangeForLineParameterizedAttribute = @"AXRangeForLine";
NSString * const NSAccessibilityRangeForPositionParameterizedAttribute = @"AXRangeForPosition";
NSString * const NSAccessibilityStringForRangeParameterizedAttribute = @"AXStringForRange";
NSString * const NSAccessibilityStyleRangeForIndexParameterizedAttribute = @"AXStyleRangeForIndex";

NSString * const NSAccessibilityAttachmentTextAttribute = @"AXAttachment";
NSString * const NSAccessibilityBackgroundColorTextAttribute = @"AXBackgroundColor";
NSString * const NSAccessibilityFontFamilyKey = @"AXFontFamily";
NSString * const NSAccessibilityFontNameKey = @"AXFontName";
NSString * const NSAccessibilityFontSizeKey = @"AXFontSize";
NSString * const NSAccessibilityFontTextAttribute = @"AXFont";
NSString * const NSAccessibilityForegroundColorTextAttribute = @"AXForegroundColor";
NSString * const NSAccessibilityLinkTextAttribute = @"AXLink";
NSString * const NSAccessibilityMisspelledTextAttribute = @"AXMisspelled";
NSString * const NSAccessibilityShadowTextAttribute = @"AXShadow";
NSString * const NSAccessibilityStrikethroughColorTextAttribute = @"AXStrikethroughColor";
NSString * const NSAccessibilityStrikethroughTextAttribute = @"AXStrikethrough";
NSString * const NSAccessibilitySuperscriptTextAttribute = @"AXSuperscript";
NSString * const NSAccessibilityUnderlineColorTextAttribute = @"AXUnderlineColor";
NSString * const NSAccessibilityUnderlineTextAttribute = @"AXUnderline";
NSString * const NSAccessibilityVisibleNameKey = @"AXVisibleName";

NSString * const NSAccessibilityCancelButtonAttribute = @"AXCancelButton";
NSString * const NSAccessibilityCloseButtonAttribute = @"AXCloseButton";
NSString * const NSAccessibilityDefaultButtonAttribute = @"AXDefaultButton";
NSString * const NSAccessibilityGrowAreaAttribute = @"AXGrowArea";
NSString * const NSAccessibilityMainAttribute = @"AXMain";
NSString * const NSAccessibilityMinimizeButtonAttribute = @"AXMinimizeButton";
NSString * const NSAccessibilityMinimizedAttribute = @"AXMinimized";
NSString * const NSAccessibilityModalAttribute = @"AXModal";
NSString * const NSAccessibilityProxyAttribute = @"AXProxy";
NSString * const NSAccessibilityToolbarButtonAttribute = @"AXToolbarButton";
NSString * const NSAccessibilityZoomButtonAttribute = @"AXZoomButton";

NSString * const NSAccessibilityHorizontalOrientationValue = @"AXHorizontalOrientation";
NSString * const NSAccessibilityVerticalOrientationValue = @"AXVerticalOrientation";
NSString * const NSAccessibilityUnknownOrientationValue = @"AXUnknownOrientation";

NSString * const NSAccessibilityClearButtonAttribute = @"AXClearButton";
NSString * const NSAccessibilityColumnTitlesAttribute = @"AXColumnTitles";
NSString * const NSAccessibilityFocusedUIElementAttribute = @"AXFocusedUIElement";
NSString * const NSAccessibilityFocusedWindowAttribute = @"AXFocusedWindow";
NSString * const NSAccessibilityFrontmostAttribute = @"AXFrontmost";
NSString * const NSAccessibilityHiddenAttribute = @"AXHidden";
NSString * const NSAccessibilityMainWindowAttribute = @"AXMainWindow";
NSString * const NSAccessibilityMenuBarAttribute = @"AXMenuBar";
NSString * const NSAccessibilityOrientationAttribute = @"AXOrientation";
NSString * const NSAccessibilitySearchButtonAttribute = @"AXSearchButton";
NSString * const NSAccessibilitySearchMenuAttribute = @"AXSearchMenu";
NSString * const NSAccessibilityWindowsAttribute = @"AXWindows";

NSString * const NSAccessibilityColumnCountAttribute = @"AXColumnCount";
NSString * const NSAccessibilityOrderedByRowAttribute = @"AXOrderedByRow";
NSString * const NSAccessibilityRowCountAttribute = @"AXRowCount";

NSString * const NSAccessibilityColumnHeaderUIElementsAttribute = @"AXColumnHeaderUIElements";
NSString * const NSAccessibilityColumnsAttribute = @"AXColumns";
NSString * const NSAccessibilityRowHeaderUIElementsAttribute = @"AXRowHeaderUIElements";
NSString * const NSAccessibilityRowsAttribute = @"AXRows";
NSString * const NSAccessibilitySelectedColumnsAttribute = @"AXSelectedColumns";
NSString * const NSAccessibilitySelectedRowsAttribute = @"AXSelectedRows";
NSString * const NSAccessibilitySortDirectionAttribute = @"AXSortDirection";
NSString * const NSAccessibilityVisibleColumnsAttribute = @"AXVisibleColumns";
NSString * const NSAccessibilityVisibleRowsAttribute = @"AXVisibleRows";

NSString * const NSAccessibilityDisclosedByRowAttribute = @"AXDisclosedByRow";
NSString * const NSAccessibilityDisclosedRowsAttribute = @"AXDisclosedRows";
NSString * const NSAccessibilityDisclosingAttribute = @"AXDisclosing";
NSString * const NSAccessibilityDisclosureLevelAttribute = @"AXDisclosureLevel";

NSString * const NSAccessibilitySelectedCellsAttribute = @"AXSelectedCells";
NSString * const NSAccessibilityVisibleCellsAttribute = @"AXVisibleCells";

NSString * const NSAccessibilityCellForColumnAndRowParameterizedAttribute = @"AXCellForColumnAndRow";

NSString * const NSAccessibilityRowIndexRangeAttribute = @"AXRowIndexRange";
NSString * const NSAccessibilityColumnIndexRangeAttribute = @"AXColumnIndexRange";

NSString * const NSAccessibilityAscendingSortDirectionValue = @"AXAscendingSortDirection";
NSString * const NSAccessibilityDescendingSortDirectionValue = @"AXDescendingSortDirection";
NSString * const NSAccessibilityUnknownSortDirectionValue = @"AXUnknownSortDirection";

NSString * const NSAccessibilityHorizontalUnitsAttribute = @"AXHorizontalUnits";
NSString * const NSAccessibilityVerticalUnitsAttribute = @"AXVerticalUnits";
NSString * const NSAccessibilityHorizontalUnitDescriptionAttribute = @"AXHorizontalUnitDescription";
NSString * const NSAccessibilityVerticalUnitDescriptionAttribute = @"AXVerticalUnitDescription";

NSString * const NSAccessibilityLayoutPointForScreenPointParameterizedAttribute = @"AXLayoutPointForScreenPoint";
NSString * const NSAccessibilityLayoutSizeForScreenSizeParameterizedAttribute = @"AXLayoutSizeForScreenSize";
NSString * const NSAccessibilityScreenPointForLayoutPointParameterizedAttribute = @"AXScreenPointForLayoutPoint";
NSString * const NSAccessibilityScreenSizeForLayoutSizeParameterizedAttribute = @"AXScreenSizeForLayoutSize";

NSString * const NSAccessibilityHandlesAttribute = @"AXHandles";

NSString * const NSAccessibilityAllowedValuesAttribute = @"AXAllowedValues";
NSString * const NSAccessibilityLabelUIElementsAttribute = @"AXLabelUIElements";
NSString * const NSAccessibilityLabelValueAttribute = @"AXLabelValue";

NSString * const NSAccessibilityMatteContentUIElementAttribute = @"AXMatteContentUIElement";
NSString * const NSAccessibilityMatteHoleAttribute = @"AXMatteHole";

NSString * const NSAccessibilityMarkerGroupUIElementAttribute = @"AXMarkerGroupUIElement";
NSString * const NSAccessibilityMarkerTypeAttribute = @"AXMarkerType";
NSString * const NSAccessibilityMarkerTypeDescriptionAttribute = @"AXMarkerTypeDescription";
NSString * const NSAccessibilityMarkerUIElementsAttribute = @"AXMarkerUIElements";
NSString * const NSAccessibilityMarkerValuesAttribute = @"AXMarkerValues";
NSString * const NSAccessibilityUnitDescriptionAttribute = @"AXUnitDescription";
NSString * const NSAccessibilityUnitsAttribute = @"AXUnits";

NSString * const NSAccessibilityCenterTabStopMarkerTypeValue = @"AXCenterTabStop";
NSString * const NSAccessibilityDecimalTabStopMarkerTypeValue = @"AXDecimalTabStop";
NSString * const NSAccessibilityFirstLineIndentMarkerTypeValue = @"AXFirstLineIndent";
NSString * const NSAccessibilityHeadIndentMarkerTypeValue = @"AXHeadIndent";
NSString * const NSAccessibilityLeftTabStopMarkerTypeValue = @"AXLeftTabStop";
NSString * const NSAccessibilityRightTabStopMarkerTypeValue = @"AXRightTabStop";
NSString * const NSAccessibilityTailIndentMarkerTypeValue = @"AXTailIndent";
NSString * const NSAccessibilityUnknownMarkerTypeValue = @"AXUnknown";

NSString * const NSAccessibilityCentimetersUnitValue = @"AXCentimeters";
NSString * const NSAccessibilityInchesUnitValue = @"AXInches";
NSString * const NSAccessibilityPicasUnitValue = @"AXPicas";
NSString * const NSAccessibilityPointsUnitValue = @"AXPoints";
NSString * const NSAccessibilityUnknownUnitValue = @"AXUnknown";

NSString * const NSAccessibilityLinkedUIElementsAttribute = @"AXLinkedUIElements";
NSString * const NSAccessibilityServesAsTitleForUIElementsAttribute = @"AXServesAsTitleForUIElements";
NSString * const NSAccessibilityTitleUIElementAttribute = @"AXTitleUIElement";

NSString * const NSAccessibilityDecrementButtonAttribute = @"AXDecrementButton";
NSString * const NSAccessibilityDocumentAttribute = @"AXDocument";
NSString * const NSAccessibilityEditedAttribute = @"AXEdited";
NSString * const NSAccessibilityExpandedAttribute = @"AXExpanded";
NSString * const NSAccessibilityFilenameAttribute = @"AXFilename";
NSString * const NSAccessibilityHeaderAttribute = @"AXHeader";
NSString * const NSAccessibilityHorizontalScrollBarAttribute = @"AXHorizontalScrollBar";
NSString * const NSAccessibilityIncrementButtonAttribute = @"AXIncrementButton";
NSString * const NSAccessibilityIndexAttribute = @"AXIndex";
NSString * const NSAccessibilityNextContentsAttribute = @"AXNextContents";
NSString * const NSAccessibilityOverflowButtonAttribute = @"AXOverflowButton";
NSString * const NSAccessibilityPreviousContentsAttribute = @"AXPreviousContents";
NSString * const NSAccessibilitySelectedAttribute = @"AXSelected";
NSString * const NSAccessibilitySplittersAttribute = @"AXSplitters";
NSString * const NSAccessibilityTabsAttribute = @"AXTabs";
NSString * const NSAccessibilityURLAttribute = @"AXURL";
NSString * const NSAccessibilityVerticalScrollBarAttribute = @"AXVerticalScrollBar";
NSString * const NSAccessibilityWarningValueAttribute = @"AXWarningValue";
NSString * const NSAccessibilityCriticalValueAttribute = @"AXCriticalValue";
NSString * const NSAccessibilityPlaceholderValueAttribute = @"AXPlaceholderValue";

NSString * const NSAccessibilityApplicationRole = @"AXApplication";
NSString * const NSAccessibilityBrowserRole = @"AXBrowser";
NSString * const NSAccessibilityBusyIndicatorRole = @"AXBusyIndicator";
NSString * const NSAccessibilityButtonRole = @"AXButton";
NSString * const NSAccessibilityCellRole = @"AXCell";
NSString * const NSAccessibilityCheckBoxRole = @"AXCheckBox";
NSString * const NSAccessibilityColorWellRole = @"AXColorWell";
NSString * const NSAccessibilityColumnRole = @"AXColumn";
NSString * const NSAccessibilityComboBoxRole = @"AXComboBox";
NSString * const NSAccessibilityDisclosureTriangleRole = @"AXDisclosureTriangle";
NSString * const NSAccessibilityDrawerRole = @"AXDrawer";
NSString * const NSAccessibilityGridRole = @"AXGrid";
NSString * const NSAccessibilityGroupRole = @"AXGroup";
NSString * const NSAccessibilityGrowAreaRole = @"AXGrowArea";
NSString * const NSAccessibilityHandleRole = @"AXHandle";
NSString * const NSAccessibilityHelpTagRole = @"AXHelpTag";
NSString * const NSAccessibilityImageRole = @"AXImage";
NSString * const NSAccessibilityIncrementorRole = @"AXIncrementor";
NSString * const NSAccessibilityLayoutAreaRole = @"AXLayoutArea";
NSString * const NSAccessibilityLayoutItemRole = @"AXLayoutItem";
NSString * const NSAccessibilityLinkRole = @"AXLink";
NSString * const NSAccessibilityListRole = @"AXList";
NSString * const NSAccessibilityMatteRole = @"AXMatte";
NSString * const NSAccessibilityMenuBarRole = @"AXMenuBar";
NSString * const NSAccessibilityMenuButtonRole = @"AXMenuButton";
NSString * const NSAccessibilityMenuItemRole = @"AXMenuItem";
NSString * const NSAccessibilityMenuRole = @"AXMenu";
NSString * const NSAccessibilityOutlineRole = @"AXOutline";
NSString * const NSAccessibilityPopUpButtonRole = @"AXPopUpButton";
NSString * const NSAccessibilityPopoverRole = @"AXPopover";
NSString * const NSAccessibilityProgressIndicatorRole = @"AXProgressIndicator";
NSString * const NSAccessibilityRadioButtonRole = @"AXRadioButton";
NSString * const NSAccessibilityRadioGroupRole = @"AXRadioGroup";
NSString * const NSAccessibilityRelevanceIndicatorRole = @"AXRelevanceIndicator";
NSString * const NSAccessibilityRowRole = @"AXRow";
NSString * const NSAccessibilityRulerMarkerRole = @"AXRulerMarker";
NSString * const NSAccessibilityRulerRole = @"AXRuler";
NSString * const NSAccessibilityScrollAreaRole = @"AXScrollArea";
NSString * const NSAccessibilityScrollBarRole = @"AXScrollBar";
NSString * const NSAccessibilitySheetRole = @"AXSheet";
NSString * const NSAccessibilitySliderRole = @"AXSlider";
NSString * const NSAccessibilitySortButtonRole = @"AXSortButton";
NSString * const NSAccessibilitySplitGroupRole = @"AXSplitGroup";
NSString * const NSAccessibilitySplitterRole = @"AXSplitter";
NSString * const NSAccessibilityStaticTextRole = @"AXStaticText";
NSString * const NSAccessibilitySystemWideRole = @"AXSystemWide";
NSString * const NSAccessibilityTabGroupRole = @"AXTabGroup";
NSString * const NSAccessibilityTableRole = @"AXTable";
NSString * const NSAccessibilityTextAreaRole = @"AXTextArea";
NSString * const NSAccessibilityTextFieldRole = @"AXTextField";
NSString * const NSAccessibilityToolbarRole = @"AXToolbar";
NSString * const NSAccessibilityUnknownRole = @"AXUnknown";
NSString * const NSAccessibilityValueIndicatorRole = @"AXValueIndicator";
NSString * const NSAccessibilityWindowRole = @"AXWindow";

NSString * const NSAccessibilityCloseButtonSubrole = @"AXCloseButton";
NSString * const NSAccessibilityDecrementArrowSubrole = @"AXDecrementArrow";
NSString * const NSAccessibilityDecrementPageSubrole = @"AXDecrementPage";
NSString * const NSAccessibilityDialogSubrole = @"AXDialog";
NSString * const NSAccessibilityFloatingWindowSubrole = @"AXFloatingWindow";
NSString * const NSAccessibilityIncrementArrowSubrole = @"AXIncrementArrow";
NSString * const NSAccessibilityIncrementPageSubrole = @"AXIncrementPage";
NSString * const NSAccessibilityMinimizeButtonSubrole = @"AXMinimizeButton";
NSString * const NSAccessibilityOutlineRowSubrole = @"AXOutlineRow";
NSString * const NSAccessibilitySearchFieldSubrole = @"AXSearchField";
NSString * const NSAccessibilitySecureTextFieldSubrole = @"AXSecureTextField";
NSString * const NSAccessibilityStandardWindowSubrole = @"AXStandardWindow";
NSString * const NSAccessibilitySystemDialogSubrole = @"AXSystemDialog";
NSString * const NSAccessibilitySystemFloatingWindowSubrole = @"AXSystemFloatingWindow";
NSString * const NSAccessibilitySwitchSubrole = @"AXSwitch";
NSString * const NSAccessibilityTableRowSubrole = @"AXTableRow";
NSString * const NSAccessibilityTextAttachmentSubrole = @"AXTextAttachment";
NSString * const NSAccessibilityTextLinkSubrole = @"AXTextLink";
NSString * const NSAccessibilityTimelineSubrole = @"AXTimeline";
NSString * const NSAccessibilityToggleSubrole = @"AXToggle";
NSString * const NSAccessibilityToolbarButtonSubrole = @"AXToolbarButton";
NSString * const NSAccessibilityUnknownSubrole = @"AXUnknown";
NSString * const NSAccessibilityZoomButtonSubrole = @"AXZoomButton";
NSString * const NSAccessibilitySortButtonSubrole = @"AXSortButton";
NSString * const NSAccessibilityRatingIndicatorSubrole = @"AXRatingIndicator";
NSString * const NSAccessibilityContentListSubrole = @"AXContentList";
NSString * const NSAccessibilityDefinitionListSubrole = @"AXDefinitionList";

NSString * const NSAccessibilityCancelAction = @"AXCancel";
NSString * const NSAccessibilityConfirmAction = @"AXConfirm";
NSString * const NSAccessibilityDecrementAction = @"AXDecrement";
NSString * const NSAccessibilityDeleteAction = @"AXDelete";
NSString * const NSAccessibilityIncrementAction = @"AXIncrement";
NSString * const NSAccessibilityPickAction = @"AXPick";
NSString * const NSAccessibilityPressAction = @"AXPress";
NSString * const NSAccessibilityRaiseAction = @"AXRaise";
NSString * const NSAccessibilityShowMenuAction = @"AXShowMenu";

NSString * const NSAccessibilityMainWindowChangedNotification = @"AXMainWindowChanged";
NSString * const NSAccessibilityFocusedWindowChangedNotification = @"AXFocusedWindowChanged";
NSString * const NSAccessibilityFocusedUIElementChangedNotification = @"AXFocusedUIElementChanged";

NSString * const NSAccessibilityWindowCreatedNotification = @"AXWindowCreated";
NSString * const NSAccessibilityWindowDeminiaturizedNotification = @"AXWindowDeminiaturized";
NSString * const NSAccessibilityWindowMiniaturizedNotification = @"AXWindowMiniaturized";
NSString * const NSAccessibilityWindowMovedNotification = @"AXWindowMoved";
NSString * const NSAccessibilityWindowResizedNotification = @"AXWindowResized";

NSString * const NSAccessibilityApplicationActivatedNotification = @"AXApplicationActivated";
NSString * const NSAccessibilityApplicationDeactivatedNotification = @"AXApplicationDeactivated";
NSString * const NSAccessibilityApplicationHiddenNotification = @"AXApplicationHidden";
NSString * const NSAccessibilityApplicationShownNotification = @"AXApplicationShown";

NSString * const NSAccessibilityDrawerCreatedNotification = @"AXDrawerCreated";
NSString * const NSAccessibilitySheetCreatedNotification = @"AXSheetCreated";

NSString * const NSAccessibilityCreatedNotification = @"AXCreated";
NSString * const NSAccessibilityMovedNotification = @"AXMoved";
NSString * const NSAccessibilityResizedNotification = @"AXResized";
NSString * const NSAccessibilityTitleChangedNotification = @"AXTitleChanged";
NSString * const NSAccessibilityUIElementDestroyedNotification = @"AXUIElementDestroyed";
NSString * const NSAccessibilityValueChangedNotification = @"AXValueChanged";

NSString * const NSAccessibilityHelpTagCreatedNotification = @"AXHelpTagCreated";
NSString * const NSAccessibilityRowCountChangedNotification = @"AXRowCountChanged";
NSString * const NSAccessibilitySelectedChildrenChangedNotification = @"AXSelectedChildrenChanged";
NSString * const NSAccessibilitySelectedColumnsChangedNotification = @"AXSelectedColumnsChanged";
NSString * const NSAccessibilitySelectedRowsChangedNotification = @"AXSelectedRowsChanged";
NSString * const NSAccessibilitySelectedTextChangedNotification = @"AXSelectedTextChanged";
NSString * const NSAccessibilityRowExpandedNotification = @"AXRowExpanded";
NSString * const NSAccessibilityRowCollapsedNotification = @"AXRowCollapsed";
NSString * const NSAccessibilitySelectedCellsChangedNotification = @"AXSelectedCellsChanged";
NSString * const NSAccessibilityUnitsChangedNotification = @"AXUnitsChanged";
NSString * const NSAccessibilitySelectedChildrenMovedNotification = @"AXSelectedChildrenMoved";

NSString * const NSAccessibilityErrorCodeExceptionInfo = @"NSAccessibilityErrorCode";

NSString * const NSAccessibilityAnnouncementKey = @"AXAnnouncementKey";
NSString * const NSAccessibilityAnnouncementRequestedNotification = @"AXAnnouncementRequested";
NSString * const NSAccessibilityLayoutChangedNotification = @"AXLayoutChanged";
NSString * const NSAccessibilityPriorityKey = @"AXPriorityKey";
NSString * const NSAccessibilityRequiredAttribute = @"AXRequired";
NSString * const NSAccessibilityLevelIndicatorRole = @"AXLevelIndicator";
NSString * const NSAccessibilityMarkedMisspelledTextAttribute = @"AXMarkedMisspelled";

void NSAccessibilityPostNotification(id element, NSString *notification) {
    if (!element || !notification) return;
    _NSAccessibilityServerPostNotification(element, notification);
}

void NSAccessibilityPostNotificationWithUserInfo(id element, NSString *notification, NSDictionary *userInfo) {
    (void)userInfo;
    if (!element || !notification) return;
    _NSAccessibilityServerPostNotification(element, notification);
}

NSString *NSAccessibilityActionDescription(NSString *action) {
    if (!action || [action length] == 0) return @"";
    if ([action isEqualToString:NSAccessibilityPressAction]) return @"press";
    if ([action isEqualToString:NSAccessibilityIncrementAction]) return @"increment";
    if ([action isEqualToString:NSAccessibilityDecrementAction]) return @"decrement";
    if ([action isEqualToString:NSAccessibilityConfirmAction]) return @"confirm";
    if ([action isEqualToString:NSAccessibilityCancelAction]) return @"cancel";
    if ([action isEqualToString:NSAccessibilityShowMenuAction]) return @"show menu";
    if ([action isEqualToString:NSAccessibilityPickAction]) return @"pick";
    if ([action isEqualToString:NSAccessibilityRaiseAction]) return @"raise";
    if ([action isEqualToString:NSAccessibilityDeleteAction]) return @"delete";
    return action;
}

NSString *const NSAccessibilityRoleDescription(NSString *role, NSString *subrole) {
    if (!role) return @"unknown";
    if ([role isEqualToString:NSAccessibilityApplicationRole]) return @"application";
    if ([role isEqualToString:NSAccessibilityWindowRole]) {
        if ([subrole isEqualToString:NSAccessibilityDialogSubrole]) return @"dialog";
        if ([subrole isEqualToString:NSAccessibilityStandardWindowSubrole]) return @"standard window";
        return @"window";
    }
    if ([role isEqualToString:NSAccessibilityButtonRole]) {
        if ([subrole isEqualToString:NSAccessibilityCloseButtonSubrole]) return @"close button";
        return @"button";
    }
    if ([role isEqualToString:NSAccessibilityCheckBoxRole]) return @"check box";
    if ([role isEqualToString:NSAccessibilityRadioButtonRole]) return @"radio button";
    if ([role isEqualToString:NSAccessibilityTextFieldRole]) {
        if ([subrole isEqualToString:NSAccessibilitySecureTextFieldSubrole]) return @"secure text field";
        if ([subrole isEqualToString:NSAccessibilitySearchFieldSubrole]) return @"search text field";
        return @"text field";
    }
    if ([role isEqualToString:NSAccessibilityTextAreaRole]) return @"text area";
    if ([role isEqualToString:NSAccessibilityStaticTextRole]) return @"text";
    if ([role isEqualToString:NSAccessibilitySliderRole]) return @"slider";
    if ([role isEqualToString:NSAccessibilityTableRole]) return @"table";
    if ([role isEqualToString:NSAccessibilityScrollAreaRole]) return @"scroll area";
    if ([role isEqualToString:NSAccessibilityMenuRole]) return @"menu";
    if ([role isEqualToString:NSAccessibilityMenuBarRole]) return @"menu bar";
    if ([role isEqualToString:NSAccessibilityMenuItemRole]) return @"menu item";
    if ([role isEqualToString:NSAccessibilityGroupRole]) return @"group";
    if ([role hasPrefix:@"AX"] && [role length] > 2) {
        return [[role substringFromIndex:2] lowercaseString];
    }
    return role;
}

NSString *NSAccessibilityRoleDescriptionForUIElement(id element) {
    if (element == nil) {
        return nil;
    }
    id role = nil;
    id subrole = nil;
    if ([element respondsToSelector:@selector(accessibilityRole)]) {
        role = [element performSelector:@selector(accessibilityRole)];
    }
    if ([element respondsToSelector:@selector(accessibilitySubrole)]) {
        subrole = [element performSelector:@selector(accessibilitySubrole)];
    }
    if (role == nil && [element respondsToSelector:@selector(accessibilityAttributeValue:)]) {
        BOOL hasRoleAttr = YES;
        BOOL hasSubroleAttr = YES;
        if ([element respondsToSelector:@selector(accessibilityAttributeNames)]) {
            NSArray *names = [element accessibilityAttributeNames];
            hasRoleAttr = [names containsObject:NSAccessibilityRoleAttribute];
            hasSubroleAttr = [names containsObject:NSAccessibilitySubroleAttribute];
        }
        if (hasRoleAttr) {
            role = [element accessibilityAttributeValue:NSAccessibilityRoleAttribute];
        }
        if (subrole == nil && hasSubroleAttr) {
            subrole = [element accessibilityAttributeValue:NSAccessibilitySubroleAttribute];
        }
    }
    if (![role isKindOfClass:[NSString class]] || [(NSString *)role length] == 0) {
        return nil;
    }
    NSString *subroleStr = [subrole isKindOfClass:[NSString class]] ? (NSString *)subrole : nil;
    return NSAccessibilityRoleDescription((NSString *)role, subroleStr);
}

id NSAccessibilityUnignoredAncestor(id element) {
    id cur = element;
    int depth = 0;
    while (cur && depth < 64) {
        if ([cur respondsToSelector:@selector(accessibilityIsIgnored)]) {
            if (![cur accessibilityIsIgnored]) return cur;
        } else {
            return cur;
        }
        if ([cur respondsToSelector:@selector(accessibilityAttributeValue:)]) {
            cur = [cur accessibilityAttributeValue:NSAccessibilityParentAttribute];
        } else {
            break;
        }
        depth++;
    }
    return nil;
}

NSArray *NSAccessibilityUnignoredChildren(NSArray *originalChildren) {
    if (originalChildren == nil || [originalChildren count] == 0) {
        return [NSArray array];
    }
    IMP baseIgnoredImp = [NSObject instancesRespondToSelector:@selector(accessibilityIsIgnored)]
        ? class_getMethodImplementation([NSObject class], @selector(accessibilityIsIgnored))
        : NULL;
    NSMutableArray *result = [NSMutableArray arrayWithCapacity:[originalChildren count]];
    for (id child in originalChildren) {
        if (![child respondsToSelector:@selector(accessibilityIsIgnored)]) {
            continue;
        }
        BOOL isIgnored = NO;
        if (baseIgnoredImp != NULL &&
            class_getMethodImplementation([child class], @selector(accessibilityIsIgnored)) == baseIgnoredImp) {
            isIgnored = YES;
        } else {
            isIgnored = [child accessibilityIsIgnored];
        }
        if (!isIgnored) {
            [result addObject:child];
        } else if ([child respondsToSelector:@selector(accessibilityAttributeNames)] &&
                   [[child accessibilityAttributeNames] containsObject:NSAccessibilityChildrenAttribute] &&
                   [child respondsToSelector:@selector(accessibilityAttributeValue:)]) {
            id subchildren = [child accessibilityAttributeValue:NSAccessibilityChildrenAttribute];
            if ([subchildren isKindOfClass:[NSArray class]]) {
                [result addObjectsFromArray:(NSArray *)subchildren];
            }
        }
    }
    return [NSArray arrayWithArray:result];
}

static BOOL g_edenRemoteUIApp = NO;

@implementation NSAccessibilityRemoteUIElement

@synthesize windowUIElement = _windowUIElement;
@synthesize topLevelUIElement = _topLevelUIElement;
@synthesize presenterView = _presenterView;

+ (BOOL)isRemoteUIApp {
    return g_edenRemoteUIApp;
}

+ (void)setRemoteUIApp:(BOOL)flag {
    g_edenRemoteUIApp = flag ? YES : NO;
}

+ (void)registerRemoteUIProcessIdentifier:(pid_t)pid {
    (void)pid;
}

+ (void)unregisterRemoteUIProcessIdentifier:(pid_t)pid {
    (void)pid;
}

+ (NSData *)remoteTokenForLocalUIElement:(id)element {
    (void)element;
    return nil;
}

- (instancetype)initWithRemoteToken:(NSData *)token {
    self = [super init];
    if (self != nil) {
        _remoteToken = [token copy];
        _axUIElement = NULL;
        _processIdentifier = 0;
        _windowUIElement = nil;
        _topLevelUIElement = nil;
        _presenterView = nil;
    }
    return self;
}

- (instancetype)initWithAXUIElement:(void *)element {
    self = [super init];
    if (self != nil) {
        _remoteToken = nil;
        _axUIElement = element;
        _processIdentifier = 0;
        _windowUIElement = nil;
        _topLevelUIElement = nil;
        _presenterView = nil;
    }
    return self;
}

- (void)dealloc {
    [_remoteToken release];
    [_windowUIElement release];
    [_topLevelUIElement release];
    [super dealloc];
}

- (void *)AXUIElement {
    return _axUIElement;
}

- (pid_t)processIdentifier {
    return _processIdentifier;
}

- (BOOL)accessibilityIsIgnored {
    return NO;
}

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObjects:
        NSAccessibilityWindowAttribute,
        NSAccessibilityTopLevelUIElementAttribute,
        nil];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityWindowAttribute]) {
        return _windowUIElement;
    }
    if ([attribute isEqualToString:NSAccessibilityTopLevelUIElementAttribute]) {
        return _topLevelUIElement;
    }
    return nil;
}

- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute {
    (void)attribute;
    return NO;
}

- (id)accessibilityFocusedUIElement {
    return nil;
}

- (id)accessibilityHitTest:(NSPoint)point {
    (void)point;
    return nil;
}

@end

@implementation NSAccessibilityCustomAction

@synthesize name = _name;
@synthesize handler = _handler;
@synthesize target = _target;
@synthesize selector = _selector;

- (instancetype)initWithName:(NSString *)name handler:(BOOL (^)(void))handler {
    self = [super init];
    if (self != nil) {
        _name = [name copy];
        _handler = [handler copy];
        _target = nil;
        _selector = NULL;
    }
    return self;
}

- (instancetype)initWithName:(NSString *)name target:(id<NSObject>)target selector:(SEL)selector {
    self = [super init];
    if (self != nil) {
        _name = [name copy];
        _handler = nil;
        _target = target;
        _selector = selector;
    }
    return self;
}

- (void)dealloc {
    [_name release];
    [_handler release];
    [super dealloc];
}

@end

@implementation NSAccessibilityElement

@synthesize accessibilityRole = _accessibilityRole;
@synthesize accessibilityLabel = _accessibilityLabel;
@synthesize accessibilityParent = _accessibilityParent;

+ (id)accessibilityElementWithRole:(NSString *)role
                             frame:(NSRect)frame
                             label:(NSString *)label
                            parent:(id)parent {
    NSAccessibilityElement *element = [[[self alloc] init] autorelease];
    [element setAccessibilityRole:role];
    [element setAccessibilityFrame:frame];
    [element setAccessibilityLabel:label];
    [element setAccessibilityParent:parent];
    return element;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _accessibilityRole = nil;
        _accessibilityLabel = nil;
        _accessibilityParent = nil;
        _accessibilityChildren = nil;
        _accessibilityFrame = NSZeroRect;
        _accessibilityFrameInParentSpace = NSZeroRect;
        _hasFrameInParentSpace = NO;
    }
    return self;
}

- (void)dealloc {
    [_accessibilityRole release];
    [_accessibilityLabel release];
    [_accessibilityChildren release];
    [super dealloc];
}

- (NSArray *)accessibilityChildren {
    if (_accessibilityChildren == nil) {
        return nil;
    }
    return [[_accessibilityChildren copy] autorelease];
}

- (void)setAccessibilityChildren:(NSArray *)children {
    NSMutableArray *next = (children != nil) ? [children mutableCopy] : nil;
    [_accessibilityChildren release];
    _accessibilityChildren = next;
}

- (void)accessibilityAddChildElement:(NSAccessibilityElement *)childElement {
    if (childElement == nil) {
        return;
    }
    if (_accessibilityChildren == nil) {
        _accessibilityChildren = [[NSMutableArray alloc] init];
    }
    [_accessibilityChildren addObject:childElement];
    [childElement setAccessibilityParent:self];
}

- (NSRect)accessibilityFrame {
    if (_hasFrameInParentSpace) {
        if (_accessibilityParent != nil &&
            [_accessibilityParent respondsToSelector:@selector(accessibilityFrame)]) {
            NSRect parentFrame = [_accessibilityParent accessibilityFrame];
            return NSMakeRect(parentFrame.origin.x + _accessibilityFrameInParentSpace.origin.x,
                              parentFrame.origin.y + _accessibilityFrameInParentSpace.origin.y,
                              _accessibilityFrameInParentSpace.size.width,
                              _accessibilityFrameInParentSpace.size.height);
        }
        return NSZeroRect;
    }
    return _accessibilityFrame;
}

- (void)setAccessibilityFrame:(NSRect)frame {
    _accessibilityFrame = frame;
}

- (NSRect)accessibilityFrameInParentSpace {
    return _accessibilityFrameInParentSpace;
}

- (void)setAccessibilityFrameInParentSpace:(NSRect)frame {
    _accessibilityFrameInParentSpace = frame;
    _hasFrameInParentSpace = !NSIsEmptyRect(frame);
}

@end
