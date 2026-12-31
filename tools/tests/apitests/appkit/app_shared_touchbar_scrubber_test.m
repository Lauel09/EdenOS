/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#import <stdio.h>
#import <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

@interface TestLazyTouchBarResponder : NSResponder
@property (nonatomic, assign) NSInteger makeTouchBarCalls;
@end

@implementation TestLazyTouchBarResponder
- (NSTouchBar *)makeTouchBar {
    self.makeTouchBarCalls++;
    return [[NSTouchBar alloc] init];
}
@end

@interface TestScrubberDataSource : NSObject <NSScrubberDataSource, NSScrubberFlowLayoutDelegate>
@property (nonatomic, copy) NSArray<NSString *> *titles;
@property (nonatomic, assign) NSInteger viewCalls;
@end

@implementation TestScrubberDataSource

- (NSInteger)numberOfItemsForScrubber:(NSScrubber *)scrubber {
    (void)scrubber;
    return (NSInteger)[self.titles count];
}

- (__kindof NSScrubberItemView *)scrubber:(NSScrubber *)scrubber
                       viewForItemAtIndex:(NSInteger)index {
    self.viewCalls++;
    NSScrubberTextItemView *item =
        (NSScrubberTextItemView *)[scrubber makeItemWithIdentifier:@"textItem" owner:self];
    if (item != nil && index >= 0 && index < (NSInteger)[self.titles count]) {
        item.title = self.titles[(NSUInteger)index];
    }
    return item;
}

- (NSSize)scrubber:(NSScrubber *)scrubber
                layout:(NSScrubberFlowLayout *)layout
    sizeForItemAtIndex:(NSInteger)itemIndex {
    (void)scrubber;
    (void)layout;
    return NSMakeSize(60.0 + (CGFloat)itemIndex * 10.0, 30.0);
}

@end

@interface TestCandidateDelegate : NSObject <NSCandidateListTouchBarItemDelegate>
@property (nonatomic, assign) NSInteger visibilityChanges;
@end

@implementation TestCandidateDelegate

- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem
    changedCandidateListVisibility:(BOOL)isVisible {
    (void)anItem;
    (void)isVisible;
    self.visibilityChanges++;
}

@end

@interface TestTouchBarActionTarget : NSObject
@property (nonatomic, assign) NSInteger count;
- (void)didTrigger:(id)sender;
@end

