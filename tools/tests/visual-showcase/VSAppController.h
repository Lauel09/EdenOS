// SPDX-License-Identifier: MPL-2.0
// VSAppController.h -- Main window & gallery controller for VisualShowcase.app (P7-VF5)

#import <Cocoa/Cocoa.h>

typedef NS_ENUM(NSInteger, VSSectionIndex) {
    VSSectionOverview   = 0,
    VSSectionTypography = 1,
    VSSectionMaterials  = 2,
    VSSectionControls   = 3,
    VSSectionSymbols    = 4,
};

@interface VSAppController : NSObject <NSApplicationDelegate, NSWindowDelegate>

@property (nonatomic, assign) BOOL initialDarkMode;
@property (nonatomic, assign) BOOL switchLive;
@property (nonatomic, assign) BOOL headless;
@property (nonatomic, assign) NSTimeInterval dwellSeconds;
@property (nonatomic, assign) VSSectionIndex initialSection;

- (void)applyDarkMode:(BOOL)dark broadcast:(BOOL)broadcast;
- (void)selectSection:(VSSectionIndex)section;
- (BOOL)runGlyphAndSymbolSelfCheck;

@end
