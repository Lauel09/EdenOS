.PATH: ${.CURDIR}
.PATH: ${MAKEOBJDIR}

MK_WERROR = no
FRAMEWORK = AppKit
FMWK_VERSION = C
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
# xkeyboard-config needs meson (not in the host toolchain yet); layouts are
# only needed once a guest keyboard path exists.
SUBDIR =

SRCS = \
    AppKitConstants.m \
    CoreData_/NSPersistentDocument.m \
    CoreData_/_NSManagedProxy.m \
    NSAccessibility.m \
    NSAccessibilityCustomRotor.m \
    NSAccessibilityCustomRotorItemResult.m \
    NSAccessibilityCustomRotorSearchParameters.m \
    NSAccessibilityCustomChooserItemResult.m \
    NSAccessibilityCustomChooserSearchPredicate.m \
    NSAccessibilityServer.m \
    NSActionCell.m \
    NSAffineTransform.m \
    NSAlert.m \
    NSAlertPanel.m \
    NSAnimation/NSAnimation.m \
    NSAnimation/NSAnimationContext.m \
    NSAnimation/NSViewAnimation.m \
    NSAppKitModernAdditions.m \
    NSApplication.m \
    NSAttributedString.m \
    NSBezierPath.m \
    NSBitmapImageRep.m \
    NSBox.m \
    NSBrowser.m \
    NSBrowserCell.m \
    NSButton.m \
    NSButtonTouchBarItem.m \
    NSButtonCell.m \
    NSCIImageRep.m \
    NSCachedImageRep.m \
    NSCell.m \
    NSCellUndoManager.m \
    NSClickGestureRecognizer.m \
    NSClipView.m \
    NSCollectionLayoutDecorationItem.m \
    NSCollectionView/NSCollectionView.m \
    NSCollectionViewGridLayout.m \
    NSCollectionView/NSCollectionViewItem.m \
    NSCollectionView/NSCollectionViewLayout.m \
    NSCollectionView/NSCollectionViewTransitionLayout.m \
    NSCollectionView/NSCollectionViewUpdateItem.m \
    NSCollectionView/NSCollectionViewFlowLayout.m \
    NSCollectionView/NSCollectionViewCompositionalLayout.m \
    NSColor.subproj/NSColor.m \
    NSColor.subproj/NSColor_CGColor.m \
    NSColor.subproj/NSColor_catalog.m \
    NSColorList.m \
    NSColorPanel.m \
    NSColorPicker.subproj/NSBrowserCellColorList.m \
    NSColorPicker.subproj/NSColorPicker.m \
    NSColorPicker.subproj/NSColorPickerColorList.m \
    NSColorPicker.subproj/NSColorPickerSliders.m \
    NSColorPicker.subproj/NSColorPickerWheel.m \
    NSColorPicker.subproj/NSColorPickerWheelView.m \
    NSColorSpace.m \
    NSColorSampler.m \
    NSColorWell.m \
    NSComboButton.m \
    NSComboBox.m \
    NSComboBoxCell.m \
    NSComboBoxView.m \
    NSComboBoxWindow.m \
    NSControl.m \
    NSController/NSArrayController.m \
    NSController/NSController.m \
    NSController/NSControllerMarker.m \
    NSController/NSControllerSelectionProxy.m \
    NSController/NSDictionaryController.m \
    NSController/NSObjectController.m \
    NSController/NSObservationProxy.m \
    NSController/NSTreeController.m \
    NSController/NSUserDefaultsController.m \
    NSController/NSUserDefaultsControllerProxy.m \
    NSController/_NSControllerArray.m \
    NSUserInterfaceCompressionOptions.m \
    NSCursor.m \
    NSCursorRect.m \
    NSCustomImageRep.m \
    NSDatePicker.m \
    NSDatePickerCell.m \
    NSDiffableDataSource.m \
    NSDisplay.m \
    NSDockTile.m \
    NSDocument.m \
    NSDocumentController.m \
    NSDraggingManager.m \
    NSDrawer.subproj/NSDrawer.m \
    NSDrawer.subproj/NSDrawerWindow.m \
    NSEPSImageRep.m \
    NSEvent.subproj/NSEvent.m \
    NSEvent.subproj/NSEvent_CoreGraphics.m \
    NSEvent.subproj/NSEvent_keyboard.m \
    NSEvent.subproj/NSEvent_mouse.m \
    NSEvent.subproj/NSEvent_other.m \
    NSEvent.subproj/NSEvent_periodic.m \
    NSFileWrapper.m \
    NSFont.m \
    NSFontDescriptor.m \
    NSFontFamily.m \
    NSFontManager.m \
    NSFontMetric.m \
    NSFontPanel.m \
    NSFontPanelCell.m \
    NSFontTypeface.m \
    NSForm.m \
    NSFormCell.m \
    NSGestureRecognizer.m \
    NSMagnificationGestureRecognizer.m \
    NSPressGestureRecognizer.m \
    NSRotationGestureRecognizer.m \
    NSGlyphGenerator.m \
    NSGlyphInfo.m \
    NSGradient.m \
    NSGraphics.m \
    NSGridView.m \
    NSGraphicsContext.m \
    NSHelpManager.m \
    NSAssetCatalog.m \
    NSAssetCatalogICNS.m \
    NSImage.m \
    NSImageCell.m \
    NSImageRep.m \
    NSImageView.m \
    NSInterfacePart/NSGraphicsStyle.m \
    NSInterfacePart/NSInterfaceGraphics.m \
    NSInterfacePart/NSInterfacePart.m \
    NSInterfacePart/NSInterfacePartAttributedString.m \
    NSInterfacePart/NSInterfacePartDisabledAttributedString.m \
    NSInterfaceStyle.m \
    NSKeyValueBinding/NSBinder.m \
    NSKeyValueBinding/NSCachingBinder.m \
    NSKeyValueBinding/NSKVOBinder.m \
    NSKeyValueBinding/NSMultipleValueBinder.m \
    NSKeyValueBinding/NSObject+BindingSupport.m \
    NSKeyValueBinding/NSTextBinder.m \
    NSKeyValueBinding/NSTextFieldBinder.m \
    NSKeyboardBinding/NSKeyboardBinding.m \
    NSKeyboardBinding/NSKeyBindingManager.m \
    NSKeyboardBinding/NSKeyboardBindingManager.m \
    NSLayoutGuide.m \
    NSLevelIndicator.m \
    NSLevelIndicatorCell.m \
    NSMatrix.m \
    NSMeasurementUnit.m \
    NSMenuItemBadge.m \
    NSMediaLibraryBrowserController.m \
    NSMovie.m \
    NSMenu.subproj/NSMenu.m \
    NSMenu.subproj/NSMenuItem.m \
    NSMenu.subproj/NSMenuView.m \
    NSMenu.subproj/NSMenuBarView.m \
    NSMenuToolbarItem.m \
    NSModalSessionX.m \
    NSMutableAttributedString.m \
    NSMutableParagraphStyle.m \
    NSOpenGL/NSOpenGLContext.m \
    NSOpenGL/NSOpenGLDrawable.m \
    NSOpenGL/NSOpenGLPixelBuffer.m \
    NSOpenGL/NSOpenGLPixelFormat.m \
    NSOpenGL/NSOpenGLView.m \
    NSOpenPanel.m \
    NSOutlineView.m \
    NSPickerTouchBarItem.m \
    NSPDFInfo.m \
    NSPDFImageRep.m \
    NSPageLayout.m \
    NSPanGestureRecognizer.m \
    NSPanel.m \
    NSParagraphStyle.m \
    NSPasteboard.m \
    NSPathCell.m \
    NSPathComponentCell.m \
    NSPathControlItem.m \
    NSPathControl.m \
    NSPoofAnimation.m \
    NSPopover.m \
    NSPopUpButton.m \
    NSPopUpButtonCell.m \
    NSPopUpView.m \
    NSPopUpWindow.m \
    NSPredicateEditor.m \
    NSPredicateEditorRowTemplate.m \
    NSPrintInfo.m \
    NSPrintOperation.m \
    NSPrintPanel.m \
    NSPrintProgressPanelController.m \
    NSPrinter.m \
    NSPressureConfiguration.m \
    NSProgressIndicator.m \
    NSResponder.m \
    NSRuleEditor.m \
    NSRuleEditorButtonCell.m \
    NSRuleEditorViewSliceRow.m \
    NSRulerMarker.m \
    NSRulerView.m \
    NSSavePanel.m \
    NSScreen.m \
    NSScrollView.m \
    NSScroller.m \
    NSSearchField.m \
    NSSearchFieldCell.m \
    NSSecureTextField.m \
    NSSecureTextFieldCell.m \
    NSSegmentedControl/NSSegmentItem.m \
    NSSegmentedControl/NSSegmentedCell.m \
    NSSegmentedControl/NSSegmentedControl.m \
    NSShadow.m \
    NSSharingService.m \
    NSSharingServicePickerToolbarItem.m \
    NSSheetContext.m \
    NSSliderAccessory.m \
    NSSliderAccessoryBehavior.m \
    NSSlider.m \
    NSSliderCell.m \
    NSSound.m \
    NSSpeechSynthesizer.m \
    NSSpeechRecognizer.m \
    NSSpellChecker.m \
    NSSpellCheckerTagData.m \
    NSSpellingViewController.m \
    NSSplitView.m \
    NSSplitViewController.m \
    NSSplitViewItem.m \
    NSStackView.m \
    NSStatusBar.m \
    NSStatusItem.m \
    NSStepperTouchBarItem.m \
    NSStepper.m \
    NSStepperCell.m \
    NSStoryboard.m \
    NSStringDrawer.m \
    NSStringDrawingContext.m \
    NSStringDrawing.m \
    NSSwitch.m \
    NSSystemInfoPanel/NSSystemInfoPanel.m \
    NSPageController.m \
    NSTabView.m \
    NSTabViewItem.m \
    NSTabViewController.m \
    NSTableCellView.m \
    NSTableColumn.m \
    NSTableCornerView.m \
    NSTableRowView.m \
    NSTableHeaderCell.m \
    NSTableHeaderView.m \
    NSTableViewRowAction.m \
    NSTableView.m \
    NSText.m \
    NSTextElement.m \
    NSTextContentManager.m \
    NSTextContentStorage.m \
    NSTextListElement.m \
    NSTextLayoutManager.m \
    NSTextLayoutFragment.m \
    NSTextLineFragment.m \
    NSTextSelectionNavigation.m \
    NSTextViewportLayoutController.m \
    NSTextAlternatives.m \
    NSTextAttachment.m \
    NSTextAttachmentViewProvider.m \
    NSTextAttachmentCell.m \
    NSTextField.m \
    NSTextFieldCell.m \
    NSTextInsertionIndicator.m \
    NSTextList.m \
    NSTextCheckingController.m \
    NSTextRange.m \
    NSTextSelection.m \
    NSTextTable/NSTextBlock.m \
    NSTextTable/NSTextTable.m \
    NSTextTable/NSTextTableBlock.m \
    NSTextView.subproj/NSBidiHelper.m \
    NSTextView.subproj/NSLayoutManager.m \
    NSTextView.subproj/NSRangeArray.m \
    NSTextView.subproj/NSRulerMarker+NSTextExtensions.m \
    NSTextView.subproj/NSSecureLayoutManager.m \
    NSTextView.subproj/NSSecureTextView.m \
    NSTextView.subproj/NSTextContainer.m \
    NSTextView.subproj/NSTextStorage.m \
    NSTextView.subproj/NSTextStorage_concrete.m \
    NSTextView.subproj/NSTextTab.m \
    NSTextView.subproj/NSTextView.m \
    NSTextView.subproj/NSTextViewSharedData.m \
    NSTextView.subproj/NSATSTypesetter.m \
    NSTextView.subproj/NSTypesetter.m \
    NSTextView.subproj/NSTypesetter_concrete.m \
    NSTextView.subproj/NSUndoTextOperation.m \
    NSThemeFrame.m \
    NSTintConfiguration.m \
    NSTitlebarAccessoryViewController.m \
    NSTokenAttachmentCell.m \
    NSTokenField.m \
    NSTokenFieldCell.m \
    NSToolTipWindow.m \
    NSTouchBar.m \
    NSToolbar.subproj/NSSearchToolbarItem.m \
    NSToolbar.subproj/NSToolbar.m \
    NSToolbar.subproj/NSToolbarCustomizationPalette.m \
    NSToolbar.subproj/NSToolbarCustomizationView.m \
    NSToolbar.subproj/NSToolbarItem.m \
    NSToolbar.subproj/NSToolbarItemGroup.m \
    NSToolbar.subproj/NSToolbarItemView.m \
    NSToolbar.subproj/NSToolbarView.m \
    NSToolbar.subproj/NSTrackingSeparatorToolbarItem.m \
    NSTrackingArea.m \
    NSTreeNode.m \
    NSView.m \
    NSView+AutoLayout.m \
    NSView+LayoutHosting.m \
    NSViewBackingLayer.m \
    NSViewController.m \
    NSViewController+Hosting.m \
    NSViewController+Storyboard.m \
    NSVisualEffectView.m \
    NSWindow-Drag.m \
    NSWindow.m \
    NSWindow+ContentLayoutRect.m \
    NSWindow+ToolbarStyle.m \
    RTF.subproj/NSRichTextReader.m \
    RTF.subproj/NSRichTextWriter.m \
    NSWindowAnimationContext.m \
    NSWindowTab.m \
    NSWindowTabGroup.m \
    NSWindowController.m \
    NSWindowScripting.m \
    NSWorkspace.m \
    _NSRuleEditorViewSliceHolder.m \
    nib.subproj/NSButtonImageSource.m \
    nib.subproj/NSClassSwapper.m \
    nib.subproj/NSCustomObject.m \
    nib.subproj/NSCustomResource.m \
    nib.subproj/NSCustomView.m \
    nib.subproj/NSIBObjectData.m \
    nib.subproj/NSIBUserDefinedRuntimeAttributesConnector.m \
    nib.subproj/NSNib.m \
    nib.subproj/NSNibArchiveDecoder.m \
    nib.subproj/NSNibAXRelationshipConnector.m \
    nib.subproj/NSNibAuxiliaryActionConnector.m \
    nib.subproj/NSNibBindingConnector.m \
    nib.subproj/NSNibConnector.m \
    nib.subproj/NSNibControlConnector.m \
    nib.subproj/NSNibHelpConnector.m \
    nib.subproj/NSNibLoading.m \
    nib.subproj/NSNibOutletConnector.m \
    nib.subproj/NSWindowTemplate.m


