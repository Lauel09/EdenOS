/* SPDX-License-Identifier: MPL-2.0 */
/* Per-class oracle test for NSCollectionLayoutDecorationItem state and copying. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSCollectionLayoutDecorationItem *decoration =
            [NSCollectionLayoutDecorationItem backgroundDecorationItemWithElementKind:@"bg"];
        check([decoration isKindOfClass:[NSCollectionLayoutItem class]],
              "decoration_is_layout_item");
        check([decoration.elementKind isEqualToString:@"bg"], "element_kind_stored");
        check(decoration.zIndex == 0, "zindex_default_zero");

        decoration.zIndex = -1;
        check(decoration.zIndex == -1, "zindex_set");
        decoration.contentInsets = NSDirectionalEdgeInsetsMake(2, 2, 2, 2);
        check(decoration.contentInsets.top == 2, "inherited_content_insets");

        NSCollectionLayoutDecorationItem *copy = [decoration copy];
        check([copy.elementKind isEqualToString:@"bg"] && copy.zIndex == -1 &&
                  copy.contentInsets.top == 2,
              "copy_preserves_state");
    }
    printf("SUMMARY appkit_nscollectionlayoutdecorationitem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
