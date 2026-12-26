// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nstextfield_nscontrol_missing_methods_test.m
// Host-first parity test for common missing NSTextField/NSControl methods.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, BOOL ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

int main(void) {
    @autoreleasepool {
        NSControl *control = [[NSControl alloc] initWithFrame:NSMakeRect(0, 0, 100, 24)];
        check("control_default_line_break_mode",
              [control lineBreakMode] == NSLineBreakByWordWrapping);
        [control setLineBreakMode:NSLineBreakByTruncatingTail];
        check("control_set_line_break_mode",
              [control lineBreakMode] == NSLineBreakByTruncatingTail);
        check("control_default_not_highlighted", ![control isHighlighted]);
        [control setHighlighted:YES];
        check("control_set_highlighted", [control isHighlighted]);
        [control setHighlighted:NO];
        check("control_clear_highlighted", ![control isHighlighted]);

        check("control_default_represented_object_nil", [control representedObject] == nil);
        NSObject *represented = [[NSObject alloc] init];
        [control setRepresentedObject:represented];
        check("control_set_represented_object", [control representedObject] == represented);
        [control setRepresentedObject:nil];
        check("control_clear_represented_object", [control representedObject] == nil);
        [represented release];

        check("control_default_not_single_line", ![control usesSingleLineMode]);
        [control setUsesSingleLineMode:YES];
        check("control_set_single_line", [control usesSingleLineMode]);
        [control setUsesSingleLineMode:NO];
        check("control_clear_single_line", ![control usesSingleLineMode]);
        [control release];

        NSTextField *label = [NSTextField labelWithString:@"Hello"];
        check("label_non_nil", label != nil);
        check("label_class", [label isKindOfClass:[NSTextField class]]);
        check("label_string", [[label stringValue] isEqualToString:@"Hello"]);
        check("label_not_editable", ![label isEditable]);
        check("label_not_selectable", ![label isSelectable]);
        check("label_not_bezeled", ![label isBezeled]);
        check("label_no_background", ![label drawsBackground]);
        check("label_nonzero_frame", [label frame].size.height > 0 && [label frame].size.width > 0);
        [label release];

        NSTextField *field = [NSTextField textFieldWithString:@"World"];
        check("textfield_non_nil", field != nil);
        check("textfield_class", [field isKindOfClass:[NSTextField class]]);
        check("textfield_string", [[field stringValue] isEqualToString:@"World"]);
        check("textfield_editable", [field isEditable]);
        check("textfield_selectable", [field isSelectable]);
        check("textfield_bezeled", [field isBezeled]);
        check("textfield_background", [field drawsBackground]);

        [field setBezelStyle:NSTextFieldRoundedBezel];
        check("textfield_set_bezel_style",
              [(NSTextFieldCell *)[field cell] bezelStyle] == NSTextFieldRoundedBezel);
        [field release];

        printf("CHECKS=%d\nFAILS=%d\nNSTEXTFIELD-NSCONTROL-MISSING-METHODS-DONE\n", g_checks,
               g_fails);
        fflush(stdout);
    }
    return g_fails ? 1 : 0;
}