HEADERS = \
    AppKit.h \
    AppKitExport.h \
    CoreData_/NSPersistentDocument.h \
    CoreData_/_NSManagedProxy.h \
    NSAccessibility.h \
    NSAccessibilityCustomRotor.h \
    NSAccessibilityCustomRotorItemResult.h \
    NSAccessibilityCustomRotorSearchParameters.h \
    NSAccessibilityCustomChooserItemResult.h \
    NSAccessibilityCustomChooserSearchPredicate.h \
    NSAccessibilityServer.h \
    NSActionCell.h \
    NSAffineTransform.h \
    NSAlert.h \
    NSAlertPanel.h \
    NSAnimation/NSAnimation.h \
    NSAnimation/NSAnimationContext.h \
    NSAnimation/NSViewAnimation.h \
    NSAppearance.h \
    NSAppKitModernAdditions.h \
    NSApplication.h \
    NSAttributedString.h \
    NSBezierPath.h \
    NSBitmapImageRep-Private.h \
    NSBitmapImageRep.h \
    NSBox.h \
    NSBrowser.h \
    NSBrowserCell.h \
    NSButton.h \
    NSButtonTouchBarItem.h \
    NSButtonCell.h \
    NSCIImageRep.h \
    NSCachedImageRep.h \
    NSCell.h \
    NSCellUndoManager.h \
    NSClickGestureRecognizer.h \
    NSClipView.h \
    NSCollectionLayoutDecorationItem.h \
    NSCollectionView/NSCollectionView.h \
    NSCollectionViewGridLayout.h \
    NSCollectionView/NSCollectionViewItem.h \
    NSCollectionView/NSCollectionViewLayout.h \
    NSCollectionView/NSCollectionViewTransitionLayout.h \
    NSCollectionView/NSCollectionViewUpdateItem.h \
    NSCollectionView/NSCollectionViewFlowLayout.h \
    NSCollectionView/NSCollectionViewCompositionalLayout.h \
    NSColor.subproj/NSColor.h \
    NSColor.subproj/NSColor_CGColor.h \
    NSColor.subproj/NSColor_catalog.h \
    NSColor.subproj/conversions.h \
    NSColorList.h \
    NSColorPanel.h \
    NSColorPicker.subproj/NSBrowserCellColorList.h \
    NSColorPicker.subproj/NSColorPicker.h \
    NSColorPicker.subproj/NSColorPickerColorList.h \
    NSColorPicker.subproj/NSColorPickerSliders.h \
    NSColorPicker.subproj/NSColorPickerWheel.h \
    NSColorPicker.subproj/NSColorPickerWheelView.h \
    NSColorSpace.h \
    NSColorSampler.h \
    NSColorWell.h \
    NSComboButton.h \
    NSComboBox.h \
    NSComboBoxCell.h \
    NSComboBoxView.h \
    NSComboBoxWindow.h \
    NSControl.h \
    NSController/NSArrayController.h \
    NSController/NSController.h \
    NSController/NSControllerMarker.h \
    NSController/NSControllerSelectionProxy.h \
    NSController/NSDictionaryController.h \
    NSController/NSObjectController.h \
    NSController/NSObservationProxy.h \
    NSController/NSTreeController.h \
    NSController/NSUserDefaultsController.h \
    NSController/NSUserDefaultsControllerProxy.h \
    NSController/_NSControllerArray.h \
    NSCursor.h \
    NSCursorRect.h \
    NSCustomImageRep.h \
    NSDatePicker.h \
    NSDatePickerCell.h \
    NSDiffableDataSource.h \
    NSDisplay.h \
    NSDockTile.h \
    NSDocument.h \
    NSDocumentController.h \
    NSDragging.h \
    NSDraggingManager.h \
    NSDrawer.subproj/NSDrawer.h \
    NSDrawer.subproj/NSDrawerWindow.h \
    NSEPSImageRep.h \
    NSErrors.h \
    NSEvent.subproj/NSEvent.h \
    NSEvent.subproj/NSEvent_CoreGraphics.h \
    NSEvent.subproj/NSEvent_keyboard.h \
    NSEvent.subproj/NSEvent_mouse.h \
    NSEvent.subproj/NSEvent_other.h \
    NSEvent.subproj/NSEvent_periodic.h \
    NSFileWrapper.h \
    NSFont.h \
    NSFontDescriptor.h \
    NSFontFamily.h \
    NSFontManager.h \
    NSFontMetric.h \
    NSFontPanel.h \
    NSFontPanelCell.h \
    NSFontTypeface.h \
    NSForm.h \
    NSFormCell.h \
    NSGestureRecognizer.h \
    NSMagnificationGestureRecognizer.h \
    NSPressGestureRecognizer.h \
    NSRotationGestureRecognizer.h \
    NSGlyphGenerator.h \
    NSGlyphInfo.h \
    NSGradient.h \
    NSGraphics.h \
    NSGridView.h \
    NSGraphicsContext.h \
    NSGraphicsContextFunctions.h \
    NSHelpManager.h \
    NSImage.h \
    NSImageCell.h \
    NSImageRep.h \
    NSImageView.h \
    NSInterfacePart/NSGraphicsStyle.h \
    NSInterfacePart/NSInterfaceGraphics.h \
    NSInterfacePart/NSInterfacePart.h \
    NSInterfacePart/NSInterfacePartAttributedString.h \
    NSInterfacePart/NSInterfacePartDisabledAttributedString.h \
    NSInterfaceStyle.h \
    NSKeyValueBinding/NSBinder.h \
    NSKeyValueBinding/NSCachingBinder.h \
    NSKeyValueBinding/NSKVOBinder.h \
    NSKeyValueBinding/NSMultipleValueBinder.h \
    NSKeyValueBinding/NSObject+BindingSupport.h \
    NSKeyValueBinding/NSTextBinder.h \
    NSKeyValueBinding/NSTextFieldBinder.h \
    NSKeyboardBinding/NSKeyboardBinding.h \
    NSKeyboardBinding/NSKeyBindingManager.h \
    NSKeyboardBinding/NSKeyboardBindingManager.h \
    NSLayoutGuide.h \
    NSLevelIndicator.h \
    NSMatrix.h \
    NSLevelIndicatorCell.h \
    NSMeasurementUnit.h \
    NSMenuItemBadge.h \
    NSMediaLibraryBrowserController.h \
    NSMovie.h \
    NSMenu.subproj/NSMenu.h \
    NSMenu.subproj/NSMenuItem.h \
    NSMenuToolbarItem.h \
    NSModalSessionX.h \
    NSMutableAttributedString.h \
    NSMutableParagraphStyle.h \
    NSOpenGL/NSOpenGL.h \
    NSOpenGL/NSOpenGLContext.h \
    NSOpenGL/NSOpenGLDrawable.h \
    NSOpenGL/NSOpenGLPixelBuffer.h \
    NSOpenGL/NSOpenGLPixelFormat.h \
    NSOpenGL/NSOpenGLView.h \
    NSOpenPanel.h \
    NSOutlineView.h \
    NSPickerTouchBarItem.h \
    NSPDFInfo.h \
    NSPDFImageRep.h \
    NSPageLayout.h \
    NSPanGestureRecognizer.h \
    NSPanel.h \
    NSParagraphStyle.h \
    NSPasteboard.h \
    NSPathCell.h \
    NSPathComponentCell.h \
    NSPathControlItem.h \
    NSPathControl.h \
    NSPoofAnimation.h \
    NSPopover.h \
    NSPopUpButton.h \
    NSPopUpButtonCell.h \
    NSPopUpView.h \
    NSPopUpWindow.h \
    NSPredicateEditor.h \
    NSPredicateEditorRowTemplate.h \
    NSPrinter.h \
    NSPrintInfo.h \
    NSPrintOperation.h \
    NSPrintPanel.h \
    NSPrintProgressPanelController.h \
    NSPressureConfiguration.h \
    NSProgressIndicator.h \
    NSResponder.h \
    NSRuleEditor.h \
    NSRuleEditorButtonCell.h \
    NSRuleEditorViewSliceRow.h \
    NSRulerMarker.h \
    NSRulerView.h \
    NSSavePanel.h \
    NSScreen.h \
    NSScrollView.h \
    NSScroller.h \
    NSSearchField.h \
    NSSearchFieldCell.h \
    NSSecureTextField.h \
    NSSecureTextFieldCell.h \
    NSSegmentedControl/NSSegmentItem.h \
    NSSegmentedControl/NSSegmentedCell.h \
    NSSegmentedControl/NSSegmentedControl.h \
    NSShadow.h \
    NSSharingService.h \
    NSSharingServicePickerToolbarItem.h \
    NSSheetContext.h \
    NSSliderAccessory.h \
    NSSliderAccessoryBehavior.h \
    NSSlider.h \
    NSSliderCell.h \
    NSSound.h \
    NSSpeechSynthesizer.h \
    NSSpeechRecognizer.h \
    NSSpellChecker.h \
    NSSpellCheckerTagData.h \
    NSSpellProtocol.h \
    NSSpellingViewController.h \
    NSSplitView.h \
    NSSplitViewController.h \
    NSSplitViewItem.h \
    NSStackView.h \
    NSStatusBar.h \
    NSStatusItem.h \
    NSStatusItem+Private.h \
    NSStepperTouchBarItem.h \
    NSStepper.h \
    NSStepperCell.h \
    NSStoryboard.h \
    NSStringDrawer.h \
    NSStringDrawingContext.h \
    NSStringDrawing.h \
    NSSwitch.h \
    NSSystemInfoPanel/NSSystemInfoPanel.h \
    NSPageController.h \
    NSTabView.h \
    NSTabViewItem.h \
    NSTabViewController.h \
    NSTableCellView.h \
    NSTableColumn.h \
    NSTableCornerView.h \
    NSTableRowView.h \
    NSTableHeaderCell.h \
    NSTableHeaderView.h \
    NSTableViewRowAction.h \
    NSTableView.h \
    NSText.h \
    NSTextAlignmentSupport.h \
    NSTextElement.h \
    NSTextParagraph.h \
    NSTextContentManager.h \
    NSTextContentStorage.h \
    NSTextListElement.h \
    NSTextLayoutManager.h \
    NSTextLayoutFragment.h \
    NSTextLineFragment.h \
    NSTextSelectionNavigation.h \
    NSTextViewportLayoutController.h \
    NSTextAlternatives.h \
    NSTextAttachment.h \
    NSTextAttachmentViewProvider.h \
    NSTextAttachmentCell.h \
    NSTextField.h \
    NSTextFieldCell.h \
    NSTextInsertionIndicator.h \
    NSTextList.h \
    NSTextCheckingController.h \
    NSTextRange.h \
    NSTextSelection.h \
    NSTextTable/NSTextBlock.h \
    NSTextTable/NSTextTable.h \
    NSTextTable/NSTextTableBlock.h \
    NSTextView.subproj/NSBidiHelper.h \
    NSTextView.subproj/NSLayoutManager.h \
    NSTextView.subproj/NSRangeArray.h \
    NSTextView.subproj/NSRulerMarker+NSTextExtensions.h \
    NSTextView.subproj/NSSecureLayoutManager.h \
    NSTextView.subproj/NSSecureTextView.h \
    NSTextView.subproj/NSTextContainer.h \
    NSTextView.subproj/NSTextInput.h \
    NSTextView.subproj/NSTextStorage.h \
    NSTextView.subproj/NSTextStorage_concrete.h \
    NSTextView.subproj/NSTextTab.h \
    NSTextView.subproj/NSTextView.h \
    NSTextView.subproj/NSTextViewSharedData.h \
    NSTextView.subproj/NSATSTypesetter.h \
    NSTextView.subproj/NSTypesetter.h \
    NSTextView.subproj/NSTypesetter_concrete.h \
    NSTextView.subproj/NSUndoTextOperation.h \
    NSThemeFrame.h \
    NSTintConfiguration.h \
    NSTitlebarAccessoryViewController.h \
    NSTokenAttachmentCell.h \
    NSTokenField.h \
    NSTokenFieldCell.h \
    NSToolTipWindow.h \
    NSTouchBar.h \
    NSToolbar.subproj/NSSearchToolbarItem.h \
    NSToolbar.subproj/NSToolbar.h \
    NSToolbar.subproj/NSToolbarCustomizationPalette.h \
    NSToolbar.subproj/NSToolbarCustomizationView.h \
    NSToolbar.subproj/NSToolbarItem.h \
    NSToolbar.subproj/NSToolbarItemGroup.h \
    NSToolbar.subproj/NSToolbarItemView.h \
    NSToolbar.subproj/NSToolbarView.h \
    NSToolbar.subproj/NSTrackingSeparatorToolbarItem.h \
    NSTrackingArea.h \
    NSTreeNode.h \
    NSUserInterfaceCompressionOptions.h \
    NSUserInterfaceValidation.h \
    NSView.h \
    NSView+AutoLayout.h \
    NSView+LayoutHosting.h \
    NSViewBackingLayer.h \
    NSViewController.h \
    NSViewController+Hosting.h \
    NSViewController+Storyboard.h \
    NSVisualEffectView.h \
    NSWindow-Drag.h \
    NSWindow-Private.h \
    NSWindow.h \
    NSWindow+ToolbarStyle.h \
    NSWindowAnimationContext.h \
    RTF.subproj/NSRichTextReader.h \
    RTF.subproj/NSRichTextWriter.h \
    NSWindowTab.h \
    NSWindowTabGroup.h \
    NSWindowController.h \
    NSWindowScripting.h \
    NSWorkspace.h \
    _NSRuleEditorViewSliceHolder.h \
    nib.subproj/NSButtonImageSource.h \
    nib.subproj/NSClassSwapper.h \
    nib.subproj/NSCustomObject.h \
    nib.subproj/NSCustomResource.h \
    nib.subproj/NSCustomView.h \
    nib.subproj/NSIBObjectData.h \
    nib.subproj/NSIBUserDefinedRuntimeAttributesConnector.h \
    nib.subproj/NSNib.h \
    nib.subproj/NSNibAXRelationshipConnector.h \
    nib.subproj/NSNibAuxiliaryActionConnector.h \
    nib.subproj/NSNibBindingConnector.h \
    nib.subproj/NSNibConnector.h \
    nib.subproj/NSNibControlConnector.h \
    nib.subproj/NSNibHelpConnector.h \
    nib.subproj/NSNibLoading.h \
    nib.subproj/NSNibOutletConnector.h \
    nib.subproj/NSWindowTemplate.h

