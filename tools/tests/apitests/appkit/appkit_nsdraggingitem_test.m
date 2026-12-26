/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSDraggingItem frames and components. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

#ifndef EDEN_DRAGGING_ITEM_EXTENDED_API
@interface NSDraggingItem (HostExtended)
- (id)localObject;
- (void)setLocalObject:(id)object;
- (void)setImageComponents:(NSArray *)components;
@end
#endif

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        id writer = [NSObject new];
        NSDraggingItem *item = [[NSDraggingItem alloc] initWithPasteboardWriter:writer];
        check(item != nil, "init_non_nil");
        check(item.item == writer, "item_identity");
        check(NSEqualRects(item.draggingFrame, NSZeroRect), "default_frame_zero");
        check(item.imageComponents.count == 0, "default_components_empty");
        check(item.localObject == nil, "default_local_object_nil");

        id local = [NSObject new];
        item.localObject = local;
        check(item.localObject == local, "local_object_identity");

        NSDraggingItem *nilWriter = [[NSDraggingItem alloc] initWithPasteboardWriter:nil];
        check(nilWriter != nil && nilWriter.item == nil, "nil_writer_allowed");

        id image = [NSObject new];
        [item setDraggingFrame:NSMakeRect(5, 5, 48, 48) contents:image];
        check(NSEqualRects(item.draggingFrame, NSMakeRect(5, 5, 48, 48)),
              "set_frame_contents_updates_frame");
        check(item.imageComponents.count == 1, "set_frame_contents_one_component");
        NSDraggingImageComponent *component = item.imageComponents[0];
        check([component.key isEqualToString:NSDraggingImageComponentIconKey],
              "set_frame_contents_icon_key");
        check(component.contents == image, "set_frame_contents_contents_identity");
        check(NSEqualRects(component.frame, NSMakeRect(0, 0, 48, 48)),
              "set_frame_contents_component_frame");

        NSDraggingItem *provided = [[NSDraggingItem alloc] initWithPasteboardWriter:writer];
        __block int calls = 0;
        provided.imageComponentsProvider = ^NSArray * {
            calls++;
            NSDraggingImageComponent *label = [NSDraggingImageComponent
                draggingImageComponentWithKey:NSDraggingImageComponentLabelKey];
            return @[ label ];
        };
        check(calls == 0, "provider_not_called_before_getter");
        NSArray *first = provided.imageComponents;
        check(first.count == 1 && calls == 1, "provider_called_on_getter");
        check([first[0] isKindOfClass:[NSDraggingImageComponent class]] &&
                  [[first[0] key] isEqualToString:NSDraggingImageComponentLabelKey],
              "provider_component_key");
        NSArray *second = provided.imageComponents;
        check(second == first && calls == 1, "provider_result_cached");

        NSDraggingImageComponent *explicitComponent = [NSDraggingImageComponent
            draggingImageComponentWithKey:NSDraggingImageComponentIconKey];
        [provided setImageComponents:@[ explicitComponent ]];
        check(
            provided.imageComponents.count == 1 &&
                [[provided.imageComponents[0] key] isEqualToString:NSDraggingImageComponentIconKey],
            "explicit_components_override_provider");
        check(calls == 1, "explicit_components_skip_provider");

        [provided setImageComponents:nil];
        NSArray *reloaded = provided.imageComponents;
        check(calls == 2 && reloaded.count == 1 &&
                  [[reloaded[0] key] isEqualToString:NSDraggingImageComponentLabelKey],
              "nil_components_restore_provider");

        NSDraggingItem *nilProvider = [[NSDraggingItem alloc] initWithPasteboardWriter:writer];
        nilProvider.imageComponentsProvider = ^NSArray * {
            return nil;
        };
        check(nilProvider.imageComponents == nil, "provider_nil_result_returns_nil");

        NSDraggingItem *emptyProvider = [[NSDraggingItem alloc] initWithPasteboardWriter:writer];
        emptyProvider.imageComponentsProvider = ^NSArray * {
            return @[];
        };
        NSArray *empty = emptyProvider.imageComponents;
        check(empty != nil && empty.count == 0, "provider_empty_array_returned");

        NSDraggingItem *other = [[NSDraggingItem alloc] initWithPasteboardWriter:writer];
        check(![item isEqual:other], "different_instances_unequal");
    }
    check(appkit_type_encoding_matches([NSDraggingItem class], "NSDraggingItem"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsdraggingitem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
