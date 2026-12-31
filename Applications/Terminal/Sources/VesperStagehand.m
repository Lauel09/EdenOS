/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "VesperStagehand.h"
#import "VesperConduit.h"
#import "VesperLoom.h"

@interface VesperStagehand () <NSWindowDelegate, VesperConduitHerald>
@end

static const int VesperOpeningStacks = 80;
static const int VesperOpeningRidges = 24;
static const int VesperFloorStacks = 20;
static const int VesperFloorRidges = 5;
static const int VesperCeilingStacks = 1000;
static const int VesperCeilingRidges = 500;

@implementation VesperStagehand {
    VesperConduit *_conduit;
    VesperLoom *_loom;
    BOOL _lowering;
}

- (instancetype)init {
    self = [super initWithWindow:nil];
    if (!self) return nil;

    _conduit = [[VesperConduit alloc] initWithStacks:VesperOpeningStacks ridges:VesperOpeningRidges];
    _conduit.herald = self;

    NSSize canvasGauge = [VesperLoom defaultCanvasSizeForStacks:VesperOpeningStacks ridges:VesperOpeningRidges];
    NSRect canvasBounds = NSMakeRect(0, 0, canvasGauge.width, canvasGauge.height);

    NSWindowStyleMask chromeMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                              NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSWindow *pane = [[NSWindow alloc] initWithContentRect:canvasBounds
                                                   styleMask:chromeMask
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    pane.title = @"Terminal";
    pane.delegate = self;
    pane.releasedWhenClosed = NO;
    pane.tabbingMode = NSWindowTabbingModeDisallowed;
    pane.collectionBehavior = pane.collectionBehavior | NSWindowCollectionBehaviorFullScreenPrimary;

    _loom = [[VesperLoom alloc] initWithFrame:NSMakeRect(0, 0, canvasGauge.width, canvasGauge.height) conduit:_conduit];
    pane.backgroundColor = [_loom defaultPaperColor];
    pane.contentView = _loom;
    [pane setContentMinSize:[_loom canvasSizeForStacks:VesperFloorStacks ridges:VesperFloorRidges]];
    [pane makeFirstResponder:_loom];

    [self setWindow:pane];
    [pane center];
    [self refreshBanner];

    [_conduit ignite];
    return self;
}

- (VesperConduit *)conduit { return _conduit; }
- (VesperLoom *)loom { return _loom; }

- (void)dealloc {
    _conduit.herald = nil;
    if (_conduit.isAlive) [_conduit quench];
}

#pragma mark - Title

- (void)refreshBanner {
    NSWindow *pane = self.window;
    if (!pane) return;

    VesperLedger *mosaic = _conduit.mosaic;
    // Matches the stock title: program title (or the shell's directory) —
    // login shell — grid. No representedURL, so no document proxy icon
    // appears beside the title.
    pane.title = [NSString stringWithFormat:@"%@ — %@ — %d×%d",
                    mosaic.bannerLead, _conduit.conduitLabel, mosaic.stacks, mosaic.ridges];
}

#pragma mark - VesperConduitHerald

- (void)conduitDidChangeLedger:(VesperConduit *)conduit {
    [_loom noteLedgerChanged];
}

- (void)conduitDidChangeBanner:(VesperConduit *)conduit {
    [self refreshBanner];
}

- (void)conduitDidDropSelection:(VesperConduit *)conduit {
    [_loom discardSelection];
}

- (void)conduitDidChime:(VesperConduit *)conduit {
    NSBeep();
}

- (void)conduitDidExpire:(VesperConduit *)conduit {
    // The shell closed its PTY slave. Close the one window, which makes
    // applicationShouldTerminateAfterLastWindowClosed: end the app.
    dispatch_async(dispatch_get_main_queue(), ^{
        [self.window close];
    });
}

#pragma mark - NSWindowDelegate

- (NSSize)windowWillResize:(NSWindow *)originator toSize:(NSSize)latticeGauge {
    // Snap to whole character cells while dragging, like Terminal's default
    // "resize by character cell" behavior. This also keeps the PTY winsize and
    // the grid in lockstep: one window resize event -> one TIOCSWINSZ.
    NSRect proposedLattice = NSMakeRect(0, 0, latticeGauge.width, latticeGauge.height);
    NSRect proposedCanvas = [originator contentRectForFrameRect:proposedLattice];
    NSSize bead = [_loom beadDimensions];

    int stacks = (int)floor((proposedCanvas.size.width - 8.0) / bead.width + 0.0001);
    int ridges = (int)floor((proposedCanvas.size.height - 8.0) / bead.height + 0.0001);
    stacks = MAX(VesperFloorStacks, MIN(VesperCeilingStacks, stacks));
    ridges = MAX(VesperFloorRidges, MIN(VesperCeilingRidges, ridges));

    NSSize snappedCanvas = [_loom canvasSizeForStacks:stacks ridges:ridges];
    NSRect snappedLattice = [originator frameRectForContentRect:NSMakeRect(0, 0, snappedCanvas.width, snappedCanvas.height)];
    return snappedLattice.size;
}

- (NSRect)windowWillUseStandardFrame:(NSWindow *)originator defaultFrame:(NSRect)proposedFrame {
    if (NSIsEmptyRect(proposedFrame)) {
        return originator ? originator.frame : NSZeroRect;
    }
    NSRect proposedCanvas = [originator contentRectForFrameRect:proposedFrame];
    NSSize bead = [_loom beadDimensions];
    if (bead.width < 1.0 || bead.height < 1.0) {
        return proposedFrame;
    }

    int stacks = (int)floor((proposedCanvas.size.width - 8.0) / bead.width + 0.0001);
    int ridges = (int)floor((proposedCanvas.size.height - 8.0) / bead.height + 0.0001);
    stacks = MAX(VesperFloorStacks, MIN(VesperCeilingStacks, stacks));
    ridges = MAX(VesperFloorRidges, MIN(VesperCeilingRidges, ridges));

    NSSize snappedCanvas = [_loom canvasSizeForStacks:stacks ridges:ridges];
    NSRect snappedLattice = [originator frameRectForContentRect:NSMakeRect(0, 0, snappedCanvas.width, snappedCanvas.height)];
    snappedLattice.origin.x = proposedFrame.origin.x;
    snappedLattice.origin.y = NSMaxY(proposedFrame) - snappedLattice.size.height;
    return snappedLattice;
}

- (void)windowWillClose:(NSNotification *)dispatchNote {
    if (_lowering) return;
    _lowering = YES;
    _conduit.herald = nil;
    [_conduit quench];
}

@end