RESOURCES_DIRS = en.lproj de.lproj fr.lproj
RESOURCES_FILES = Info.plist \
	NSToolbar.subproj/NSToolbarPrintItem.tiff \
	NSToolbar.subproj/NSToolbarOverflowArrow.tiff \
	NSToolbar.subproj/NSToolbarShowFontsItem.tiff \
	NSToolbar.subproj/NSToolbarShowColorsItem.tiff \
	NSToolbar.subproj/NSToolbarCustomizeToolbarItem.tiff \
	NSToolbar.subproj/NSToolbarMoreToolbarItems.tiff \
	NSColorPicker.subproj/NSColorPickerColorList.tiff \
	NSColorPicker.subproj/NSColorWheel.png \
	NSColorPicker.subproj/NSColorPickerWheelIcon.png \
	NSColorPicker.subproj/NSColorPickerSlidersGray.tiff \
	NSColorPicker.subproj/NSColorPickerSlidersRGB.tiff \
	NSColorPicker.subproj/NSColorPickerSlidersIcon.png \
	NSColorPicker.subproj/NSColorPickerSlidersHSB.tiff \
	NSColorPicker.subproj/NSColorPickerListIcon.png \
	NSColorPicker.subproj/NSColorPickerSlidersCMYK.tiff \
	NSButtonCell_disclosure_selected.tif \
	NSButtonCell_disclosure_normal.tif \
	NSButtonCell_disclosure_highlighted.tif \
	NSSystemInfoPanel/NSApplicationIcon.tiff \
	NSPoof.png \
	NSAlertPanelExclamation.tiff \
	NSBrowserCellArrow.tiff \
	NSComboBoxCellDown.tiff \
	NSHighlightedBrowserCellArrow.tiff \
	NSHighlightedRadioButton.tiff \
	NSHighlightedSwitch.tiff \
	NSPopUpButtonCellPopUp.tiff \
	NSPopUpButtonCellPullDown.tiff \
	NSRadioButton.tiff \
	NSRulerMarkerTab.tiff \
	NSSplitViewHDimple.tiff \
	NSSplitViewVDimple.tiff \
	NSSwitch.tiff \
	NSKeyboardBinding/StandardKeyBindings.keyBindings

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
    -I${.OBJDIR}/hdr \
    -I${.CURDIR:H} -I${.CURDIR}/Headers -I${.CURDIR:H}/Foundation/Headers \
    -I${.CURDIR:H}/Foundation/platform_posix \
    -I${.CURDIR} -I${.OBJDIR} \
	-I${ROOT_SOURCE_DIR}/include \
	-I${ROOT_SOURCE_DIR}/Kernel/IOKitUser/hid.subproj \
	-I${ROOT_SOURCE_DIR}/Kernel/IOKitUser/hidsystem.subproj \
	-I${ROOT_SOURCE_DIR}/Libraries/zlib \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-D_BuildingFramework -pthread

