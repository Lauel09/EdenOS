/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Host-first checks for scoreboard-used missing AppKit selectors. */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#import <objc/runtime.h>
#import <objc/message.h>

@interface NSToolbarItem (ScoreProbe)
- (NSInteger)style;
- (void)setStyle:(NSInteger)style;
- (BOOL)isHidden;
- (void)setHidden:(BOOL)hidden;
- (BOOL)isVisible;
- (BOOL)isCollapsed;
- (NSColor *)bezelColor;
- (void)setBezelColor:(NSColor *)color;
- (NSColor *)tintColor;
- (void)setTintColor:(NSColor *)color;
- (BOOL)validateMenuItem:(NSMenuItem *)menuItem;
@end
@interface NSSound (ScoreProbe)
- (NSURL *)url;
- (NSArray *)writableTypesForPasteboard:(NSPasteboard *)pasteboard;
- (id)pasteboardPropertyListForType:(NSString *)type;
- (id)initWithPasteboardPropertyList:(id)propertyList ofType:(NSString *)type;
- (void)writeToPasteboard:(NSPasteboard *)pasteboard;
@end
@interface NSBezierPath (ScoreProbe)
+ (void)setLineWidth:(CGFloat)width;
+ (void)setMiterLimit:(CGFloat)limit;
+ (void)setFlatness:(CGFloat)flatness;
+ (void)setWindingRule:(NSWindingRule)rule;
+ (void)setLineCapStyle:(NSLineCapStyle)style;
+ (void)setLineJoinStyle:(NSLineJoinStyle)style;
+ (CGFloat)lineWidth;
+ (CGFloat)miterLimit;
+ (CGFloat)flatness;
+ (NSWindingRule)windingRule;
+ (NSLineCapStyle)lineCapStyle;
+ (NSLineJoinStyle)lineJoinStyle;
@end
@interface NSAnimationContext (ScoreProbe)
+ (void)activate;
+ (void)flush;
- (BOOL)isActive;
@end
@interface NSTrackingArea (ScoreProbe)
- (NSCursor *)cursor;
- (void)mouseMoved:(NSEvent *)event;
- (void *)_userInfo;
@end
@interface NSCollectionLayoutAnchor (ScoreProbe)
- (NSPoint)anchorPoint;
- (void)setAnchorPoint:(NSPoint)point;
- (void)setOffset:(NSPoint)offset;
@end
@interface NSCollectionLayoutItem (ScoreProbe)
- (NSString *)name;
- (void)setName:(NSString *)name;
- (NSUUID *)identifier;
- (void)setIdentifier:(NSUUID *)identifier;
- (NSCollectionLayoutSize *)size;
- (void)setSize:(NSCollectionLayoutSize *)size;
@end
@interface NSCollectionLayoutGroup (ScoreProbe)
- (NSInteger)count;
- (void)setCount:(NSInteger)count;
- (void)setSubitems:(NSArray *)subitems;
@end
@interface NSCollectionLayoutSection (ScoreProbe)
- (NSSize)contentSize;
- (void)setContentSize:(NSSize)size;
- (void)setGroup:(NSCollectionLayoutGroup *)group;
- (NSCollectionLayoutGroup *)group;
@end
@interface NSCollectionLayoutDecorationItem (ScoreProbe)
- (NSCollectionLayoutItem *)item;
- (NSCollectionLayoutDecorationItem *)decorationItem;
@end
@interface NSCollectionViewLayoutAttributes (ScoreProbe)
- (CGAffineTransform)transform;
- (void)setTransform:(CGAffineTransform)transform;
@end
@interface NSCursor (ScoreProbe)
+ (NSCursor *)zoomInCursor;
+ (NSCursor *)zoomOutCursor;
- (NSInteger)_coreCursorType;
@end
@interface NSColorSpace (ScoreProbe)
- (NSString *)colorSpaceName;
@end
@interface NSColorList (ScoreProbe)
- (BOOL)writeToURL:(NSURL *)url error:(NSError **)error;
@end
@interface NSDraggingImageComponent (ScoreProbe)
- (NSImage *)image;
@end
@interface NSAccessibilityElement (ScoreProbe)
- (id)accessibilityDocument;
- (void)setAccessibilityDocument:(id)document;
- (BOOL)isAccessibilitySelectorAllowed:(SEL)selector;
- (BOOL)accessibilityPerformPress;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static NSData *ScoreAiffData(void) {
    static const unsigned char aiff[] = {
        0x46, 0x4f, 0x52, 0x4d, 0x00, 0x00, 0x00, 0x36, 0x41, 0x49, 0x46, 0x46, 0x43,
        0x4f, 0x4d, 0x4d, 0x00, 0x00, 0x00, 0x12, 0x00, 0x01, 0x00, 0x00, 0x00, 0x08,
        0x00, 0x08, 0x40, 0x0b, 0xfa, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53,
        0x53, 0x4e, 0x44, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    return [NSData dataWithBytes:aiff length:sizeof(aiff)];
}

static NSToolbarItem *ScoreToolbarItem(NSString *identifier, NSToolbar **outToolbar,
                                       NSWindow **outWindow) {
    NSToolbar *toolbar = [[NSToolbar alloc]
        initWithIdentifier:[NSString stringWithFormat:@"org.edenos.score.%@", identifier]];
    NSWindow *window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 640, 300)
                                    styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    [window setToolbar:toolbar];
    [toolbar insertItemWithItemIdentifier:identifier atIndex:0];
    if (outToolbar != nil)
        *outToolbar = toolbar;
    if (outWindow != nil)
        *outWindow = window;
    return [[toolbar items] firstObject];
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        NSAnimationContext *animation = [NSAnimationContext currentContext];
        check(animation.isActive == NO, "animation_initial_inactive");
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:@"score"];
        check(item.style == 0 && !item.isHidden && !item.isVisible && !item.isCollapsed &&
                  item.bezelColor == nil && item.tintColor == nil && item.badge == nil,
              "toolbar_defaults");
        item.style = 1;
        check(item.style == 1, "toolbar_style_plain");
        item.style = 3;
        check(item.style == 3, "toolbar_style_custom_raw");
        item.hidden = YES;
        check(item.isHidden && !item.isVisible && !item.isCollapsed, "toolbar_hidden_yes");
        item.hidden = NO;
        check(!item.isHidden && !item.isVisible && !item.isCollapsed, "toolbar_hidden_no");
        NSColor *red = [NSColor redColor];
        item.tintColor = red;
        check(item.tintColor == red, "toolbar_tint_identity");
        item.tintColor = nil;
        check(item.tintColor == nil, "toolbar_tint_clear");
        NSMenuItem *menuItem = [[NSMenuItem alloc] initWithTitle:@"Item"
                                                          action:@selector(touch:)
                                                   keyEquivalent:@""];
        check([item validateMenuItem:menuItem] == NO, "toolbar_validate_menu_item_no");
        item.hidden = YES;
        item.style = 2;
        item.tintColor = red;
        NSToolbarItem *copy = [item copy];
        check(copy.style == 0 && !copy.isHidden && copy.tintColor == nil,
              "toolbar_copy_resets_scoreboard_state");
        check([item respondsToSelector:@selector(observeValueForKeyPath:ofObject:change:context:)],
              "toolbar_observe_selector_present");

        NSToolbar *printToolbar = nil;
        NSWindow *printWindow = nil;
        NSToolbarItem *printItem =
            ScoreToolbarItem(NSToolbarPrintItemIdentifier, &printToolbar, &printWindow);
        check(printItem != nil, "toolbar_standard_print_present");
        printItem.bezelColor = red;
        check(printItem.bezelColor != nil && [printItem.bezelColor isEqual:red],
              "toolbar_standard_bezel_color");
        printItem.bezelColor = nil;
        check(printItem.bezelColor == nil, "toolbar_standard_bezel_clear");
        printItem.tintColor = red;
        check(printItem.tintColor == red, "toolbar_standard_tint_identity");
        [printWindow setToolbar:nil];
        [printWindow setReleasedWhenClosed:NO];
        [printWindow close];

        NSSound *sound = [[NSSound alloc] initWithData:ScoreAiffData()];
        check(sound != nil && sound.delegate == nil && sound.url == nil,
              "sound_defaults_delegate_url");
        id delegateTarget = [[NSObject alloc] init];
        sound.delegate = delegateTarget;
        check(sound.delegate == delegateTarget, "sound_delegate_set");
        __weak id weakDelegate = nil;
        @autoreleasepool {
            id scoped = [[NSObject alloc] init];
            weakDelegate = scoped;
            sound.delegate = scoped;
            check(sound.delegate == scoped, "sound_delegate_in_scope");
        }
        check(sound.delegate == nil && weakDelegate == nil, "sound_delegate_weak_zeroed");
        NSString *soundPath = @"/tmp/eden_score_sound.aiff";
        [ScoreAiffData() writeToFile:soundPath atomically:YES];
        NSURL *soundURL = [NSURL fileURLWithPath:soundPath];
        NSSound *fileSound = [[NSSound alloc] initWithContentsOfURL:soundURL byReference:YES];
        check(fileSound != nil && [fileSound.url.path isEqualToString:soundPath],
              "sound_url_from_url_init");
        NSSound *pathSound = [[NSSound alloc] initWithContentsOfFile:soundPath byReference:NO];
        check(pathSound != nil && [pathSound.url.path isEqualToString:soundPath],
              "sound_url_from_file_init");
        [[NSFileManager defaultManager] removeItemAtPath:soundPath error:NULL];

        check([NSSoundPboardType isEqualToString:@"NSSoundPboardType"], "sound_pboard_type_value");
        NSPasteboard *pasteboard = [NSPasteboard pasteboardWithUniqueName];
        NSArray *writable = [sound writableTypesForPasteboard:pasteboard];
        check(writable.count == 1 &&
                  [writable.firstObject isEqualToString:@"com.apple.cocoa.pasteboard.sound"],
              "sound_writable_types");
        NSDictionary *soundPlist =
            [sound pasteboardPropertyListForType:@"com.apple.cocoa.pasteboard.sound"];
        check([soundPlist isKindOfClass:[NSDictionary class]] &&
                  [soundPlist objectForKey:@"NSData"] != nil,
              "sound_pasteboard_property_list");
        check([sound pasteboardPropertyListForType:NSSoundPboardType] == nil,
              "sound_legacy_property_list_nil");
        NSSound *fromPlist =
            [[NSSound alloc] initWithPasteboardPropertyList:soundPlist
                                                     ofType:@"com.apple.cocoa.pasteboard.sound"];
        check(fromPlist != nil && fromPlist.duration > 0.0005 && fromPlist.url == nil,
              "sound_pasteboard_property_list_roundtrip");
        NSSound *fromData =
            [[NSSound alloc] initWithPasteboardPropertyList:ScoreAiffData()
                                                     ofType:@"com.apple.cocoa.pasteboard.sound"];
        check(fromData == nil, "sound_pasteboard_data_rejected");
        check([NSSound canInitWithPasteboard:pasteboard] == NO,
              "sound_pasteboard_empty_cannot_init");
        [sound writeToPasteboard:pasteboard];
        check([NSSound canInitWithPasteboard:pasteboard], "sound_pasteboard_can_init");
        NSSound *fromPasteboard = [[NSSound alloc] initWithPasteboard:pasteboard];
        check(fromPasteboard != nil && fromPasteboard.duration > 0.0005,
              "sound_pasteboard_roundtrip");

        CGFloat savedWidth = [NSBezierPath lineWidth];
        CGFloat savedMiter = [NSBezierPath miterLimit];
        CGFloat savedFlatness = [NSBezierPath flatness];
        NSWindingRule savedWinding = [NSBezierPath windingRule];
        NSLineCapStyle savedCap = [NSBezierPath lineCapStyle];
        NSLineJoinStyle savedJoin = [NSBezierPath lineJoinStyle];
        NSBezierPath *existing = [NSBezierPath bezierPath];
        [existing setLineWidth:2.0];
        [NSBezierPath setLineWidth:9.0];
        [NSBezierPath setMiterLimit:3.5];
        [NSBezierPath setFlatness:0.25];
        [NSBezierPath setLineCapStyle:NSSquareLineCapStyle];
        [NSBezierPath setLineJoinStyle:NSRoundLineJoinStyle];
        [NSBezierPath setWindingRule:NSEvenOddWindingRule];
        NSBezierPath *fresh = [NSBezierPath bezierPath];
        check([NSBezierPath lineWidth] == 9.0 && fresh.lineWidth == 9.0 &&
                  existing.lineWidth == 2.0,
              "bezier_default_line_width_aliases");
        check([NSBezierPath miterLimit] == 3.5 && fresh.miterLimit == 3.5 &&
                  [NSBezierPath flatness] == 0.25 && fresh.flatness == 0.25,
              "bezier_default_miter_flatness_aliases");
        check([NSBezierPath lineCapStyle] == NSSquareLineCapStyle &&
                  fresh.lineCapStyle == NSSquareLineCapStyle &&
                  [NSBezierPath lineJoinStyle] == NSRoundLineJoinStyle &&
                  fresh.lineJoinStyle == NSRoundLineJoinStyle &&
                  [NSBezierPath windingRule] == NSEvenOddWindingRule &&
                  fresh.windingRule == NSEvenOddWindingRule,
              "bezier_default_style_aliases");
        [NSBezierPath setLineWidth:savedWidth];
        [NSBezierPath setMiterLimit:savedMiter];
        [NSBezierPath setFlatness:savedFlatness];
        [NSBezierPath setLineCapStyle:savedCap];
        [NSBezierPath setLineJoinStyle:savedJoin];
        [NSBezierPath setWindingRule:savedWinding];

        NSBezierPath *archivedPath = [NSBezierPath bezierPath];
        [archivedPath moveToPoint:NSMakePoint(1, 2)];
        [archivedPath lineToPoint:NSMakePoint(3, 4)];
        [archivedPath curveToPoint:NSMakePoint(9, 10)
                     controlPoint1:NSMakePoint(5, 6)
                     controlPoint2:NSMakePoint(7, 8)];
        [archivedPath setLineWidth:5.5];
        [archivedPath setMiterLimit:7.5];
        [archivedPath setFlatness:0.5];
        [archivedPath setLineCapStyle:NSRoundLineCapStyle];
        [archivedPath setLineJoinStyle:NSBevelLineJoinStyle];
        [archivedPath setWindingRule:NSEvenOddWindingRule];
        NSData *pathArchive = [NSKeyedArchiver archivedDataWithRootObject:archivedPath];
        NSBezierPath *decodedPath = [NSKeyedUnarchiver unarchiveObjectWithData:pathArchive];
        check(decodedPath != nil && decodedPath.elementCount == 3, "bezier_archive_element_count");
        check(decodedPath.lineWidth == 5.5 && decodedPath.miterLimit == 7.5 &&
                  decodedPath.flatness == 0.5,
              "bezier_archive_scalar_properties");
        check(decodedPath.lineCapStyle == NSRoundLineCapStyle &&
                  decodedPath.lineJoinStyle == NSBevelLineJoinStyle &&
                  decodedPath.windingRule == NSEvenOddWindingRule,
              "bezier_archive_style_properties");
        NSPoint curvePoints[3] = {{0, 0}, {0, 0}, {0, 0}};
        check([decodedPath elementAtIndex:2
                         associatedPoints:curvePoints] == NSCurveToBezierPathElement &&
                  curvePoints[0].x == 5.0 && curvePoints[1].y == 8.0 && curvePoints[2].x == 9.0 &&
                  curvePoints[2].y == 10.0,
              "bezier_archive_curve_points");

        [NSAnimationContext flush];
        check(animation.isActive == NO, "animation_flush");
        [NSAnimationContext activate];
        check(animation.isActive == YES, "animation_activate");
        [NSAnimationContext flush];
        check(animation.isActive == NO, "animation_flush_second");
        [NSAnimationContext beginGrouping];
        check(animation.isActive == YES, "animation_group_is_active");
        [NSAnimationContext flush];
        check(animation.isActive == YES, "animation_flush_inside_group_keeps_group_active");
        [NSAnimationContext endGrouping];
        check(animation.isActive == NO, "animation_end_group_restores_inactive");
        __block int runSawActive = 0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
                runSawActive = context.isActive;
            }
            completionHandler:nil];
        check(runSawActive == 1 && animation.isActive == YES, "animation_run_group_activates");
        [NSAnimationContext flush];
        check(animation.isActive == NO, "animation_flush_after_run");

        NSTrackingArea *area =
            [[NSTrackingArea alloc] initWithRect:NSMakeRect(0, 0, 10, 10)
                                         options:(NSTrackingMouseMoved | NSTrackingActiveAlways)
                                           owner:nil
                                        userInfo:@{@"k" : @"v"}];
        check(area.cursor == nil, "tracking_area_cursor_default_nil");
        [area mouseMoved:nil];
        check(area._userInfo != NULL, "tracking_area_private_user_info");

        NSCollectionLayoutSize *layoutSize = [NSCollectionLayoutSize
            sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:0.5]
                   heightDimension:[NSCollectionLayoutDimension fractionalHeightDimension:0.25]];
        NSCollectionLayoutItem *layoutItem = [NSCollectionLayoutItem itemWithLayoutSize:layoutSize];
        NSCollectionLayoutItem *secondItem = [NSCollectionLayoutItem itemWithLayoutSize:layoutSize];
        check([layoutItem.identifier isKindOfClass:[NSUUID class]] &&
                  layoutItem.identifier != nil &&
                  ![layoutItem.identifier isEqual:secondItem.identifier],
              "layout_item_identifier_uuid_unique");
        check(layoutItem.name == nil, "layout_item_name_default_nil");
        NSString *itemName = @"cell.name";
        layoutItem.name = itemName;
        layoutItem.identifier = secondItem.identifier;
        check(layoutItem.name == itemName && layoutItem.identifier == secondItem.identifier,
              "layout_item_name_identifier_identity");
        NSCollectionLayoutSize *replacementSize = [NSCollectionLayoutSize
            sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1.0]
                   heightDimension:[NSCollectionLayoutDimension fractionalHeightDimension:1.0]];
        layoutItem.size = replacementSize;
        check([layoutItem.size isEqual:replacementSize] && layoutItem.size != replacementSize &&
                  [layoutItem.layoutSize isEqual:replacementSize],
              "layout_item_size_getter_setter");
        NSCollectionLayoutGroup *group =
            [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:layoutSize
                                                          subitems:@[ layoutItem ]];
        check(group.count == 0, "layout_group_count_default");
        group.count = 5;
        check(group.count == 5, "layout_group_count_set");
        group.count = -2;
        check(group.count == -2, "layout_group_count_negative");
        NSArray *newSubitems = [NSArray arrayWithObject:secondItem];
        group.subitems = newSubitems;
        check(group.subitems == newSubitems, "layout_group_set_subitems_identity");
        NSCollectionLayoutSection *section = [NSCollectionLayoutSection sectionWithGroup:group];
        check(section.contentSize.width == 0 && section.contentSize.height == 0,
              "layout_section_content_size_default");
        section.contentSize = NSMakeSize(10, 20);
        check(section.contentSize.width == 10 && section.contentSize.height == 20,
              "layout_section_content_size_set");
        NSCollectionLayoutGroup *otherGroup =
            [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:layoutSize
                                                          subitems:@[ secondItem ]];
        section.group = otherGroup;
        check(section.group != otherGroup && [section.group isEqual:otherGroup],
              "layout_section_set_group_copies_value");
        NSCollectionLayoutAnchor *anchor =
            [NSCollectionLayoutAnchor layoutAnchorWithEdges:NSDirectionalRectEdgeTop];
        check(anchor.anchorPoint.x == 0.5 && anchor.anchorPoint.y == 0.0,
              "layout_anchor_point_default_from_edges");
        anchor.anchorPoint = NSMakePoint(0.25, 0.75);
        anchor.offset = NSMakePoint(4, 5);
        check(anchor.anchorPoint.x == 0.25 && anchor.anchorPoint.y == 0.75 &&
                  anchor.offset.x == 4 && anchor.offset.y == 5,
              "layout_anchor_point_offset_settable");
        NSCollectionLayoutDecorationItem *decoration =
            [NSCollectionLayoutDecorationItem backgroundDecorationItemWithElementKind:@"bg"];
        check(decoration.item == decoration && decoration.decorationItem == decoration,
              "layout_decoration_item_returns_self");
        NSCollectionViewLayoutAttributes *layoutAttributes = [NSCollectionViewLayoutAttributes
            layoutAttributesForItemWithIndexPath:[NSIndexPath indexPathForItem:0 inSection:0]];
        CGAffineTransform identity = layoutAttributes.transform;
        check(identity.a == 1.0 && identity.d == 1.0 && identity.tx == 0.0,
              "layout_attributes_transform_default_identity");
        CGAffineTransform translation = CGAffineTransformMakeTranslation(3, 4);
        layoutAttributes.transform = translation;
        CGAffineTransform readTransform = layoutAttributes.transform;
        check(readTransform.tx == 3.0 && readTransform.ty == 4.0,
              "layout_attributes_transform_roundtrip");
        NSCollectionViewLayoutAttributes *attributeCopy = [layoutAttributes copy];
        CGAffineTransform copiedTransform = attributeCopy.transform;
        check(copiedTransform.tx == 3.0 && copiedTransform.ty == 4.0,
              "layout_attributes_transform_copy");

        check([NSCursor zoomInCursor] != nil && [NSCursor zoomOutCursor] != nil &&
                  [NSCursor zoomInCursor]._coreCursorType == 42 &&
                  [NSCursor zoomOutCursor]._coreCursorType == 43,
              "cursor_zoom_and_core_types");
        check([NSCursor arrowCursor]._coreCursorType == 0 &&
                  [NSCursor pointingHandCursor]._coreCursorType == 13,
              "cursor_core_types_arrow_hand");
        check([[NSColorSpace sRGBColorSpace] colorSpaceName] == nil &&
                  [[[NSColorSpace genericRGBColorSpace] colorSpaceName]
                      isEqualToString:@"NSCalibratedRGBColorSpace"] &&
                  [[[NSColorSpace deviceRGBColorSpace] colorSpaceName]
                      isEqualToString:@"NSDeviceRGBColorSpace"] &&
                  [[[NSColorSpace deviceGrayColorSpace] colorSpaceName]
                      isEqualToString:@"NSDeviceWhiteColorSpace"] &&
                  [[[NSColorSpace genericGrayColorSpace] colorSpaceName]
                      isEqualToString:@"NSCalibratedWhiteColorSpace"] &&
                  [[[NSColorSpace deviceCMYKColorSpace] colorSpaceName]
                      isEqualToString:@"NSDeviceCMYKColorSpace"] &&
                  [[NSColorSpace genericCMYKColorSpace] colorSpaceName] == nil,
              "colorspace_names");
        NSString *listPath = @"/tmp/eden_score_colors.clr";
        [[NSFileManager defaultManager] removeItemAtPath:listPath error:NULL];
        NSColorList *colorList = [[NSColorList alloc] initWithName:@"EdenScore"];
        NSError *listError = nil;
        BOOL wroteList = [colorList writeToURL:[NSURL fileURLWithPath:listPath] error:&listError];
        check(wroteList && listError == nil &&
                  [[NSFileManager defaultManager] fileExistsAtPath:listPath],
              "colorlist_write_to_url");
        [[NSFileManager defaultManager] removeItemAtPath:listPath error:NULL];
        NSDraggingImageComponent *component =
            [[NSDraggingImageComponent alloc] initWithKey:NSDraggingImageComponentIconKey];
        check(component.image == nil, "dragging_component_image_default_nil");
        NSImage *dragImage = [[NSImage alloc] initWithSize:NSMakeSize(3, 4)];
        component.contents = dragImage;
        check(component.image == dragImage, "dragging_component_image_contents");

        NSAccessibilityElement *element = [[NSAccessibilityElement alloc] init];
        check(element.accessibilityTitle == nil && element.accessibilityHelp == nil &&
                  element.accessibilityRoleDescription == nil &&
                  element.accessibilityDocument == nil,
              "accessibility_element_extra_defaults_nil");
        element.accessibilityTitle = @"Title";
        element.accessibilityHelp = @"Help";
        element.accessibilityRoleDescription = @"Role";
        id document = [[NSObject alloc] init];
        element.accessibilityDocument = document;
        check([element.accessibilityTitle isEqualToString:@"Title"] &&
                  [element.accessibilityHelp isEqualToString:@"Help"] &&
                  [element.accessibilityRoleDescription isEqualToString:@"Role"] &&
                  element.accessibilityDocument == document,
              "accessibility_element_extra_roundtrip");
        check([element isAccessibilitySelectorAllowed:@selector(accessibilityHelp)] &&
                  [element isAccessibilitySelectorAllowed:@selector(description)],
              "accessibility_selector_allowed");
        BOOL pressRaised = NO;
        @try {
            (void)[element accessibilityPerformPress];
        } @catch (NSException *exception) {
            pressRaised = YES;
        }
        check(pressRaised, "accessibility_perform_press_base_raises");
    }
    printf("SUMMARY appkit_scoreboard_missing_methods_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
