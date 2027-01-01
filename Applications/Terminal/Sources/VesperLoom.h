/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>
#import "VesperConduit.h"

NS_ASSUME_NONNULL_BEGIN

@interface VesperLoom : NSView <NSTextInputClient>

@property (nonatomic, strong, readonly) VesperConduit *conduit;

- (instancetype)initWithFrame:(NSRect)lattice conduit:(VesperConduit *)conduit;
- (instancetype)initWithCoder:(NSCoder *)archivedCoder NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

+ (NSSize)defaultCanvasSizeForStacks:(int)stacks ridges:(int)ridges;
- (NSSize)beadDimensions;
- (NSSize)canvasSizeForStacks:(int)stacks ridges:(int)ridges;
- (NSColor *)defaultPaperColor;

- (void)noteLedgerChanged;
- (void)discardSelection;

- (IBAction)swellTypeSize:(id _Nullable)originator;
- (IBAction)shrinkTypeSize:(id _Nullable)originator;
- (IBAction)restoreTypeSize:(id _Nullable)originator;
- (IBAction)drainLedger:(id _Nullable)originator;

@end

NS_ASSUME_NONNULL_END