CFLAGS.NSDiffableDataSource.m += -O2
CFLAGS.NSTableView.m += -O2
OBJCFLAGS += ${CFLAGS.${.IMPSRC:T}}

# LC versions per SDK AppKit.tbd: cur 2685.10.108 compat 45.  Re-exports
# Foundation, ApplicationServices, UIFoundation, and CoreAutoLayout.
LDFLAGS = -pthread -F${SYSROOT_DIR}/System/Library/Frameworks \
    -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
    -Wl,-reexport_framework,Foundation -framework CoreFoundation \
    -framework CoreGraphics -framework CoreText -framework CoreData \
    -framework QuartzCore -framework SkyLight -framework IOSurface -framework IOKit \
    -framework OpenGL -framework Onyx2D -framework CoreUI \
    -framework UniformTypeIdentifiers \
	-lz -lobjc -lSystem \
	-Wl,-current_version,2685.10.108 -Wl,-compatibility_version,45 \
	-Wl,-reexport_framework,ApplicationServices \
	-Wl,-reexport_framework,UIFoundation \
	-Wl,-reexport_framework,CoreAutoLayout

.if exists(${SYSROOT_DIR}/usr/lib/swift/libswiftAppKit.dylib)
LDFLAGS += -Wl,-reexport_library,${SYSROOT_DIR}/usr/lib/swift/libswiftAppKit.dylib
.endif