@implementation TestTouchBarActionTarget
- (void)didTrigger:(id)sender {
    (void)sender;
    self.count++;
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Exported constants */
        check("const_candidate_list_id",
              NSTouchBarItemIdentifierCandidateList != nil &&
                  [NSTouchBarItemIdentifierCandidateList
                      isEqualToString:@"NSTouchBarItemIdentifierCandidateList"]);
        check(
            "const_color_picker_fill_image_name",
            NSImageNameTouchBarColorPickerFill != nil &&
                [NSImageNameTouchBarColorPickerFill isEqualToString:@"NSTouchBarColorPickerFill"]);
        check("const_slider_accessory_widths",
              NSSliderAccessoryWidthDefault == 36.0 && NSSliderAccessoryWidthWide == 72.0);

        /* 2. NSGroupTouchBarItem */
        NSCustomTouchBarItem *itemA =
            [[NSCustomTouchBarItem alloc] initWithIdentifier:@"com.eden.item.a"];
        NSCustomTouchBarItem *itemB =
            [[NSCustomTouchBarItem alloc] initWithIdentifier:@"com.eden.item.b"];
        NSGroupTouchBarItem *groupItem =
            [NSGroupTouchBarItem groupItemWithIdentifier:@"com.eden.group.1"
                                                   items:@[ itemA, itemB ]];
        check("group_hierarchy", [groupItem isKindOfClass:[NSGroupTouchBarItem class]] &&
                                     [groupItem isKindOfClass:[NSTouchBarItem class]]);
        check("group_identifier_and_bar",
              [groupItem.identifier isEqualToString:@"com.eden.group.1"] &&
                  groupItem.groupTouchBar != nil &&
                  groupItem.groupTouchBar.defaultItemIdentifiers.count == 2 &&
                  [groupItem.groupTouchBar.defaultItemIdentifiers[0]
                      isEqualToString:@"com.eden.item.a"] &&
                  [groupItem.groupTouchBar.defaultItemIdentifiers[1]
                      isEqualToString:@"com.eden.item.b"]);
        check("group_item_lookup",
              [groupItem.groupTouchBar itemForIdentifier:@"com.eden.item.a"] == itemA &&
                  [groupItem.groupTouchBar itemForIdentifier:@"com.eden.item.b"] == itemB);
        check("group_defaults", groupItem.prefersEqualWidths == NO &&
                                    groupItem.preferredItemWidth == -1.0 &&
                                    groupItem.groupUserInterfaceLayoutDirection ==
                                        NSUserInterfaceLayoutDirectionLeftToRight &&
                                    [groupItem.customizationLabel isEqualToString:@""]);
        groupItem.prefersEqualWidths = YES;
        groupItem.preferredItemWidth = 120.0;
        groupItem.groupUserInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionRightToLeft;
        groupItem.customizationLabel = @"Formatting";
        check("group_mutators", groupItem.prefersEqualWidths == YES &&
                                    groupItem.preferredItemWidth == 120.0 &&
                                    groupItem.groupUserInterfaceLayoutDirection ==
                                        NSUserInterfaceLayoutDirectionRightToLeft &&
                                    [groupItem.customizationLabel isEqualToString:@"Formatting"]);
        NSGroupTouchBarItem *alertGroup =
            [NSGroupTouchBarItem alertStyleGroupItemWithIdentifier:@"com.eden.group.alert"];
        check("group_alert_factory",
              [alertGroup isKindOfClass:[NSGroupTouchBarItem class]] &&
                  [alertGroup.identifier isEqualToString:@"com.eden.group.alert"] &&
                  alertGroup.groupTouchBar != nil);

        /* 3. NSSliderTouchBarItem */
        NSSliderTouchBarItem *sliderItem =
            [[NSSliderTouchBarItem alloc] initWithIdentifier:@"com.eden.slider.1"];
        check("slider_hierarchy", [sliderItem isKindOfClass:[NSSliderTouchBarItem class]] &&
                                      [sliderItem isKindOfClass:[NSTouchBarItem class]]);
        check("slider_defaults",
              [sliderItem.identifier isEqualToString:@"com.eden.slider.1"] &&
                  sliderItem.slider != nil && [sliderItem.slider isKindOfClass:[NSSlider class]] &&
                  sliderItem.view != nil && sliderItem.label == nil &&
                  sliderItem.valueAccessoryWidth == NSSliderAccessoryWidthDefault &&
                  [sliderItem.customizationLabel isEqualToString:@""]);
        TestTouchBarActionTarget *target = [[TestTouchBarActionTarget alloc] init];
        sliderItem.label = @"Zoom";
        sliderItem.doubleValue = 0.75;
        sliderItem.minimumSliderWidth = 80.0;
        sliderItem.maximumSliderWidth = 240.0;
        sliderItem.valueAccessoryWidth = NSSliderAccessoryWidthWide;
        sliderItem.target = target;
        sliderItem.action = @selector(didTrigger:);
        sliderItem.customizationLabel = @"Zoom Slider";
        check("slider_mutators",
              [sliderItem.label isEqualToString:@"Zoom"] && sliderItem.doubleValue == 0.75 &&
                  sliderItem.slider.doubleValue == 0.75 && sliderItem.minimumSliderWidth == 80.0 &&
                  sliderItem.maximumSliderWidth == 240.0 &&
                  sliderItem.valueAccessoryWidth == NSSliderAccessoryWidthWide &&
                  sliderItem.target == target && sliderItem.action == @selector(didTrigger:) &&
                  [sliderItem.customizationLabel isEqualToString:@"Zoom Slider"]);

        /* 4. NSColorPickerTouchBarItem */
        NSColorPickerTouchBarItem *colorPicker =
            [NSColorPickerTouchBarItem colorPickerWithIdentifier:@"com.eden.color.1"];
        check("color_picker_hierarchy",
              [colorPicker isKindOfClass:[NSColorPickerTouchBarItem class]] &&
                  [colorPicker isKindOfClass:[NSTouchBarItem class]]);
        check("color_picker_defaults",
              [colorPicker.identifier isEqualToString:@"com.eden.color.1"] &&
                  colorPicker.isEnabled == YES && colorPicker.color != nil &&
                  colorPicker.allowedColorSpaces == nil &&
                  colorPicker.customizationLabel.length > 0);
        NSColor *red = [NSColor redColor];
        colorPicker.color = red;
        colorPicker.showsAlpha = NO;
        colorPicker.enabled = NO;
        colorPicker.target = target;
        colorPicker.action = @selector(didTrigger:);
        colorPicker.customizationLabel = @"Accent Color";
        check("color_picker_mutators",
              colorPicker.color != nil && colorPicker.showsAlpha == NO &&
                  colorPicker.isEnabled == NO && colorPicker.target == target &&
                  colorPicker.action == @selector(didTrigger:) &&
                  [colorPicker.customizationLabel isEqualToString:@"Accent Color"]);
        NSColorPickerTouchBarItem *textPicker =
            [NSColorPickerTouchBarItem textColorPickerWithIdentifier:@"com.eden.color.text"];
        NSColorPickerTouchBarItem *strokePicker =
            [NSColorPickerTouchBarItem strokeColorPickerWithIdentifier:@"com.eden.color.stroke"];
        NSImage *customImg = [[NSImage alloc] initWithSize:NSMakeSize(16.0, 16.0)];
        NSColorPickerTouchBarItem *customPicker =
            [NSColorPickerTouchBarItem colorPickerWithIdentifier:@"com.eden.color.custom"
                                                     buttonImage:customImg];
        check("color_picker_factories",
              [textPicker isKindOfClass:[NSColorPickerTouchBarItem class]] &&
                  [strokePicker isKindOfClass:[NSColorPickerTouchBarItem class]] &&
                  [customPicker isKindOfClass:[NSColorPickerTouchBarItem class]] &&
                  [customPicker.identifier isEqualToString:@"com.eden.color.custom"]);

        /* 5. NSCandidateListTouchBarItem */
        NSCandidateListTouchBarItem *candItem = [[NSCandidateListTouchBarItem alloc]
            initWithIdentifier:NSTouchBarItemIdentifierCandidateList];
        check("candidate_hierarchy", [candItem isKindOfClass:[NSCandidateListTouchBarItem class]] &&
                                         [candItem isKindOfClass:[NSTouchBarItem class]]);
        check("candidate_defaults",
              [candItem.identifier isEqualToString:NSTouchBarItemIdentifierCandidateList] &&
                  candItem.isCollapsed == NO && candItem.allowsCollapsing == YES &&
                  candItem.allowsTextInputContextCandidates == YES && candItem.candidates != nil &&
                  candItem.candidates.count == 0 &&
                  [candItem.customizationLabel isEqualToString:@""]);
        TestCandidateDelegate *candDel = [[TestCandidateDelegate alloc] init];
        candItem.delegate = candDel;
        candItem.collapsed = YES;
        check("candidate_collapse_when_allowed", candItem.isCollapsed == YES);
        candItem.allowsCollapsing = NO;
        candItem.allowsTextInputContextCandidates = NO;
        [candItem setCandidates:@[ @"alpha", @"beta", @"gamma" ]
               forSelectedRange:NSMakeRange(0, 1)
                       inString:@"a"];
        candItem.attributedStringForCandidate = ^NSAttributedString *(id cand, NSInteger idx) {
            (void)idx;
            return [[NSAttributedString alloc] initWithString:(NSString *)cand];
        };
        candItem.customizationLabel = @"Suggestions";
        check("candidate_mutators_and_list",
              candItem.delegate == candDel && candItem.isCollapsed == NO &&
                  candItem.allowsCollapsing == NO &&
                  candItem.allowsTextInputContextCandidates == NO &&
                  candItem.candidates.count == 3 &&
                  [candItem.candidates[0] isEqualToString:@"alpha"] &&
                  [candItem.candidates[2] isEqualToString:@"gamma"] &&
                  candItem.attributedStringForCandidate != nil &&
                  [candItem.customizationLabel isEqualToString:@"Suggestions"]);
        NSView *plainView = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
        check("nsview_candidate_category_default", plainView.candidateListTouchBarItem == nil);

        /* 6. NSScrubberSelectionStyle */
        NSScrubberSelectionStyle *outlineStyle = [NSScrubberSelectionStyle outlineOverlayStyle];
        NSScrubberSelectionStyle *roundedStyle = [NSScrubberSelectionStyle roundedBackgroundStyle];
        NSScrubberSelectionStyle *baseStyle = [[NSScrubberSelectionStyle alloc] init];
        NSScrubberSelectionView *outlineView = [outlineStyle makeSelectionView];
        NSScrubberSelectionView *roundedView = [roundedStyle makeSelectionView];
        check("scrubber_selection_style_factories",
              outlineStyle != nil && roundedStyle != nil &&
                  [outlineStyle isKindOfClass:[NSScrubberSelectionStyle class]] &&
                  [roundedStyle isKindOfClass:[NSScrubberSelectionStyle class]] &&
                  [outlineView isKindOfClass:[NSScrubberSelectionView class]] &&
                  [roundedView isKindOfClass:[NSScrubberSelectionView class]] &&
                  [baseStyle makeSelectionView] == nil);

        /* 7. NSScrubberItemView, NSScrubberTextItemView, NSScrubberImageItemView */
        NSScrubberItemView *baseItemView =
            [[NSScrubberItemView alloc] initWithFrame:NSMakeRect(0, 0, 50, 30)];
        check("scrubber_item_view_hierarchy",
              [baseItemView isKindOfClass:[NSScrubberItemView class]] &&
                  [baseItemView isKindOfClass:[NSScrubberArrangedView class]] &&
                  [baseItemView isKindOfClass:[NSView class]] && baseItemView.isSelected == NO &&
                  baseItemView.isHighlighted == NO);
        baseItemView.selected = YES;
        baseItemView.highlighted = YES;
        check("scrubber_item_view_state",
              baseItemView.isSelected == YES && baseItemView.isHighlighted == YES);

        NSScrubberTextItemView *textItemView =
            [[NSScrubberTextItemView alloc] initWithFrame:NSMakeRect(0, 0, 80, 30)];
        textItemView.title = @"Terminal 1";
        check("scrubber_text_item_view",
              [textItemView isKindOfClass:[NSScrubberTextItemView class]] &&
                  [textItemView isKindOfClass:[NSScrubberItemView class]] &&
                  textItemView.textField != nil &&
                  [textItemView.textField isKindOfClass:[NSTextField class]] &&
                  [textItemView.title isEqualToString:@"Terminal 1"] &&
                  [textItemView.textField.stringValue isEqualToString:@"Terminal 1"]);

        NSScrubberImageItemView *imageItemView =
            [[NSScrubberImageItemView alloc] initWithFrame:NSMakeRect(0, 0, 40, 30)];
        imageItemView.image = customImg;
        imageItemView.imageAlignment = NSImageAlignLeft;
        check("scrubber_image_item_view",
              [imageItemView isKindOfClass:[NSScrubberImageItemView class]] &&
                  [imageItemView isKindOfClass:[NSScrubberItemView class]] &&
                  imageItemView.imageView != nil &&
                  [imageItemView.imageView isKindOfClass:[NSImageView class]] &&
                  imageItemView.image != nil && imageItemView.imageAlignment == NSImageAlignLeft);

        /* 8. NSScrubberLayoutAttributes & NSScrubberFlowLayout */
        NSScrubberLayoutAttributes *attrs =
            [NSScrubberLayoutAttributes layoutAttributesForItemAtIndex:4];
        attrs.frame = NSMakeRect(10.0, 0.0, 50.0, 30.0);
        NSScrubberLayoutAttributes *attrsCopy = [attrs copy];
        check("scrubber_layout_attributes",
              attrs != nil && attrs.itemIndex == 4 && attrs.alpha == 1.0 &&
                  NSEqualRects(attrs.frame, NSMakeRect(10.0, 0.0, 50.0, 30.0)) &&
                  attrsCopy != nil && attrsCopy.itemIndex == 4 &&
                  NSEqualRects(attrsCopy.frame, attrs.frame));

        NSScrubberFlowLayout *flowLayout = [[NSScrubberFlowLayout alloc] init];
        check("scrubber_flow_layout_defaults",
              [flowLayout isKindOfClass:[NSScrubberFlowLayout class]] &&
                  [flowLayout isKindOfClass:[NSScrubberLayout class]] &&
                  flowLayout.itemSpacing == 0.0 &&
                  NSEqualSizes(flowLayout.itemSize, NSMakeSize(50.0, 30.0)) &&
                  flowLayout.shouldInvalidateLayoutForSelectionChange == NO &&
                  flowLayout.shouldInvalidateLayoutForHighlightChange == NO &&
                  flowLayout.automaticallyMirrorsInRightToLeftLayout == YES &&
                  [NSScrubberLayout layoutAttributesClass] == [NSScrubberLayoutAttributes class]);
        flowLayout.itemSpacing = 8.0;
        flowLayout.itemSize = NSMakeSize(72.0, 30.0);
        check("scrubber_flow_layout_mutators",
              flowLayout.itemSpacing == 8.0 &&
                  NSEqualSizes(flowLayout.itemSize, NSMakeSize(72.0, 30.0)));

        /* 9. NSScrubber control: defaults, class registration, item creation, selection */
        NSScrubber *scrubber = [[NSScrubber alloc] initWithFrame:NSMakeRect(0.0, 0.0, 320.0, 30.0)];
        check("scrubber_hierarchy_and_defaults",
              [scrubber isKindOfClass:[NSScrubber class]] &&
                  [scrubber isKindOfClass:[NSView class]] && scrubber.numberOfItems == 0 &&
                  scrubber.selectedIndex == -1 && scrubber.highlightedIndex == -1 &&
                  scrubber.mode == NSScrubberModeFixed &&
                  scrubber.itemAlignment == NSScrubberAlignmentNone &&
                  scrubber.isContinuous == NO && scrubber.floatsSelectionViews == NO &&
                  scrubber.showsArrowButtons == NO &&
                  scrubber.showsAdditionalContentIndicators == NO &&
                  [scrubber.scrubberLayout isKindOfClass:[NSScrubberFlowLayout class]]);

        scrubber.scrubberLayout = flowLayout;
        scrubber.mode = NSScrubberModeFree;
        scrubber.itemAlignment = NSScrubberAlignmentCenter;
        scrubber.continuous = YES;
        scrubber.floatsSelectionViews = YES;
        scrubber.showsArrowButtons = YES;
        scrubber.showsAdditionalContentIndicators = YES;
        scrubber.selectionBackgroundStyle = roundedStyle;
        scrubber.selectionOverlayStyle = outlineStyle;
        scrubber.backgroundColor = [NSColor blackColor];
        check("scrubber_properties",
              scrubber.scrubberLayout == flowLayout && flowLayout.scrubber == scrubber &&
                  scrubber.mode == NSScrubberModeFree &&
                  scrubber.itemAlignment == NSScrubberAlignmentCenter &&
                  scrubber.isContinuous == YES && scrubber.floatsSelectionViews == YES &&
                  scrubber.showsArrowButtons == YES &&
                  scrubber.showsAdditionalContentIndicators == YES &&
                  scrubber.selectionBackgroundStyle == roundedStyle &&
                  scrubber.selectionOverlayStyle == outlineStyle &&
                  scrubber.backgroundColor != nil);

        /* Class registration + makeItemWithIdentifier:owner: */
        check("scrubber_make_unregistered_nil", [scrubber makeItemWithIdentifier:@"missingId"
                                                                           owner:nil] == nil);
        [scrubber registerClass:[NSScrubberTextItemView class] forItemIdentifier:@"textItem"];
        NSScrubberItemView *made1 = [scrubber makeItemWithIdentifier:@"textItem" owner:nil];
        check("scrubber_make_registered",
              made1 != nil && [made1 isKindOfClass:[NSScrubberTextItemView class]]);

        /* Data source, reloadData, selection state */
        scrubber.continuous = NO;
        TestScrubberDataSource *ds = [[TestScrubberDataSource alloc] init];
        ds.titles = @[ @"One", @"Two", @"Three" ];
        scrubber.dataSource = ds;
        scrubber.delegate = ds;
        [scrubber reloadData];
        check("scrubber_reload_count_and_selection",
              scrubber.numberOfItems == 3 && scrubber.selectedIndex == -1);

        scrubber.selectedIndex = 1;
        check("scrubber_select_index", scrubber.selectedIndex == 1);

        [scrubber reloadData];
        check("scrubber_reload_clears_selection",
              scrubber.numberOfItems == 3 && scrubber.selectedIndex == -1);

        [scrubber registerClass:nil forItemIdentifier:@"textItem"];
        check("scrubber_unregister_class", [scrubber makeItemWithIdentifier:@"textItem"
                                                                      owner:nil] == nil);

        /* 10. NSResponder setTouchBar:nil, keyed unarchiving without NSTouchBar, and
         * NSPopoverTouchBarItem dismissPopover: with nil popoverTouchBar (APP-VLC-11). */
        NSResponder *nilTbResp = [[NSResponder alloc] init];
        [nilTbResp setTouchBar:nil];
        check("responder_set_touchbar_nil", nilTbResp.touchBar == nil);
        NSTouchBar *assignedTb = [[NSTouchBar alloc] init];
        nilTbResp.touchBar = assignedTb;
        int hadAssigned = (nilTbResp.touchBar == assignedTb);
        nilTbResp.touchBar = nil;
        check("responder_clear_touchbar_nil", hadAssigned && nilTbResp.touchBar == nil);

        TestLazyTouchBarResponder *lazySrc = [[TestLazyTouchBarResponder alloc] init];
        NSMutableData *archivedResp = [NSMutableData data];
        NSKeyedArchiver *respArch =
            [[NSKeyedArchiver alloc] initForWritingWithMutableData:archivedResp];
        [lazySrc encodeWithCoder:respArch];
        [respArch finishEncoding];
        NSKeyedUnarchiver *respUnarch =
            [[NSKeyedUnarchiver alloc] initForReadingWithData:archivedResp];
        TestLazyTouchBarResponder *lazyDec =
            [[TestLazyTouchBarResponder alloc] initWithCoder:respUnarch];
        [respUnarch finishDecoding];
        int decodedNoCalls = (lazyDec != nil && lazyDec.makeTouchBarCalls == 0);
        NSTouchBar *lazyMade = lazyDec.touchBar;
        check("responder_initwithcoder_nil_touchbar",
              decodedNoCalls && lazyMade != nil && lazyDec.makeTouchBarCalls == 1);

        NSPopoverTouchBarItem *emptyPop =
            [[NSPopoverTouchBarItem alloc] initWithIdentifier:@"com.eden.emptyPopover"];
        [emptyPop dismissPopover:nil];
        check("popover_dismiss_without_show", emptyPop != nil);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-SHARED-TOUCHBAR-SCRUBBER-PROBE-DONE\n");
        return g_fails ? 1 : 0;
    }
}
