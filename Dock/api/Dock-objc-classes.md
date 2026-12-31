# Dock — Objective-C class manifest

Source: macOS 26.3.1 (25D2128), Dock 1.8 (2427.2.4.101).

397 classes (name and superclass inventory only; instance sizes, method counts, and ivar counts stripped). Classes whose names begin with `_Tt` are Swift classes with Objective-C metadata; the demangled Swift name is shown in the second column.

| Class | Swift name | Superclass |
|---|---|---|
| `ASAppSwitcher` |  | `NSObject` |
| `ASContinuityBestApplication` |  | `NSObject` |
| `ASContinuityController` |  | `NSObject` |
| `ASDragInfo` |  | `NSObject` |
| `BackgroundEventsController` |  | `NSObject` |
| `BezelIconList` |  | `NSObject` |
| `BezelIconListItemLayer` |  | `CALayer` |
| `BezelIconListLabelLayer` |  | `CALayer` |
| `BezelIconListLayer` |  | `CALayer` |
| `BezelIconListSelectionLayer` |  | `CALayer` |
| `BezelIconListWindow` |  | `WALayerKitWindow` |
| `DOCKAppDeathEvent` |  | `DOCKTileEvent` |
| `DOCKAppHideEvent` |  | `DOCKPSNEvent` |
| `DOCKAppLaunchCompleteEvent` |  | `DOCKPSNEvent` |
| `DOCKAppLaunchEvent` |  | `DOCKTileEvent` |
| `DOCKAppNeedsAttentionEvent` |  | `DOCKTileEvent` |
| `DOCKAppRevealEvent` |  | `DOCKPSNEvent` |
| `DOCKAutoHideDisabledEvent` |  | `DOCKEvent` |
| `DOCKAutoHideEnabledEvent` |  | `DOCKEvent` |
| `DOCKBlockEvent` |  | `DOCKEvent` |
| `DOCKBounceEvent` |  | `DOCKTileEvent` |
| `DOCKContinuityTile` |  | `Tile` |
| `DOCKDesktopTile` |  | `Tile` |
| `DOCKDisplayChangedEvent` |  | `DOCKEvent` |
| `DOCKDownloadDirectory` |  | `NSObject` |
| `DOCKDownloadManager` |  | `NSObject` |
| `DOCKDragDropEvent` |  | `DOCKEvent` |
| `DOCKDragEnterEvent` |  | `DOCKEvent` |
| `DOCKDragLeaveEvent` |  | `DOCKEvent` |
| `DOCKDynamicFolder` |  | `DOCKFolder` |
| `DOCKEvent` |  | `NSObject` |
| `DOCKFileTile` |  | `Tile` |
| `DOCKFileTileFactory` |  | `NSObject` |
| `DOCKFolder` |  | `NSObject` |
| `DOCKFolderTile` |  | `DOCKFileTile` |
| `DOCKFolderTileCacheEntry` |  | `NSObject` |
| `DOCKGestureDefaultHandler` |  | `NSObject` |
| `DOCKGestureEvent` |  | `NSObject` |
| `DOCKGestures` |  | `NSObject` |
| `DOCKGridLayer` |  | `ECScrollableGridLayer` |
| `DOCKHideContinuityTileEvent` |  | `DOCKEvent` |
| `DOCKIndicatorLayer` |  | `CALayer` |
| `DOCKInsertTile` |  | `Tile` |
| `DOCKInstallAddOperation` |  | `DOCKInstallOperation` |
| `DOCKInstallMoveOperation` |  | `DOCKInstallOperation` |
| `DOCKInstallOperation` |  | `NSObject` |
| `DOCKInstallRemoveOperation` |  | `DOCKInstallOperation` |
| `DOCKInstallTransaction` |  | `NSObject` |
| `DOCKInstallUpdateOperation` |  | `DOCKInstallOperation` |
| `DOCKInternalDropEvent` |  | `DOCKTileEvent` |
| `DOCKLabelLayer` |  | `CALayer` |
| `DOCKMaximizeWindowEvent` |  | `DOCKWindowEvent` |
| `DOCKMaximizeWindowWithOrderEvent` |  | `DOCKWindowEvent` |
| `DOCKMinimizedWindowEvent` |  | `DOCKEvent` |
| `DOCKMinimizedWindowsEvent` |  | `DOCKEvent` |
| `DOCKMouseEnterEvent` |  | `DOCKEvent` |
| `DOCKMouseLeaveEvent` |  | `DOCKEvent` |
| `DOCKOrientationChangedEvent` |  | `DOCKEvent` |
| `DOCKPSNEvent` |  | `DOCKEvent` |
| `DOCKPreferences` |  | `NSObject` |
| `DOCKProcessTile` |  | `Tile` |
| `DOCKProgressLayer` |  | `CALayer` |
| `DOCKRecentFileTileRemovedEvent` |  | `DOCKTileEvent` |
| `DOCKRecentsCache` |  | `NSObject` |
| `DOCKRecentsCacheItem` |  | `NSObject` |
| `DOCKRecentsController` |  | `NSObject` |
| `DOCKRecentsDataSource` |  | `NSObject` |
| `DOCKRecentsItem` |  | `NSObject` |
| `DOCKRemoveWindowsEvent` |  | `DOCKPSNEvent` |
| `DOCKScreenSharingModel` |  | `NSObject` |
| `DOCKScreenSharingTile` |  | `Tile` |
| `DOCKSeparatorTile` |  | `Tile` |
| `DOCKSetWindowTitleEvent` |  | `DOCKWindowEvent` |
| `DOCKShowContinuityTileEvent` |  | `DOCKEvent` |
| `DOCKSmartFolderTile` |  | `Tile` |
| `DOCKSpacerTile` |  | `Tile` |
| `DOCKStack` |  | `NSObject` |
| `DOCKStackAnimator` |  | `NSObject` |
| `DOCKStackExpandedHandler` |  | `NSObject` |
| `DOCKStackExpandedItemLayer` |  | `CALayer` |
| `DOCKStackExpandedLayer` |  | `DOCKStackLayer` |
| `DOCKStackFanAnimator` |  | `DOCKStackAnimator` |
| `DOCKStackFanItemLayer` |  | `DOCKStackExpandedItemLayer` |
| `DOCKStackFanLayer` |  | `DOCKStackExpandedLayer` |
| `DOCKStackGoBackButtonLayer` |  | `CALayer` |
| `DOCKStackGridAnimator` |  | `DOCKStackAnimator` |
| `DOCKStackGridItemLayer` |  | `DOCKStackExpandedItemLayer` |
| `DOCKStackGridLayer` |  | `DOCKStackExpandedLayer` |
| `DOCKStackLayer` |  | `CALayer` |
| `DOCKStackPreview` |  | `NSObject` |
| `DOCKStaticScreenSharingModel` |  | `DOCKScreenSharingModel` |
| `DOCKTileEvent` |  | `DOCKEvent` |
| `DOCKTileLayer` |  | `CALayer` |
| `DOCKTileRemovedEvent` |  | `DOCKTileEvent` |
| `DOCKTileSDFElementContents` |  | `NSObject` |
| `DOCKTrashTile` |  | `Tile` |
| `DOCKURLTile` |  | `Tile` |
| `DOCKUpdateMinimizedWindowEvent` |  | `DOCKWindowEvent` |
| `DOCKWindowEvent` |  | `DOCKEvent` |
| `DOCKWindowTile` |  | `Tile` |
| `DOCKWindowUnregisteredEvent` |  | `DOCKWindowEvent` |
| `DPRemoteConnection` |  | `NSObject` |
| `DRAGTimerInfo` |  | `NSObject` |
| `DSXWindowInfo` |  | `NSObject` |
| `DisplayDescriptor` |  | `NSObject` |
| `Displays` |  | `NSObject` |
| `DockAnimationThread` |  | `NSObject` |
| `DockAppEventHandler` |  | `NSObject` |
| `DockBar` |  | `NSObject` |
| `DockBarGestureEventHandler` |  | `NSObject` |
| `DockBarKeyboardEventHandler` |  | `NSObject` |
| `DockBarMouseEventHandler` |  | `NSObject` |
| `DockBarNotificationEventHandler` |  | `NSObject` |
| `DockBarScrollWheelEventHandler` |  | `NSObject` |
| `DockBarSystemDefinedEventHandler` |  | `NSObject` |
| `DockEventQueue` |  | `NSObject` |
| `DockExtra` |  | `NSObject` |
| `DockExtraManager` |  | `NSObject` |
| `DockExtraServer` |  | `NSObject` |
| `DockExtraServerConfiguration` |  | `NSObject` |
| `DockFloatAnimatedProperty` |  | `NSObject` |
| `DockFloatRectAnimatedProperty` |  | `NSObject` |
| `DockGlassMaterialEnvironment` |  | `NSObject` |
| `DockGlassMaterialLayerController` |  | `NSObject` |
| `DockGlassMaterialLayoutConfiguration` |  | `NSObject` |
| `DockGlobals` |  | `NSObject` |
| `DockImmutabilityPreferences` |  | `NSObject` |
| `DockKeyFocusController` |  | `NSObject` |
| `DockNotificationCenterBadgeConnection` |  | `NSObject` |
| `DockNotificationCenterConnection` |  | `NSObject` |
| `DockObjCTypeHelper` |  | `NSObject` |
| `DockSDFElement` |  | `NSObject` |
| `DockSidecarConnection` |  | `NSObject` |
| `DockVisibility` |  | `NSObject` |
| `DockVisibilityDiagnosticState` |  | `NSObject` |
| `DockWindowCopy` |  | `WALayerKitWindow` |
| `DragController` |  | `NSObject` |
| `DragItemComponent` |  | `NSObject` |
| `ECAXObserverStoreWrapper` |  | `NSObject` |
| `ECAlertPanel` |  | `NSObject` |
| `ECCGSConnection` |  | `NSObject` |
| `ECCGSSpace` |  | `NSObject` |
| `ECCartoucheBackdropLayerController` |  | `NSObject` |
| `ECCartoucheGlassLayerController` |  | `NSObject` |
| `ECDirectory` |  | `NSObject` |
| `ECDirectoryFactory` |  | `NSObject` |
| `ECDirectoryFile` |  | `NSObject` |
| `ECDirectoryNameAndModifiedDate` |  | `NSObject` |
| `ECDragManagerEvent` |  | `ECEvent` |
| `ECEvent` |  | `NSObject` |
| `ECEventObserver` |  | `NSObject` |
| `ECFlagLayer` |  | `CALayer` |
| `ECGridLayer` |  | `CALayer` |
| `ECImageGridLayer` |  | `CALayer` |
| `ECItemList` |  | `NSObject` |
| `ECItemListItemLayer` |  | `CALayer` |
| `ECItemListLabelLayer` |  | `ECTextLayer` |
| `ECItemListLayer` |  | `CALayer` |
| `ECLimitQueue` |  | `NSObject` |
| `ECMaterialLayer` |  | `CALayer` |
| `ECModalEventCapture` |  | `NSObject` |
| `ECModalEventCaptureDelegate` |  | `ECModalEventCapture` |
| `ECModalEventController` |  | `NSObject` |
| `ECModalEventControllerHandler` |  | `NSObject` |
| `ECMultiScaleImage` |  | `NSObject` |
| `ECMultiScaleImageCache` |  | `NSObject` |
| `ECPage` |  | `NSObject` |
| `ECPager` |  | `NSObject` |
| `ECPagerControlLayer` |  | `CALayer` |
| `ECPagerIndicatorLayer` |  | `CALayer` |
| `ECPagerLayer` |  | `CALayer` |
| `ECProgressLayer` |  | `CAGradientLayer` |
| `ECRoundBackdropLayerController` |  | `NSObject` |
| `ECRoundGlassLayerController` |  | `NSObject` |
| `ECSBBeginningDragState` |  | `ECSBDragState` |
| `ECSBChangePageDragState` |  | `ECSBMoveItemDragState` |
| `ECSBCloseGroupDragState` |  | `ECSBMoveItemDragState` |
| `ECSBContainerItem` |  | `ECSBItem` |
| `ECSBDragCapture` |  | `NSObject` |
| `ECSBDragState` |  | `NSObject` |
| `ECSBEnvironment` |  | `NSObject` |
| `ECSBEventHandler` |  | `NSObject` |
| `ECSBGridLayer` |  | `ECGridLayer` |
| `ECSBGroup` |  | `NSObject` |
| `ECSBGroupItem` |  | `ECSBContainerItem` |
| `ECSBGroupItemLayer` |  | `ECSBItemLayer` |
| `ECSBGroupLayer` |  | `ECPagerLayer` |
| `ECSBGroupPage` |  | `ECSBPage` |
| `ECSBGroupPager` |  | `ECSBPager` |
| `ECSBItem` |  | `NSObject` |
| `ECSBItemLayer` |  | `CALayer` |
| `ECSBLabelLayer` |  | `CALayer` |
| `ECSBLayer` |  | `ECPagerLayer` |
| `ECSBMoveItemDragState` |  | `ECSBDragState` |
| `ECSBOpenGroupDragState` |  | `ECSBMoveItemDragState` |
| `ECSBOverflowItem` |  | `NSObject` |
| `ECSBPage` |  | `ECPage` |
| `ECSBPageItem` |  | `ECSBContainerItem` |
| `ECSBPager` |  | `ECPager` |
| `ECSBPlaceholderGroupItem` |  | `ECSBGroupItem` |
| `ECSBPlaceholderItem` |  | `ECSBItem` |
| `ECSBPlaceholderItemLayer` |  | `ECSBItemLayer` |
| `ECSBPlaceholderPageItem` |  | `ECSBPageItem` |
| `ECSBProgressLabelLayer` |  | `ECSBLabelLayer` |
| `ECSBSpringboard` |  | `NSObject` |
| `ECSBSpringboardItem` |  | `ECSBContainerItem` |
| `ECScreenTimeController` |  | `NSObject` |
| `ECScrollableGridLayer` |  | `ECGridLayer` |
| `ECScrollbarLayer` |  | `CALayer` |
| `ECShadowTextLayer` |  | `ECTextLayer` |
| `ECSizedIconImageCache` |  | `NSObject` |
| `ECSizedIconImageCacheEntry` |  | `NSObject` |
| `ECSizedIconImageCacheRenderObject` |  | `NSObject` |
| `ECStatusLabelDescription` |  | `NSObject` |
| `ECStatusLabelLayer` |  | `CALayer` |
| `ECTextInputLayer` |  | `CALayer` |
| `ECTextLayer` |  | `CATextLayer` |
| `ECTooltipLayer` |  | `CALayer` |
| `Environment` |  | `NSObject` |
| `FullscreenSpace` |  | `ManagedSpace` |
| `HotCorners` |  | `NSObject` |
| `IconAppearance` |  | `NSObject` |
| `LPApp` |  | `LPRunnable` |
| `LPAppManager` |  | `NSObject` |
| `LPAppNSCacheDelegate` |  | `NSObject` |
| `LPAppSource` |  | `NSObject` |
| `LPAppTree` |  | `LPAppTreeNode` |
| `LPAppTreeApp` |  | `LPAppTreeNode` |
| `LPAppTreeNode` |  | `NSObject` |
| `LPCompletionBlock` |  | `NSObject` |
| `LPDatabaseException` |  | `NSException` |
| `LPDownloadingApp` |  | `LPItem` |
| `LPGroup` |  | `LPItem` |
| `LPItem` |  | `NSObject` |
| `LPLayout` |  | `NSObject` |
| `LPLayoutExcludeList` |  | `NSObject` |
| `LPLayoutIncludeAsGameList` |  | `NSObject` |
| `LPPage` |  | `LPGroup` |
| `LPPlaceholder` |  | `LPItem` |
| `LPRoot` |  | `LPPage` |
| `LPRunnable` |  | `LPItem` |
| `LPSpringboard` |  | `Springboard` |
| `LPSpringboardConnection` |  | `NSObject` |
| `LPStorage` |  | `NSObject` |
| `LPStorageStatementCache` |  | `NSObject` |
| `LPStorageTransaction` |  | `NSObject` |
| `ManagedSpace` |  | `NSObject` |
| `MinimizedWindowList` |  | `NSObject` |
| `ProcessUIModeManager` |  | `NSObject` |
| `SBGamePage` |  | `NSObject` |
| `SBSearchPage` |  | `NSObject` |
| `SmartFolderItem` |  | `NSObject` |
| `Spaces` |  | `NSObject` |
| `Spotlight` |  | `NSObject` |
| `Springboard` |  | `NSObject` |
| `SpringboardDragCacheItem` |  | `NSObject` |
| `Tile` |  | `NSObject` |
| `TileDragWindow` |  | `WALayerKitWindow` |
| `TileSpace` |  | `ManagedSpace` |
| `UniversalControlConnection` |  | `NSObject` |
| `WALayerKitWindow` |  | `WAWindow` |
| `WATransactionHook` |  | `NSObject` |
| `WAWindow` |  | `NSObject` |
| `WVMinimizedAndRecentsItemLayer` |  | `ECItemListItemLayer` |
| `WindowDragController` |  | `NSObject` |
| `_DOCKFolderProgress` |  | `NSObject` |
| `_DOCKStackGridHoverLayer` |  | `ECTooltipLayer` |
| `_ECAlertPanelBackgroundLayer` |  | `CALayer` |
| `_ECDividerLineLayer` |  | `CALayer` |
| `_ECVibrantTextLayer` |  | `CALayer` |
| `_LPGroupPromise` |  | `NSObject` |
| `_LPLayoutContainsRule` |  | `_LPLayoutRule` |
| `_LPLayoutMatchRule` |  | `_LPLayoutRule` |
| `_LPLayoutPrefixRule` |  | `_LPLayoutRule` |
| `_LPLayoutRule` |  | `NSObject` |
| `_SpaceInfo` |  | `NSObject` |
| `_TtC12EyeCandyCore10LimitQueue` | `EyeCandyCore.LimitQueue` | `_TtCs12_SwiftObject` |
| `_TtC12EyeCandyCore18DarwinNotification` | `EyeCandyCore.DarwinNotification` | `_TtCs12_SwiftObject` |
| `_TtC12EyeCandyCore9MIGServer` | `EyeCandyCore.MIGServer` | `_TtCs12_SwiftObject` |
| `_TtC13EyeCandySwift7Finally` | `EyeCandySwift.Finally` | `_TtCs12_SwiftObject` |
| `_TtC16EyeCandyGraphics15CGSTrackingArea` | `EyeCandyGraphics.CGSTrackingArea` | `_TtCs12_SwiftObject` |
| `_TtC16EyeCandyGraphics9Animation` | `EyeCandyGraphics.Animation` | `_TtCs12_SwiftObject` |
| `_TtC21EyeCandyAccessibility23AccessibleObserverStore` | `EyeCandyAccessibility.AccessibleObserverStore` | `_TtCs12_SwiftObject` |
| `_TtC4DockP33_4863F5CB43BD28B64D2549B24D64264119ResourceBundleClass` | `Dock.(ResourceBundleClass in _4863F5CB43BD28B64D2549B24D642641)` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore10KitMessage` | `DockCore.KitMessage` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore10ProxySpace` | `DockCore.ProxySpace` | `ManagedSpace` |
| `_TtC8DockCore10Transition` | `DockCore.Transition` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore11ShowDesktop` | `DockCore.ShowDesktop` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore11TwoUpPicker` | `DockCore.TwoUpPicker` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore11WindowProxy` | `DockCore.WindowProxy` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore12TwoUpTooltip` | `DockCore.TwoUpTooltip` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore13AppIconWindow` | `DockCore.AppIconWindow` | `WAWindow` |
| `_TtC8DockCore13DisplaySpaces` | `DockCore.DisplaySpaces` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore13MCDragContext` | `DockCore.MCDragContext` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore13PPTConnection` | `DockCore.PPTConnection` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore13SpaceSwitcher` | `DockCore.SpaceSwitcher` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore14MissionControl` | `DockCore.MissionControl` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore14SpacesBarSpace` | `DockCore.SpacesBarSpace` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore16ECVelocityFilter` | `DockCore.ECVelocityFilter` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore16LegacyFloorLayer` | `DockCore.LegacyFloorLayer` | `CALayer` |
| `_TtC8DockCore16MenuHelperClient` | `DockCore.MenuHelperClient` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore16ModernFloorLayer` | `DockCore.ModernFloorLayer` | `CALayer` |
| `_TtC8DockCore16ShowFrontWindows` | `DockCore.ShowFrontWindows` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore17AppInstallMonitor` | `DockCore.AppInstallMonitor` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore17ECEventConnection` | `DockCore.ECEventConnection` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore17ExposeTransaction` | `DockCore.ExposeTransaction` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore17SystemDiagnostics` | `DockCore.SystemDiagnostics` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore18SpacesAgentMessage` | `DockCore.SpacesAgentMessage` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore19CoreDragEventWindow` | `DockCore.CoreDragEventWindow` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore19ECCombinedDirectory` | `DockCore.ECCombinedDirectory` | `ECDirectory` |
| `_TtC8DockCore19SystemLocaleMonitor` | `DockCore.SystemLocaleMonitor` | `NSObject` |
| `_TtC8DockCore19UserSpaceController` | `DockCore.UserSpaceController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore20DockHelperConnection` | `DockCore.DockHelperConnection` | `NSObject` |
| `_TtC8DockCore20ECWindowTitleTooltip` | `DockCore.ECWindowTitleTooltip` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore20SpaceSwitcherDisplay` | `DockCore.SpaceSwitcherDisplay` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore20SpotlightXPCListener` | `DockCore.SpotlightXPCListener` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore20TwoUpLayerController` | `DockCore.TwoUpLayerController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore21ExposeEventController` | `DockCore.ExposeEventController` | `NSObject` |
| `_TtC8DockCore21PeriodicAnalyticsTask` | `DockCore.PeriodicAnalyticsTask` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore21SpaceSwitchTransition` | `DockCore.SpaceSwitchTransition` | `_TtC8DockCore10Transition` |
| `_TtC8DockCore21SystemTouchbarMonitor` | `DockCore.SystemTouchbarMonitor` | `NSObject` |
| `_TtC8DockCore22DesktopWallpaperWindow` | `DockCore.DesktopWallpaperWindow` | `NSObject` |
| `_TtC8DockCore22ExposeWindowDragHelper` | `DockCore.ExposeWindowDragHelper` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore22FluidGestureController` | `DockCore.FluidGestureController` | `NSObject` |
| `_TtC8DockCore23EventControllerDelegate` | `DockCore.EventControllerDelegate` | `NSObject` |
| `_TtC8DockCore23SystemAppearanceMonitor` | `DockCore.SystemAppearanceMonitor` | `NSObject` |
| `_TtC8DockCore23SystemScreenLockMonitor` | `DockCore.SystemScreenLockMonitor` | `NSObject` |
| `_TtC8DockCore23SystemWorkspacesMonitor` | `DockCore.SystemWorkspacesMonitor` | `NSObject` |
| `_TtC8DockCore23WallpaperLayerContainer` | `DockCore.WallpaperLayerContainer` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore23WindowManagerConnection` | `DockCore.WindowManagerConnection` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore24SpaceEnterExitTransition` | `DockCore.SpaceEnterExitTransition` | `_TtC8DockCore10Transition` |
| `_TtC8DockCore24SpacesBarDragCoordinator` | `DockCore.SpacesBarDragCoordinator` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore24SystemAccentColorMonitor` | `DockCore.SystemAccentColorMonitor` | `NSObject` |
| `_TtC8DockCore25AdditiveAnimationCAAction` | `DockCore.AdditiveAnimationCAAction` | `NSObject` |
| `_TtC8DockCore25AnimationFunctionAnimator` | `DockCore.AnimationFunctionAnimator` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore25ExposeSpacesBarController` | `DockCore.ExposeSpacesBarController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore25FullScreenSpaceController` | `DockCore.FullScreenSpaceController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore25SpacesBarWindowController` | `DockCore.SpacesBarWindowController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore25SystemDisplaySleepMonitor` | `DockCore.SystemDisplaySleepMonitor` | `NSObject` |
| `_TtC8DockCore25SystemDownloadFileMonitor` | `DockCore.SystemDownloadFileMonitor` | `NSObject` |
| `_TtC8DockCore25SystemExternalMenuMonitor` | `DockCore.SystemExternalMenuMonitor` | `NSObject` |
| `_TtC8DockCore26GroupedUserSpaceController` | `DockCore.GroupedUserSpaceController` | `_TtC8DockCore19UserSpaceController` |
| `_TtC8DockCore26ShowFrontWindowsController` | `DockCore.ShowFrontWindowsController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore26SiriDockIconChangeListener` | `DockCore.SiriDockIconChangeListener` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore27SpacesBarAddLayerController` | `DockCore.SpacesBarAddLayerController` | `_TtC8DockCore29SpacesBarSpaceLayerController` |
| `_TtC8DockCore27SystemAXReduceMotionMonitor` | `DockCore.SystemAXReduceMotionMonitor` | `NSObject` |
| `_TtC8DockCore27SystemDisplayCaptureMonitor` | `DockCore.SystemDisplayCaptureMonitor` | `NSObject` |
| `_TtC8DockCore27SystemIconAppearanceMonitor` | `DockCore.SystemIconAppearanceMonitor` | `NSObject` |
| `_TtC8DockCore27SystemSessionConsoleMonitor` | `DockCore.SystemSessionConsoleMonitor` | `NSObject` |
| `_TtC8DockCore28ShowFrontEnterExitTransition` | `DockCore.ShowFrontEnterExitTransition` | `_TtC8DockCore10Transition` |
| `_TtC8DockCore28ShowFrontSwitchAppTransition` | `DockCore.ShowFrontSwitchAppTransition` | `_TtC8DockCore10Transition` |
| `_TtC8DockCore28SpacesBarPlusLayerController` | `DockCore.SpacesBarPlusLayerController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore28SystemApplicationHangMonitor` | `DockCore.SystemApplicationHangMonitor` | `NSObject` |
| `_TtC8DockCore28SystemApplicationUninstaller` | `DockCore.SystemApplicationUninstaller` | `NSObject` |
| `_TtC8DockCore28SystemMenuBarAutohideMonitor` | `DockCore.SystemMenuBarAutohideMonitor` | `NSObject` |
| `_TtC8DockCore29SpacesBarCloseLayerController` | `DockCore.SpacesBarCloseLayerController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore29SpacesBarFSAddLayerController` | `DockCore.SpacesBarFSAddLayerController` | `_TtC8DockCore29SpacesBarSpaceLayerController` |
| `_TtC8DockCore29SpacesBarSpaceLayerController` | `DockCore.SpacesBarSpaceLayerController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore29SpacesBarTitleLayerController` | `DockCore.SpacesBarTitleLayerController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore29SystemApplicationStateMonitor` | `DockCore.SystemApplicationStateMonitor` | `NSObject` |
| `_TtC8DockCore29SystemWritingDirectionMonitor` | `DockCore.SystemWritingDirectionMonitor` | `NSObject` |
| `_TtC8DockCore31SpaceEnterExitVisibleTransition` | `DockCore.SpaceEnterExitVisibleTransition` | `_TtC8DockCore24SpaceEnterExitTransition` |
| `_TtC8DockCore31SystemAXIncreaseContrastMonitor` | `DockCore.SystemAXIncreaseContrastMonitor` | `NSObject` |
| `_TtC8DockCore33SystemAXReduceTransparencyMonitor` | `DockCore.SystemAXReduceTransparencyMonitor` | `NSObject` |
| `_TtC8DockCore33SystemReduceDesktopTintingMonitor` | `DockCore.SystemReduceDesktopTintingMonitor` | `NSObject` |
| `_TtC8DockCore33SystemSpringingPreferencesMonitor` | `DockCore.SystemSpringingPreferencesMonitor` | `NSObject` |
| `_TtC8DockCore34SpacesBarSpacesListLayerController` | `DockCore.SpacesBarSpacesListLayerController` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore35WallpaperAgentDesktopPictureManager` | `DockCore.WallpaperAgentDesktopPictureManager` | `NSObject` |
| `_TtC8DockCore36SystemApplicationRegistrationMonitor` | `DockCore.SystemApplicationRegistrationMonitor` | `NSObject` |
| `_TtC8DockCore36SystemSessionRemoteConnectionMonitor` | `DockCore.SystemSessionRemoteConnectionMonitor` | `NSObject` |
| `_TtC8DockCore39SystemScrollbarPagingPreferencesMonitor` | `DockCore.SystemScrollbarPagingPreferencesMonitor` | `NSObject` |
| `_TtC8DockCore40SpaceTransitionEnterExitToDifferentSpace` | `DockCore.SpaceTransitionEnterExitToDifferentSpace` | `_TtC8DockCore24SpaceEnterExitTransition` |
| `_TtC8DockCore40SystemDockImmutabilityPreferencesMonitor` | `DockCore.SystemDockImmutabilityPreferencesMonitor` | `NSObject` |
| `_TtC8DockCore43SystemScrollbarVisibilityPreferencesMonitor` | `DockCore.SystemScrollbarVisibilityPreferencesMonitor` | `NSObject` |
| `_TtC8DockCore58SpaceTransitionEnterExitToDifferentSpaceSpacesSpanDisplays` | `DockCore.SpaceTransitionEnterExitToDifferentSpaceSpacesSpanDisplays` | `_TtC8DockCore24SpaceEnterExitTransition` |
| `_TtC8DockCore8MenuItem` | `DockCore.MenuItem` | `_TtCs12_SwiftObject` |
| `_TtC8DockCore8WVExpose` | `DockCore.WVExpose` | `NSObject` |
| `_TtC8DockCore9DockAgent` | `DockCore.DockAgent` | `NSObject` |
| `_TtC8DockCore9MenuGroup` | `DockCore.MenuGroup` | `_TtCs12_SwiftObject` |
| `_TtC8DockCoreP33_565896611C050AD0423D03CFF7C040F615LoginTransition` | `DockCore.(LoginTransition in _565896611C050AD0423D03CFF7C040F6)` | `NSObject` |
| `_TtC8DockCoreP33_565896611C050AD0423D03CFF7C040F617SessionAgentProxy` | `DockCore.(SessionAgentProxy in _565896611C050AD0423D03CFF7C040F6)` | `_TtCs12_SwiftObject` |
| `_TtC8DockCoreP33_C08327DB23FC3EFD6DF25D20A1623C1F20AnyTypeErasedMonitor` | `DockCore.(AnyTypeErasedMonitor in _C08327DB23FC3EFD6DF25D20A1623C1F)` | `_TtCs12_SwiftObject` |
| `_TtC8DockCoreP33_CC59F61AC627A52DBA0F7906C070FBF97UUIDBox` | `DockCore.(UUIDBox in _CC59F61AC627A52DBA0F7906C070FBF9)` | `_TtCs12_SwiftObject` |
| `_TtC8DockCoreP33_DAB462F3E16C05B49695C94E94F8954420DLMaterialSDFTracker` | `DockCore.(DLMaterialSDFTracker in _DAB462F3E16C05B49695C94E94F89544)` | `_TtCs12_SwiftObject` |
| `_TtC8DockCoreP33_DAB462F3E16C05B49695C94E94F895446DLView` | `DockCore.(DLView in _DAB462F3E16C05B49695C94E94F89544)` | `NSObject` |
| `_TtCC16EyeCandyGraphics9AnimationP33_BA44E8CCCF1270F755DCE1E006221CF517AnimationDelegate` | `EyeCandyGraphics.Animation.(AnimationDelegate in _BA44E8CCCF1270F755DCE1E006221CF5)` | `NSObject` |
| `_TtCC8DockCore13SpaceSwitcherP33_E1B602ACD42D3F55AE3B5F12FAD6D4CE7Capture` | `DockCore.SpaceSwitcher.(Capture in _E1B602ACD42D3F55AE3B5F12FAD6D4CE)` | `_TtCs12_SwiftObject` |
| `_TtCC8DockCore16ShowFrontWindowsP33_5917A89E82C1471C7142FD84E56ADD6110ObjCBridge` | `DockCore.ShowFrontWindows.(ObjCBridge in _5917A89E82C1471C7142FD84E56ADD61)` | `NSObject` |
| `_TtCC8DockCore25SpacesBarWindowController23EventControllerDelegate` | `DockCore.SpacesBarWindowController.EventControllerDelegate` | `NSObject` |
| `_TtCC8DockCore26GroupedUserSpaceController31SpaceClusterExpansionTransition` | `DockCore.GroupedUserSpaceController.SpaceClusterExpansionTransition` | `_TtC8DockCore10Transition` |
| `_TtCC8DockCore35WallpaperAgentDesktopPictureManagerP33_565896611C050AD0423D03CFF7C040F622ForceHideDockAssertion` | `DockCore.WallpaperAgentDesktopPictureManager.(ForceHideDockAssertion in _565896611C050AD0423D03CFF7C040F6)` | `_TtCs12_SwiftObject` |
| `_TtCE8DockCoreCSo8WAWindowP33_31D2CC256FE4131FD1E761C75B45127710Collection` | `(extension in DockCore):__C.WAWindow.(Collection in _31D2CC256FE4131FD1E761C75B451277)` | `_TtCs12_SwiftObject` |
| `_TtCE8DockCoreCSo9Spotlight12FluidGesture` | `(extension in DockCore):__C.Spotlight.FluidGesture` | `_TtCs12_SwiftObject` |
| `_TtCV21EyeCandyAccessibility13AccessibilityP33_5E0983829D90617BC1B8F6265B59B64013ElementStream` | `EyeCandyAccessibility.Accessibility.(ElementStream in _5E0983829D90617BC1B8F6265B59B640)` | `_TtCs12_SwiftObject` |
| `_TtCV21EyeCandyAccessibility13AccessibilityP33_5E0983829D90617BC1B8F6265B59B64016ElementGenerator` | `EyeCandyAccessibility.Accessibility.(ElementGenerator in _5E0983829D90617BC1B8F6265B59B640)` | `_TtCs12_SwiftObject` |
| `_TtCV8DockCore14SpringBehavior7Storage` | `DockCore.SpringBehavior.Storage` | `_TtCs12_SwiftObject` |
| `_TtCV8DockCore16ReplacementImageP33_B1ED4A5EAC1E1EA5AE085FBDFE8185ED6Bitmap` | `DockCore.ReplacementImage.(Bitmap in _B1ED4A5EAC1E1EA5AE085FBDFE8185ED)` | `_TtCs12_SwiftObject` |