# Not available yet: an OpenGL implementation, and CGSOrderedWindowNumbers (declared extern in
# NSApplication.m, never defined anywhere).  Allowed undefined *by name*, not
# via -undefined dynamic_lookup (ld64 rejects that for /System dylibs).
UNDEFINED_OK = CGLChoosePixelFormat CGLCreateContext CGLDescribePixelFormat CGLFlushDrawable CGLGetParameter CGLLockContext CGLReleaseContext CGLReleasePixelFormat CGLSetCurrentContext CGLSetParameter CGLUnlockContext CGSOrderedWindowNumbers
.for sym in ${UNDEFINED_OK}
LDFLAGS += -Wl,-U,_${sym}
.endfor

DIRS = \
	NSMenu.subproj \
	NSColorPicker.subproj \
	WindowServer.backend \
	NSKeyboardBinding \
	CoreData_ \
	NSSystemInfoPanel \
	NSOpenGL \
	NSTextView.subproj \
	NSAnimation \
	en.lproj \
	de.lproj \
	fr.lproj \
	NSTextTable \
	NSToolbar.subproj \
	NSKeyValueBinding \
	NSInterfacePart \
	NSSegmentedControl \
	NSCollectionView \
	nib.subproj \
	RTF.subproj \
	NSController \
	NSColor.subproj \
	NSDrawer.subproj \
	UNIDATA \
	NSEvent.subproj

make-obj-dirs: .PHONY
	echo ${FRAMEWORK} ${TARGET} in ${.OBJDIR}
.for subdir in ${DIRS}
	mkdir -pv ${.OBJDIR}/${subdir}
.endfor

fmwkclean:
	rm -rf ${.CURDIR}/Headers

clean-deps:
	rm -f .depend.*


fmwk-install-hook:
	-mv ${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/NSKeyboardBinding/StandardKeyBindings.keyBindings \
		${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/
	-rmdir ${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/NSKeyboardBinding
.for lproj in en.lproj fr.lproj de.lproj
	-cp -R ${.CURDIR}/NSSystemInfoPanel/${lproj}/NSSystemInfoPanel.nib \
                ${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/${lproj}/
.endfor
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
# Binary now lives at Versions/C (Apple SDK layout, FMWK_VERSION=C above);
# keep a Versions/A alias only so in-tree diagnostic relinkers that still
# reference the old A path keep working. Stock binaries use C/Current.
	ln -sfn C ${dir}/${FRAMEWORK}.framework/Versions/A
.endfor
# Keyboard layouts (xkeyboard-config) are installed separately once a
# guest keyboard path exists.

.include <rvn.framework.mk>

# Sources import <AppKit/X.h>, but the headers live in subdirectories and the
# framework's flat Headers/ is only filled after linking.  Stage a flat
# hdr/AppKit/ first and make every object wait for it.
_stage_hdrs: .PHONY
	mkdir -p ${.OBJDIR}/hdr/AppKit
.for h in ${HEADERS}
	@if [ -f ${.CURDIR}/${h} ]; then cp -f ${.CURDIR}/${h} ${.OBJDIR}/hdr/AppKit/${h:T}; else echo "stage: skipping missing header ${h}"; fi
.endfor
	echo '#import <Foundation/NSRaise.h>' > ${.OBJDIR}/hdr/AppKit/NSRaise.h
	cp -f ${.CURDIR:H}/CoreText/KTFont.h ${.OBJDIR}/hdr/AppKit/KTFont.h
${OBJS}: _stage_hdrs

clean: fmwkclean
post-resources: _install-hook
clean: clean-deps
