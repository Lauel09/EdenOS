/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "VesperLoom.h"
#import <math.h>

// Carbon virtual key codes (HIToolbox Events.h). Kept as plain constants so
// the app links only AppKit, Foundation and CoreGraphics.
enum {
    VesperChordReturn = 36, VesperChordTab = 48, VesperChordDelete = 51, VesperChordEscape = 53,
    VesperChordKeypadEnter = 76, VesperChordForwardDelete = 117, VesperChordHome = 115,
    VesperChordEnd = 119, VesperChordPageUp = 116, VesperChordPageDown = 121,
    VesperChordLeftArrow = 123, VesperChordRightArrow = 124, VesperChordDownArrow = 125, VesperChordUpArrow = 126,
    VesperChordF1 = 122, VesperChordF2 = 120, VesperChordF3 = 99, VesperChordF4 = 118,
    VesperChordF5 = 96, VesperChordF6 = 97, VesperChordF7 = 98, VesperChordF8 = 100,
    VesperChordF9 = 101, VesperChordF10 = 109, VesperChordF11 = 103, VesperChordF12 = 111,
    VesperChordF13 = 105, VesperChordF14 = 107, VesperChordF15 = 113, VesperChordF16 = 106,
    VesperChordF17 = 64, VesperChordF18 = 79, VesperChordF19 = 80, VesperChordF20 = 90,
    VesperChordKeypad0 = 82, VesperChordKeypad1 = 83, VesperChordKeypad2 = 84, VesperChordKeypad3 = 85,
    VesperChordKeypad4 = 86, VesperChordKeypad5 = 87, VesperChordKeypad6 = 88, VesperChordKeypad7 = 89,
    VesperChordKeypad8 = 91, VesperChordKeypad9 = 92, VesperChordKeypadDecimal = 65,
    VesperChordKeypadPlus = 69, VesperChordKeypadMinus = 78, VesperChordKeypadMultiply = 67,
    VesperChordKeypadDivide = 75, VesperChordKeypadEquals = 81,
};

static const CGFloat VesperBaseTypeSize = 12.0;
static const CGFloat VesperFloorTypeSize = 6.0;
static const CGFloat VesperCeilingTypeSize = 72.0;
static const int VesperFloorStacks = 20;
static const int VesperFloorRidges = 5;

static const CGFloat VesperMarginAbscissa = 4.0;
static const CGFloat VesperMarginOrdinate = 4.0;

typedef struct {
    uint32_t inkDefault;
    uint32_t paperDefault;
    uint32_t cursorTint;
    uint32_t cursorInk;
    uint32_t selectionTint;
    uint32_t compositionTint;
    uint32_t compositionInk;
} VesperPalette;

static inline VesperPalette vesperPaletteForDarkMode(BOOL isDark) {
    if (isDark) {
        VesperPalette p = {
            .inkDefault = 0xE6E6E6,
            .paperDefault = 0x1E1E1E,
            .cursorTint = 0xA0A0A0,
            .cursorInk = 0x1E1E1E,
            .selectionTint = 0x264F78,
            .compositionTint = 0x5C4D1F,
            .compositionInk = 0xFFFFFF,
        };
        return p;
    }
    VesperPalette p = {
        .inkDefault = 0x000000,
        .paperDefault = 0xFFFFFF,
        .cursorTint = 0x9A9A9A,
        .cursorInk = 0xFFFFFF,
        .selectionTint = 0xB3D7FF,
        .compositionTint = 0xFFF2A8,
        .compositionInk = 0x000000,
    };
    return p;
}

typedef struct {
    BOOL selectionPresent;
    int selectionAnchorLane;
    int selectionAnchorSpoke;
    int selectionFocusLane;
    int selectionFocusSpoke;
    BOOL cursorAttended;
    int cursorLane;
    int cursorColumn;
    int cursorSpan;
} VesperCanvasState;

typedef struct {
    uint32_t ink;
    uint32_t paper;
    uint32_t traits;
    BOOL hidden;
} VesperBeadFinish;

static inline BOOL vesperCanvasSelectionHolds(const VesperCanvasState *canvasState, int lane, int column) {
    if (!canvasState->selectionPresent) return NO;
    if (lane < canvasState->selectionAnchorLane || lane > canvasState->selectionFocusLane) return NO;
    if (lane == canvasState->selectionAnchorLane && column < canvasState->selectionAnchorSpoke) return NO;
    if (lane == canvasState->selectionFocusLane && column > canvasState->selectionFocusSpoke) return NO;
    return YES;
}

static inline VesperBeadFinish vesperResolveBeadFinish(const VesperBead *bead, const VesperCanvasState *canvasState,
                                         const VesperPalette *palette, int laneOrdinal, int column) {
    uint32_t ink = (bead->ink == VESPER_HUE_UNSET) ? palette->inkDefault : bead->ink;
    uint32_t paper = (bead->paper == VESPER_HUE_UNSET) ? palette->paperDefault : bead->paper;
    uint32_t traits = bead->traits;

    if (traits & VesperTraitInverse) {
        uint32_t exchange = ink; ink = paper; paper = exchange;
    }
    if (vesperCanvasSelectionHolds(canvasState, laneOrdinal, column)) {
        paper = palette->selectionTint;
    }
    BOOL cursorBead = canvasState->cursorAttended && laneOrdinal == canvasState->cursorLane &&
                      column >= canvasState->cursorColumn && column < canvasState->cursorColumn + canvasState->cursorSpan;
    if (cursorBead) {
        paper = palette->cursorTint;
        ink = palette->cursorInk;
    }

    VesperBeadFinish coat;
    coat.ink = ink;
    coat.paper = paper;
    coat.traits = traits;
    coat.hidden = ((traits & VesperTraitVeil) != 0) && !cursorBead;
    return coat;
}

static NSColor *vesperColorFromRGB(uint32_t packedHue, CGFloat opacity) {
    return [NSColor colorWithSRGBRed:(CGFloat)((packedHue >> 16) & 0xFF) / 255.0
                               green:(CGFloat)((packedHue >> 8) & 0xFF) / 255.0
                                blue:(CGFloat)(packedHue & 0xFF) / 255.0
                               alpha:opacity];
}

static void vesperAppendScalar(NSMutableString *glyphs, uint32_t scalar) {
    if (scalar == 0) return;
    if (scalar <= 0xFFFF) {
        UniChar scalarUnit = (UniChar)scalar;
        [glyphs appendString:[NSString stringWithCharacters:&scalarUnit length:1]];
    } else {
        scalar -= 0x10000;
        UniChar surrogatePair[2] = { (UniChar)(0xD800 + (scalar >> 10)), (UniChar)(0xDC00 + (scalar & 0x3FF)) };
        [glyphs appendString:[NSString stringWithCharacters:surrogatePair length:2]];
    }
}

@implementation VesperLoom {
    VesperConduit *_conduit;
    VesperLedger *_mosaic;

    CGFloat _typeSize;
    NSFont *_typeface;
    CGFloat _beadWidth;
    CGFloat _beadHeight;
    CGFloat _lineStature;
    CGFloat _textDrop;

    int _stacks;
    int _ridges;

    // Selection: buffer indices plus the dropped-scrollback generation at
    // which they were captured. Effective index = stored - droppedDelta.
    BOOL _selectionLive;
    BOOL _selectionSweeping;
    int _selectionAnchorOrdinal;
    int _selectionAnchorSpoke;
    int _selectionFocusOrdinal;
    int _selectionFocusSpoke;
    uint64_t _selectionEvicted;

    CGFloat _wheelRemainder;

    // IME composition
    NSAttributedString *_compositionText;

    NSEventModifierFlags _lastHeldFlags;
    BOOL _lastReportedAttendance;
}

- (instancetype)initWithFrame:(NSRect)lattice conduit:(VesperConduit *)conduit {
    self = [super initWithFrame:lattice];
    if (!self) return nil;
    _conduit = conduit;
    _mosaic = conduit.mosaic;
    _typeSize = VesperBaseTypeSize;
    _stacks = conduit.mosaic.stacks;
    _ridges = conduit.mosaic.ridges;
    _selectionLive = NO;
    [self recomputeBeadGauge];
    self.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    return self;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)incident { return YES; }
- (BOOL)wantsUpdateLayer { return NO; }

- (VesperPalette)activePalette {
    NSAppearance *eff = self.effectiveAppearance;
    NSAppearanceName match = eff ? [eff bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]]
                                 : NSAppearanceNameAqua;
    BOOL isDark = [match isEqualToString:NSAppearanceNameDarkAqua];
    return vesperPaletteForDarkMode(isDark);
}

- (NSColor *)defaultPaperColor {
    VesperPalette palette = [self activePalette];
    return vesperColorFromRGB(palette.paperDefault, 1.0);
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    if (self.window) {
        self.window.backgroundColor = [self defaultPaperColor];
    }
    [self setNeedsDisplay:YES];
}

#pragma mark - Font metrics

- (void)recomputeBeadGauge {
    NSFont *typeface = [NSFont fontWithName:@"Monaco" size:_typeSize];
    if (!typeface) typeface = [NSFont monospacedSystemFontOfSize:_typeSize weight:NSFontWeightRegular];
    if (!typeface) typeface = [NSFont userFixedPitchFontOfSize:_typeSize];
    _typeface = typeface;

    NSString *sampleGlyphs = @"MMMMMMMMMMMMMMMMMMMM";
    _beadWidth = [sampleGlyphs sizeWithAttributes:@{ NSFontAttributeName: typeface }].width / 20.0;
    if (_beadWidth < 1.0) _beadWidth = _typeSize * 0.6;
    _lineStature = typeface.ascender - typeface.descender + typeface.leading;
    // Integer cell height keeps the grid stable at every font size. AppKit's
    // -drawAtPoint: uses the line-fragment top in a flipped view.
    _beadHeight = ceil(_lineStature);
    _textDrop = floor((_beadHeight - _lineStature) * 0.5);
}

- (NSSize)beadDimensions { return NSMakeSize(_beadWidth, _beadHeight); }

+ (NSSize)defaultCanvasSizeForStacks:(int)stacks ridges:(int)ridges {
    NSFont *typeface = [NSFont fontWithName:@"Monaco" size:VesperBaseTypeSize];
    if (!typeface) typeface = [NSFont monospacedSystemFontOfSize:VesperBaseTypeSize weight:NSFontWeightRegular];
    if (!typeface) typeface = [NSFont userFixedPitchFontOfSize:VesperBaseTypeSize];
    CGFloat beadWidth = [@"MMMMMMMMMMMMMMMMMMMM" sizeWithAttributes:@{ NSFontAttributeName: typeface }].width / 20.0;
    if (beadWidth < 1.0) beadWidth = VesperBaseTypeSize * 0.6;
    CGFloat beadHeight = ceil(typeface.ascender - typeface.descender + typeface.leading);
    return NSMakeSize(ceil(stacks * beadWidth) + VesperMarginAbscissa * 2.0,
                      ceil(ridges * beadHeight) + VesperMarginOrdinate * 2.0);
}

- (NSSize)canvasSizeForStacks:(int)stacks ridges:(int)ridges {
    return NSMakeSize(ceil(stacks * _beadWidth) + VesperMarginAbscissa * 2.0,
                      ceil(ridges * _beadHeight) + VesperMarginOrdinate * 2.0);
}

#pragma mark - Grid sizing

- (void)setFrameSize:(NSSize)freshGauge {
    [super setFrameSize:freshGauge];
    [self reshapeGridForGauge:freshGauge];
}

- (void)reshapeGridForGauge:(NSSize)gauge {
    if (!_conduit) return;
    int stacks = (int)floor((gauge.width - 2.0 * VesperMarginAbscissa) / _beadWidth + 0.0001);
    int ridges = (int)floor((gauge.height - 2.0 * VesperMarginOrdinate) / _beadHeight + 0.0001);
    stacks = MAX(VesperFloorStacks, stacks);
    ridges = MAX(VesperFloorRidges, ridges);
    if (stacks == _stacks && ridges == _ridges) return;
    _stacks = stacks;
    _ridges = ridges;
    [_conduit reshapeToStacks:stacks ridges:ridges];
    [self setNeedsDisplay:YES];
}

#pragma mark - Font resizing

- (void)retuneTypeSize:(CGFloat)gauge {
    gauge = round(gauge);
    if (gauge < VesperFloorTypeSize) gauge = VesperFloorTypeSize;
    if (gauge > VesperCeilingTypeSize) gauge = VesperCeilingTypeSize;
    if (gauge == _typeSize) return;

    NSWindow *pane = self.window;
    NSRect priorLattice = pane ? pane.frame : NSZeroRect;
    _typeSize = gauge;
    [self recomputeBeadGauge];

    if (pane) {
        NSSize canvasGauge = [self canvasSizeForStacks:_stacks ridges:_ridges];
        NSRect freshLattice = [pane frameRectForContentRect:NSMakeRect(0, 0, canvasGauge.width, canvasGauge.height)];
        // Keep the top-left corner fixed, like Terminal's font zoom.
        freshLattice.origin.x = priorLattice.origin.x;
        freshLattice.origin.y = NSMaxY(priorLattice) - freshLattice.size.height;
        NSScreen *mosaic = pane.screen ?: NSScreen.mainScreen;
        if (mosaic) {
            NSRect shown = mosaic.visibleFrame;
            if (NSMaxX(freshLattice) > NSMaxX(shown)) freshLattice.origin.x = NSMaxX(shown) - freshLattice.size.width;
            if (freshLattice.origin.x < NSMinX(shown)) freshLattice.origin.x = NSMinX(shown);
            if (freshLattice.origin.y < NSMinY(shown)) freshLattice.origin.y = NSMinY(shown);
        }
        [pane setFrame:freshLattice display:YES animate:NO];
    }
    [self setNeedsDisplay:YES];
}

- (IBAction)swellTypeSize:(id)originator { [self retuneTypeSize:_typeSize + 1.0]; }
- (IBAction)shrinkTypeSize:(id)originator { [self retuneTypeSize:_typeSize - 1.0]; }
- (IBAction)restoreTypeSize:(id)originator { [self retuneTypeSize:VesperBaseTypeSize]; }

#pragma mark - View/pane notifications

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    if (self.window) {
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(paneKeyShifted:)
                                                     name:NSWindowDidBecomeKeyNotification
                                                   object:self.window];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(paneKeyShifted:)
                                                     name:NSWindowDidResignKeyNotification
                                                   object:self.window];
        [self refreshCursorQuads];
        self.window.backgroundColor = [self defaultPaperColor];
    }
}

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
}

- (BOOL)isAttended {
    NSWindow *pane = self.window;
    return pane != nil && pane.isKeyWindow && pane.firstResponder == self;
}

- (BOOL)becomeFirstResponder {
    BOOL succeeded = [super becomeFirstResponder];
    if (succeeded) [self attendFocusShift];
    return succeeded;
}

- (BOOL)resignFirstResponder {
    BOOL succeeded = [super resignFirstResponder];
    if (succeeded) [self attendFocusShift];
    return succeeded;
}

- (void)paneKeyShifted:(NSNotification *)bulletin {
    [self attendFocusShift];
}

- (void)attendFocusShift {
    [self setNeedsDisplay:YES];
    BOOL attended = [self isAttended];
    if (attended == _lastReportedAttendance) return;
    _lastReportedAttendance = attended;
    if (_mosaic.focusReports) {
        const uint8_t focusInSequence[3] = { 0x1B, '[', 'I' };
        const uint8_t focusOutSequence[3] = { 0x1B, '[', 'O' };
        if (attended) [_conduit pourOctets:focusInSequence reach:3];
        else [_conduit pourOctets:focusOutSequence reach:3];
    }
}

- (void)refreshCursorQuads {
    [self.window invalidateCursorRectsForView:self];
}

- (void)resetCursorRects {
    [self addCursorRect:self.bounds cursor:[NSCursor IBeamCursor]];
}

#pragma mark - Change hooks

- (void)noteLedgerChanged {
    // If the user is at the bottom, follow the output. If they scrolled into
    // scrollback, leave the viewport anchored while new lines arrive.
    [self setNeedsDisplay:YES];
}

- (void)discardSelection {
    if (!_selectionLive) return;
    _selectionLive = NO;
    _selectionSweeping = NO;
    [self setNeedsDisplay:YES];
}

- (IBAction)drainLedger:(id)originator {
    [_mosaic purgeStageAndArchive];
}

#pragma mark - Selection geometry

- (void)beadForCoordinate:(NSPoint)coordinate ridge:(int *)outputRidge column:(int *)outputColumn {
    int column = (int)floor((coordinate.x - VesperMarginAbscissa) / _beadWidth);
    int ridge = (int)floor((coordinate.y - VesperMarginOrdinate) / _beadHeight);
    column = MAX(0, MIN(_stacks - 1, column));
    ridge = MAX(0, MIN(_ridges - 1, ridge));
    *outputRidge = ridge;
    *outputColumn = column;
}

- (BOOL)readSelectionBounds:(int *)anchorLane anchorSpoke:(int *)anchorSpoke
                      finishLane:(int *)finishLane finishSpoke:(int *)finishSpoke {
    if (!_selectionLive) return NO;
    int grandTotal = _mosaic.totalLaneCount;
    if (grandTotal <= 0) return NO;

    int64_t stride = (int64_t)_mosaic.evictedArchiveLines - (int64_t)_selectionEvicted;
    int64_t alphaEdge = (int64_t)_selectionAnchorOrdinal - stride;
    int64_t betaEdge = (int64_t)_selectionFocusOrdinal - stride;
    int anchorColumnEdge = _selectionAnchorSpoke, focusColumnEdge = _selectionFocusSpoke;

    if (alphaEdge < 0) { alphaEdge = 0; anchorColumnEdge = 0; }
    if (betaEdge < 0) { betaEdge = 0; focusColumnEdge = 0; }
    if (alphaEdge >= grandTotal) { alphaEdge = grandTotal - 1; anchorColumnEdge = _stacks - 1; }
    if (betaEdge >= grandTotal) { betaEdge = grandTotal - 1; focusColumnEdge = _stacks - 1; }

    if (alphaEdge > betaEdge || (alphaEdge == betaEdge && anchorColumnEdge > focusColumnEdge)) {
        int64_t swapLane = alphaEdge; alphaEdge = betaEdge; betaEdge = swapLane;
        int swapSpoke = anchorColumnEdge; anchorColumnEdge = focusColumnEdge; focusColumnEdge = swapSpoke;
    }
    anchorColumnEdge = MAX(0, MIN(_stacks - 1, anchorColumnEdge));
    focusColumnEdge = MAX(0, MIN(_stacks - 1, focusColumnEdge));

    *anchorLane = (int)alphaEdge; *anchorSpoke = anchorColumnEdge;
    *finishLane = (int)betaEdge; *finishSpoke = focusColumnEdge;
    return YES;
}

- (BOOL)hasSelectionGlyphs {
    int anchorLaneLocal, anchorColumnLocal, focusLaneEdge, focusColumnEdge;
    return [self readSelectionBounds:&anchorLaneLocal anchorSpoke:&anchorColumnLocal finishLane:&focusLaneEdge finishSpoke:&focusColumnEdge];
}

- (NSString *)selectionGlyphs {
    int anchorLaneLocal, anchorColumnLocal, focusLaneEdge, focusColumnEdge;
    if (![self readSelectionBounds:&anchorLaneLocal anchorSpoke:&anchorColumnLocal finishLane:&focusLaneEdge finishSpoke:&focusColumnEdge]) return nil;
    return [_mosaic glyphsFromOrdinal:anchorLaneLocal spoke:anchorColumnLocal toOrdinal:focusLaneEdge spoke:focusColumnEdge];
}

#pragma mark - Copy / paste / select all

- (void)harvestClip:(id)originator {
    NSString *glyphRun = [self selectionGlyphs];
    if (glyphRun.length == 0) return;
    NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
    [pasteboard clearContents];
    [pasteboard setString:glyphRun forType:NSPasteboardTypeString];
}

- (void)sowClip:(id)originator {
    NSString *glyphRun = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
    if (glyphRun.length == 0) return;
    [self glideToNewestBeforeInput];

    if (_mosaic.bracketedPasteArmed) {
        NSMutableData *payloadBytes = [NSMutableData data];
        const char openingSequence[] = "\033[200~";
        const char closingSequence[] = "\033[201~";
        [payloadBytes appendBytes:openingSequence length:sizeof(openingSequence) - 1];
        NSData *clipBody = [glyphRun dataUsingEncoding:NSUTF8StringEncoding];
        if (clipBody) [payloadBytes appendData:clipBody];
        [payloadBytes appendBytes:closingSequence length:sizeof(closingSequence) - 1];
        [_conduit pourOctets:payloadBytes.bytes reach:payloadBytes.length];
    } else {
        // Outside bracketed-paste mode, Return is CR, not LF.
        NSString *normalizedClip = [glyphRun stringByReplacingOccurrencesOfString:@"\r\n" withString:@"\r"];
        normalizedClip = [normalizedClip stringByReplacingOccurrencesOfString:@"\n" withString:@"\r"];
        NSData *payloadBytes = [normalizedClip dataUsingEncoding:NSUTF8StringEncoding];
        if (payloadBytes) [_conduit pourOctets:payloadBytes.bytes reach:payloadBytes.length];
    }
}

- (void)gatherEverything:(id)originator {
    int grandTotal = _mosaic.totalLaneCount;
    if (grandTotal <= 0) return;
    _selectionLive = YES;
    _selectionSweeping = NO;
    _selectionAnchorOrdinal = 0;
    _selectionAnchorSpoke = 0;
    _selectionFocusOrdinal = grandTotal - 1;
    _selectionFocusSpoke = _stacks - 1;
    _selectionEvicted = _mosaic.evictedArchiveLines;
    [self setNeedsDisplay:YES];
}

- (BOOL)validateMenuItem:(NSMenuItem *)menuEntry {
    SEL deed = menuEntry.action;
    if (deed == @selector(harvestClip:) || deed == @selector(harvestPlainClip:)) {
        return [self hasSelectionGlyphs];
    }
    if (deed == @selector(sowClip:)) {
        return [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString] != nil;
    }
    return YES;
}

- (void)harvestPlainClip:(id)originator { [self harvestClip:originator]; }

#pragma mark - Mouse selection and scrolling

- (void)beginSelectionAtCoordinate:(NSPoint)coordinate incident:(NSEvent *)incident {
    int ridge = 0, column = 0;
    [self beadForCoordinate:coordinate ridge:&ridge column:&column];
    int laneOrdinal = [_mosaic ordinalForVisibleLane:ridge];
    int grandTotal = _mosaic.totalLaneCount;
    if (laneOrdinal < 0 || laneOrdinal >= grandTotal) return;

    NSUInteger tapCount = incident.clickCount;
    if (tapCount >= 2) {
        const VesperRidge *ridgeHandle = [_mosaic ridgeAtOrdinal:laneOrdinal];
        if (!ridgeHandle) return;
        int alphaEdge = column, betaEdge = column;
        if (tapCount >= 3) {
            alphaEdge = 0; betaEdge = _stacks - 1;
        } else {
            BOOL isPlainBead = (ridgeHandle->beads[column].scalar == ' ' || ridgeHandle->beads[column].scalar == 0);
            if (!isPlainBead) {
                while (alphaEdge > 0 && ridgeHandle->beads[alphaEdge - 1].scalar != ' ' && ridgeHandle->beads[alphaEdge - 1].scalar != 0 && ridgeHandle->beads[alphaEdge - 1].span != 0) alphaEdge--;
                while (betaEdge < _stacks - 1 && ridgeHandle->beads[betaEdge + 1].scalar != ' ' && ridgeHandle->beads[betaEdge + 1].scalar != 0 && ridgeHandle->beads[betaEdge + 1].span != 2) betaEdge++;
            }
        }
        _selectionLive = YES;
        _selectionSweeping = NO;
        int64_t evictedBase = (int64_t)_mosaic.evictedArchiveLines;
        _selectionAnchorOrdinal = laneOrdinal; _selectionAnchorSpoke = alphaEdge;
        _selectionFocusOrdinal = laneOrdinal; _selectionFocusSpoke = betaEdge;
        _selectionEvicted = (uint64_t)evictedBase;
        [self setNeedsDisplay:YES];
        return;
    }

    if ((incident.modifierFlags & NSEventModifierFlagShift) && _selectionLive) {
        _selectionFocusOrdinal = laneOrdinal;
        _selectionFocusSpoke = column;
        _selectionSweeping = YES;
        [self setNeedsDisplay:YES];
        return;
    }

    _selectionLive = YES;
    _selectionSweeping = YES;
    _selectionAnchorOrdinal = laneOrdinal; _selectionAnchorSpoke = column;
    _selectionFocusOrdinal = laneOrdinal; _selectionFocusSpoke = column;
    _selectionEvicted = _mosaic.evictedArchiveLines;
    [self setNeedsDisplay:YES];
}

- (void)mouseDown:(NSEvent *)incident {
    [self.window makeFirstResponder:self];
    [self beginSelectionAtCoordinate:[self convertPoint:incident.locationInWindow fromView:nil] incident:incident];
}

- (void)mouseDragged:(NSEvent *)incident {
    if (!_selectionSweeping) return;
    int ridge = 0, column = 0;
    [self beadForCoordinate:[self convertPoint:incident.locationInWindow fromView:nil] ridge:&ridge column:&column];
    int laneOrdinal = [_mosaic ordinalForVisibleLane:ridge];
    int grandTotal = _mosaic.totalLaneCount;
    if (laneOrdinal < 0) laneOrdinal = 0;
    if (laneOrdinal >= grandTotal) laneOrdinal = grandTotal - 1;
    if (laneOrdinal == _selectionFocusOrdinal && column == _selectionFocusSpoke) return;
    _selectionFocusOrdinal = laneOrdinal;
    _selectionFocusSpoke = column;
    [self setNeedsDisplay:YES];
}

- (void)mouseUp:(NSEvent *)incident {
    if (!_selectionSweeping) return;
    _selectionSweeping = NO;
    // A plain click with no drag just clears any previous selection.
    int64_t stride = (int64_t)_mosaic.evictedArchiveLines - (int64_t)_selectionEvicted;
    int64_t alphaEdge = (int64_t)_selectionAnchorOrdinal - stride;
    int64_t betaEdge = (int64_t)_selectionFocusOrdinal - stride;
    if (alphaEdge == betaEdge && _selectionAnchorSpoke == _selectionFocusSpoke) {
        _selectionLive = NO;
        [self setNeedsDisplay:YES];
    }
}

- (void)scrollWheel:(NSEvent *)incident {
    if (_mosaic.alternateStageLive) return;

    CGFloat stride = incident.scrollingDeltaY;
    if (incident.hasPreciseScrollingDeltas) {
        _wheelRemainder += stride / MAX(1.0, _beadHeight);
    } else {
        _wheelRemainder += stride * 3.0;
    }
    int lanes = (int)_wheelRemainder;
    if (lanes == 0 && fabs(_wheelRemainder) > 0.999) {
        lanes = (lanes > 0) ? 1 : -1;
    }
    if (lanes != 0) {
        _wheelRemainder -= lanes;
        // Positive delta scrolls toward earlier output in a flipped view.
        [_mosaic glideByLanes:lanes];
    }
}

- (void)glideToNewestBeforeInput {
    if (_mosaic.archiveShift != 0) [_mosaic glideToNewest];
}

#pragma mark - Key encoding

- (int)xtermModifierForHeldFlags:(NSEventModifierFlags)heldFlags {
    int modifierCarry = 1;
    if (heldFlags & NSEventModifierFlagShift) modifierCarry += 1;
    if (heldFlags & NSEventModifierFlagOption) modifierCarry += 2;
    if (heldFlags & NSEventModifierFlagControl) modifierCarry += 4;
    return modifierCarry;
}

- (void)emitOctets:(const void *)octets reach:(size_t)reach {
    [_conduit pourOctets:octets reach:reach];
}

- (void)emitAsciiLiteral:(const char *)glyphs {
    [self emitOctets:glyphs reach:strlen(glyphs)];
}

- (void)emitGlyphRun:(NSString *)glyphRun {
    NSData *payloadBytes = [glyphRun dataUsingEncoding:NSUTF8StringEncoding];
    if (payloadBytes) [self emitOctets:payloadBytes.bytes reach:payloadBytes.length];
}

- (void)emitArrowFinal:(char)finalByte heldFlags:(NSEventModifierFlags)heldFlags {
    BOOL shiftHeld = (heldFlags & NSEventModifierFlagShift) != 0;
    BOOL optionHeld = (heldFlags & NSEventModifierFlagOption) != 0;
    BOOL controlHeld = (heldFlags & NSEventModifierFlagControl) != 0;
    char scratch[32];

    // Terminal's default keyMappings: Option+Left = ESC b, Option+Right = ESC f.
    if (optionHeld && !shiftHeld && !controlHeld) {
        if (finalByte == 'D') { [self emitAsciiLiteral:"\033b"]; return; }
        if (finalByte == 'C') { [self emitAsciiLiteral:"\033f"]; return; }
    }
    if (!shiftHeld && !optionHeld && !controlHeld) {
        if (_conduit.oracle.cursorApplicationMode) snprintf(scratch, sizeof(scratch), "\033O%c", finalByte);
        else snprintf(scratch, sizeof(scratch), "\033[%c", finalByte);
        [self emitAsciiLiteral:scratch];
        return;
    }
    int modifierCode = [self xtermModifierForHeldFlags:heldFlags];
    snprintf(scratch, sizeof(scratch), "\033[1;%d%c", modifierCode, finalByte);
    [self emitAsciiLiteral:scratch];
}

- (void)emitHomeEndFinal:(char)finalByte heldFlags:(NSEventModifierFlags)heldFlags {
    char scratch[32];
    int modifierCode = [self xtermModifierForHeldFlags:heldFlags];
    if (modifierCode == 1) snprintf(scratch, sizeof(scratch), "\033O%c", finalByte);
    else snprintf(scratch, sizeof(scratch), "\033[1;%d%c", modifierCode, finalByte);
    [self emitAsciiLiteral:scratch];
}

- (BOOL)processCommandChord:(NSEvent *)incident {
    unsigned short chordCode = incident.keyCode;
    switch (chordCode) {
        case VesperChordLeftArrow:
            [self emitAsciiLiteral:"\033OH"];
            return YES;
        case VesperChordRightArrow:
            [self emitAsciiLiteral:"\033OF"];
            return YES;
        case VesperChordUpArrow:
            [_mosaic glideByLanes:-1000000];
            return YES;
        case VesperChordDownArrow:
            [_mosaic glideToNewest];
            return YES;
        case VesperChordDelete: {
            const uint8_t killToStartByte = 0x15; // Cmd-Delete kills to the start of line.
            [self emitOctets:&killToStartByte reach:1];
            return YES;
        }
        case VesperChordForwardDelete: {
            const uint8_t killToEndByte = 0x0B; // Cmd-Fn-Delete kills to end of line.
            [self emitOctets:&killToEndByte reach:1];
            return YES;
        }
        default:
            return NO;
    }
}

- (BOOL)emitControlOctetForIncident:(NSEvent *)incident {
    NSString *glyphBuffer = incident.charactersIgnoringModifiers;
    if (glyphBuffer.length == 0) return NO;
    unichar sweep = [glyphBuffer characterAtIndex:0];
    if (sweep >= 'A' && sweep <= 'Z') sweep = (unichar)(sweep - 'A' + 'a');

    uint8_t octetValue = 0;
    BOOL succeeded = YES;
    if (sweep >= 'a' && sweep <= 'z') octetValue = (uint8_t)(sweep - 'a' + 1);
    else {
        switch (sweep) {
            case ' ': case '@': case '2': octetValue = 0x00; break;
            case '[': case '3': octetValue = 0x1B; break;
            case '\\': case '4': octetValue = 0x1C; break;
            case ']': case '5': octetValue = 0x1D; break;
            case '^': case '6': octetValue = 0x1E; break;
            case '_': case '/': case '7': case '-': octetValue = 0x1F; break;
            case '?': case '8': octetValue = 0x7F; break;
            default: succeeded = NO; break;
        }
    }
    if (!succeeded) return NO;
    [self emitOctets:&octetValue reach:1];
    return YES;
}

- (BOOL)processFunctionChord:(NSEvent *)incident heldFlags:(NSEventModifierFlags)heldFlags {
    int symbolCode = 0;
    char ss3Final = 0;
    switch (incident.keyCode) {
        case VesperChordF1: ss3Final = 'P'; break;
        case VesperChordF2: ss3Final = 'Q'; break;
        case VesperChordF3: ss3Final = 'R'; break;
        case VesperChordF4: ss3Final = 'S'; break;
        case VesperChordF5: symbolCode = 15; break;
        case VesperChordF6: symbolCode = 17; break;
        case VesperChordF7: symbolCode = 18; break;
        case VesperChordF8: symbolCode = 19; break;
        case VesperChordF9: symbolCode = 20; break;
        case VesperChordF10: symbolCode = 21; break;
        case VesperChordF11: symbolCode = 23; break;
        case VesperChordF12: symbolCode = 24; break;
        case VesperChordF13: symbolCode = 25; break;
        case VesperChordF14: symbolCode = 26; break;
        case VesperChordF15: symbolCode = 28; break;
        case VesperChordF16: symbolCode = 29; break;
        case VesperChordF17: symbolCode = 31; break;
        case VesperChordF18: symbolCode = 32; break;
        case VesperChordF19: symbolCode = 33; break;
        case VesperChordF20: symbolCode = 34; break;
        default: return NO;
    }
    char scratch[32];
    int modifierCode = [self xtermModifierForHeldFlags:heldFlags];
    if (ss3Final) {
        if (modifierCode == 1) snprintf(scratch, sizeof(scratch), "\033O%c", ss3Final);
        else snprintf(scratch, sizeof(scratch), "\033[1;%d%c", modifierCode, ss3Final);
    } else {
        if (modifierCode == 1) snprintf(scratch, sizeof(scratch), "\033[%d~", symbolCode);
        else snprintf(scratch, sizeof(scratch), "\033[%d;%d~", symbolCode, modifierCode);
    }
    [self emitAsciiLiteral:scratch];
    return YES;
}

- (BOOL)processSpecialChord:(NSEvent *)incident {
    NSEventModifierFlags heldFlags = incident.modifierFlags & (NSEventModifierFlagShift | NSEventModifierFlagOption | NSEventModifierFlagControl);
    unsigned short chordCode = incident.keyCode;
    char scratch[48];

    switch (chordCode) {
        case VesperChordLeftArrow:  [self emitArrowFinal:'D' heldFlags:heldFlags]; return YES;
        case VesperChordRightArrow: [self emitArrowFinal:'C' heldFlags:heldFlags]; return YES;
        case VesperChordDownArrow:  [self emitArrowFinal:'B' heldFlags:heldFlags]; return YES;
        case VesperChordUpArrow:    [self emitArrowFinal:'A' heldFlags:heldFlags]; return YES;

        case VesperChordHome: [self emitHomeEndFinal:'H' heldFlags:heldFlags]; return YES;
        case VesperChordEnd:  [self emitHomeEndFinal:'F' heldFlags:heldFlags]; return YES;

        case VesperChordPageUp:
            if (heldFlags == NSEventModifierFlagShift) {
                [_mosaic glideByLanes:_ridges - 1];
                return YES;
            }
            if (heldFlags == 0) [self emitAsciiLiteral:"\033[5~"];
            else snprintf(scratch, sizeof(scratch), "\033[5;%d~", [self xtermModifierForHeldFlags:heldFlags]), [self emitAsciiLiteral:scratch];
            return YES;

        case VesperChordPageDown:
            if (heldFlags == NSEventModifierFlagShift) {
                [_mosaic glideByLanes:-(_ridges - 1)];
                return YES;
            }
            if (heldFlags == 0) [self emitAsciiLiteral:"\033[6~"];
            else snprintf(scratch, sizeof(scratch), "\033[6;%d~", [self xtermModifierForHeldFlags:heldFlags]), [self emitAsciiLiteral:scratch];
            return YES;

        case VesperChordDelete: { // Backspace
            if (heldFlags & NSEventModifierFlagOption) {
                [self emitAsciiLiteral:"\033\x7f"];
            } else if (heldFlags & NSEventModifierFlagControl) {
                const uint8_t backspaceByte = 0x08;
                [self emitOctets:&backspaceByte reach:1];
            } else {
                const uint8_t deleteByte = 0x7F;
                [self emitOctets:&deleteByte reach:1];
            }
            return YES;
        }
        case VesperChordForwardDelete: {
            int modifierCode = [self xtermModifierForHeldFlags:heldFlags];
            if (modifierCode == 1) [self emitAsciiLiteral:"\033[3~"];
            else snprintf(scratch, sizeof(scratch), "\033[3;%d~", modifierCode), [self emitAsciiLiteral:scratch];
            return YES;
        }
        case VesperChordReturn:
        case VesperChordKeypadEnter:
            if (heldFlags & NSEventModifierFlagOption) [self emitAsciiLiteral:"\033\r"];
            else [self emitAsciiLiteral:"\r"];
            return YES;

        case VesperChordTab:
            if (heldFlags & NSEventModifierFlagShift) [self emitAsciiLiteral:"\033[Z"];
            else if (heldFlags & NSEventModifierFlagOption) [self emitAsciiLiteral:"\033\t"];
            else [self emitAsciiLiteral:"\t"];
            return YES;

        case VesperChordEscape:
            [self emitAsciiLiteral:"\033"];
            return YES;

        default: {
            // Application keypad mode (DECKPAM) turns numeric-keypad keys into
            // SS3 sequences. Outside that mode keypad digits are normal text.
            if (_conduit.oracle.keypadApplicationMode && (incident.modifierFlags & NSEventModifierFlagNumericPad)) {
                char keypadByte = 0;
                switch (chordCode) {
                    case VesperChordKeypad0: keypadByte = 'p'; break;
                    case VesperChordKeypad1: keypadByte = 'q'; break;
                    case VesperChordKeypad2: keypadByte = 'r'; break;
                    case VesperChordKeypad3: keypadByte = 's'; break;
                    case VesperChordKeypad4: keypadByte = 't'; break;
                    case VesperChordKeypad5: keypadByte = 'u'; break;
                    case VesperChordKeypad6: keypadByte = 'v'; break;
                    case VesperChordKeypad7: keypadByte = 'w'; break;
                    case VesperChordKeypad8: keypadByte = 'x'; break;
                    case VesperChordKeypad9: keypadByte = 'y'; break;
                    case VesperChordKeypadDecimal: keypadByte = 'n'; break;
                    case VesperChordKeypadPlus: keypadByte = 'k'; break;
                    case VesperChordKeypadMinus: keypadByte = 'm'; break;
                    case VesperChordKeypadMultiply: keypadByte = 'j'; break;
                    case VesperChordKeypadDivide: keypadByte = 'o'; break;
                    case VesperChordKeypadEquals: keypadByte = 'X'; break;
                    default: break;
                }
                if (keypadByte) {
                    snprintf(scratch, sizeof(scratch), "\033O%c", keypadByte);
                    [self emitAsciiLiteral:scratch];
                    return YES;
                }
            }
            return [self processFunctionChord:incident heldFlags:heldFlags];
        }
    }
}

- (void)keyDown:(NSEvent *)incident {
    _lastHeldFlags = incident.modifierFlags;

    // If an input method is composing, let the text system own the event so it
    // can commit/cancel the composition (for example Return vs Escape).
    if (_compositionText) {
        [self interpretKeyEvents:@[incident]];
        return;
    }

    NSEventModifierFlags heldFlags = incident.modifierFlags &
        (NSEventModifierFlagCommand | NSEventModifierFlagOption |
         NSEventModifierFlagControl | NSEventModifierFlagShift);

    if (heldFlags & NSEventModifierFlagCommand) {
        [self processCommandChord:incident];
        return;
    }

    [self glideToNewestBeforeInput];

    if ([self processSpecialChord:incident]) return;

    if (heldFlags & NSEventModifierFlagControl) {
        if ([self emitControlOctetForIncident:incident]) return;
    }

    if (heldFlags & NSEventModifierFlagOption) {
        NSString *metaGlyphs = incident.charactersIgnoringModifiers;
        if (metaGlyphs.length > 0) {
            const char escapeByte = 0x1B;
            [self emitOctets:&escapeByte reach:1];
            [self emitGlyphRun:metaGlyphs];
            return;
        }
    }

    [self interpretKeyEvents:@[incident]];
}

- (BOOL)performKeyEquivalent:(NSEvent *)incident {
    if (incident.type == NSEventTypeKeyDown &&
        (incident.modifierFlags & NSEventModifierFlagCommand) &&
        !(incident.modifierFlags & NSEventModifierFlagControl)) {
        NSString *glyphBuffer = incident.charactersIgnoringModifiers;
        if ([glyphBuffer isEqualToString:@"="] || [glyphBuffer isEqualToString:@"+"]) {
            [self swellTypeSize:nil];
            return YES;
        }
        if ([glyphBuffer isEqualToString:@"-"]) {
            [self shrinkTypeSize:nil];
            return YES;
        }
        if ([glyphBuffer isEqualToString:@"0"]) {
            [self restoreTypeSize:nil];
            return YES;
        }
    }
    return [super performKeyEquivalent:incident];
}

#pragma mark - NSTextInputClient

- (void)insertText:(id)glyphs replacementRange:(NSRange)ignoredRange {
    NSString *glyphRun = [glyphs isKindOfClass:[NSAttributedString class]]
        ? [(NSAttributedString *)glyphs string]
        : (NSString *)glyphs;
    if (_compositionText) {
        _compositionText = nil;
        [self setNeedsDisplay:YES];
    }
    if (glyphRun.length == 0) return;
    [self glideToNewestBeforeInput];
    [self emitGlyphRun:glyphRun];
}

- (void)setMarkedText:(id)glyphs selectedRange:(NSRange)selectedRange replacementRange:(NSRange)ignoredRange {
    if (glyphs == nil) {
        [self unmarkText];
        return;
    }
    NSAttributedString *traits = nil;
    if ([glyphs isKindOfClass:[NSAttributedString class]]) traits = [(NSAttributedString *)glyphs copy];
    else traits = [[NSAttributedString alloc] initWithString:(NSString *)glyphs];
    if (traits.length == 0) {
        [self unmarkText];
        return;
    }
    _compositionText = traits;
    [self setNeedsDisplay:YES];
}

- (void)unmarkText {
    if (!_compositionText) return;
    _compositionText = nil;
    [self setNeedsDisplay:YES];
}

- (BOOL)hasMarkedText { return _compositionText != nil && _compositionText.length > 0; }

- (NSRange)markedRange {
    if (!self.hasMarkedText) return NSMakeRange(NSNotFound, 0);
    return NSMakeRange(0, _compositionText.length);
}

- (NSRange)selectedRange {
    if (!self.hasMarkedText) return NSMakeRange(NSNotFound, 0);
    return NSMakeRange(_compositionText.length, 0);
}

- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)interval actualRange:(NSRangePointer)exposedRange {
    if (exposedRange) *exposedRange = NSMakeRange(NSNotFound, 0);
    return nil;
}

- (NSArray<NSAttributedStringKey> *)validAttributesForMarkedText {
    return @[];
}

- (NSRect)firstRectForCharacterRange:(NSRange)interval actualRange:(NSRangePointer)exposedRange {
    if (exposedRange) *exposedRange = interval;
    NSWindow *pane = self.window;
    if (!pane) return NSZeroRect;

    int ridge = _mosaic.cursorRidge;
    int column = _mosaic.cursorColumn;
    if (!_mosaic.alternateStageLive) ridge += _mosaic.archiveShift;
    ridge = MAX(0, MIN(_ridges - 1, ridge));
    column = MAX(0, MIN(_stacks - 1, column));

    NSRect quad = NSMakeRect(VesperMarginAbscissa + column * _beadWidth, VesperMarginOrdinate + ridge * _beadHeight, _beadWidth, _beadHeight);
    quad = [self convertRect:quad toView:nil];
    return [pane convertRectToScreen:quad];
}

- (NSUInteger)characterIndexForPoint:(NSPoint)coordinate {
    return 0;
}

- (void)doCommandBySelector:(SEL)commandSelector {
    if (_compositionText) {
        if (commandSelector == @selector(cancelOperation:)) {
            [self unmarkText];
            return;
        }
        NSString *composed = [_compositionText.string copy];
        _compositionText = nil;
        [self setNeedsDisplay:YES];
        if (composed.length > 0) [self emitGlyphRun:composed];
        return;
    }

    if (commandSelector == @selector(insertNewline:) ||
        commandSelector == @selector(insertNewlineIgnoringFieldEditor:)) {
        [self glideToNewestBeforeInput];
        [self emitAsciiLiteral:"\r"];
    } else if (commandSelector == @selector(insertTab:) ||
               commandSelector == @selector(insertTabIgnoringFieldEditor:)) {
        [self glideToNewestBeforeInput];
        [self emitAsciiLiteral:"\t"];
    } else if (commandSelector == @selector(deleteBackward:)) {
        [self glideToNewestBeforeInput];
        const uint8_t deleteByte = 0x7F;
        [self emitOctets:&deleteByte reach:1];
    } else if (commandSelector == @selector(deleteForward:)) {
        [self glideToNewestBeforeInput];
        [self emitAsciiLiteral:"\033[3~"];
    } else if (commandSelector == @selector(moveUp:)) {
        [self glideToNewestBeforeInput]; [self emitArrowFinal:'A' heldFlags:_lastHeldFlags];
    } else if (commandSelector == @selector(moveDown:)) {
        [self glideToNewestBeforeInput]; [self emitArrowFinal:'B' heldFlags:_lastHeldFlags];
    } else if (commandSelector == @selector(moveLeft:)) {
        [self glideToNewestBeforeInput]; [self emitArrowFinal:'D' heldFlags:_lastHeldFlags];
    } else if (commandSelector == @selector(moveRight:)) {
        [self glideToNewestBeforeInput]; [self emitArrowFinal:'C' heldFlags:_lastHeldFlags];
    } else if (commandSelector == @selector(cancelOperation:)) {
        [self glideToNewestBeforeInput];
        [self emitAsciiLiteral:"\033"];
    }
}

#pragma mark - Drawing

- (void)assembleCanvasState:(VesperCanvasState *)canvasState {
    memset(canvasState, 0, sizeof(*canvasState));
    int grandTotal = _mosaic.totalLaneCount;
    int anchorLaneLocal, anchorColumnLocal, focusLaneEdge, focusColumnEdge;
    if ([self readSelectionBounds:&anchorLaneLocal anchorSpoke:&anchorColumnLocal finishLane:&focusLaneEdge finishSpoke:&focusColumnEdge]) {
        canvasState->selectionPresent = YES;
        canvasState->selectionAnchorLane = anchorLaneLocal;
        canvasState->selectionAnchorSpoke = anchorColumnLocal;
        canvasState->selectionFocusLane = focusLaneEdge;
        canvasState->selectionFocusSpoke = focusColumnEdge;
    }

    if (grandTotal <= 0) return;

    BOOL attended = [self isAttended];
    BOOL cursorPermitted = _mosaic.cursorShown && _mosaic.archiveShift == 0 && !_compositionText;
    if (!cursorPermitted) return;

    int ridge = _mosaic.alternateStageLive ? _mosaic.cursorRidge
                                            : _mosaic.cursorRidge + _mosaic.archiveShift;
    if (ridge < 0 || ridge >= _ridges) return;
    int column = _mosaic.cursorColumn;
    int span = 1;

    const VesperRidge *ridgeHandle = [_mosaic ridgeForVisibleLane:ridge];
    if (ridgeHandle && column >= 0 && column < _stacks) {
        if (column > 0 && ridgeHandle->beads[column].span == 0) {
            column = column - 1;
            span = 2;
        } else if (ridgeHandle->beads[column].span == 2) {
            span = 2;
        }
    }
    int laneOrdinal = _mosaic.alternateStageLive ? ridge : [_mosaic ordinalForVisibleLane:ridge];
    canvasState->cursorAttended = attended;
    canvasState->cursorLane = laneOrdinal;
    canvasState->cursorColumn = column;
    canvasState->cursorSpan = span;
}

- (NSDictionary *)decorationsForFinish:(VesperBeadFinish)coat {
    NSMutableDictionary *decorations = [NSMutableDictionary dictionary];
    decorations[NSFontAttributeName] = _typeface;
    CGFloat opacity = (coat.traits & VesperTraitDim) ? 0.55 : 1.0;
    decorations[NSForegroundColorAttributeName] = vesperColorFromRGB(coat.ink, opacity);
    if (coat.traits & VesperTraitBold) {
        // Monaco ships only Regular; a negative stroke width gives a clean
        // synthetic bold while preserving the monospaced advance.
        decorations[NSStrokeWidthAttributeName] = @(-3.0);
        decorations[NSStrokeColorAttributeName] = vesperColorFromRGB(coat.ink, opacity);
    }
    if (coat.traits & VesperTraitSlant) {
        decorations[NSObliquenessAttributeName] = @0.18;
    }
    if (coat.traits & VesperTraitUnderline) {
        decorations[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
        decorations[NSUnderlineColorAttributeName] = vesperColorFromRGB(coat.ink, opacity);
    }
    if (coat.traits & VesperTraitStrike) {
        decorations[NSStrikethroughStyleAttributeName] = @(NSUnderlineStyleSingle);
        decorations[NSStrikethroughColorAttributeName] = vesperColorFromRGB(coat.ink, opacity);
    }
    return decorations;
}

- (void)paintRidge:(const VesperRidge *)ridge
     visibleRidge:(int)entryValues
 ordinalLane:(int)laneOrdinal
   canvasState:(VesperCanvasState *)canvasState
       palette:(const VesperPalette *)palette
     drawSurface:(CGContextRef)graphics {
    if (!ridge) return;

    CGFloat ridgeTop = VesperMarginOrdinate + entryValues * _beadHeight;
    CGFloat glyphTop = ridgeTop + _textDrop;

    // 1. Backgrounds: CoreGraphics fills. Default paper needs no fill because
    //    the view is opaque and already painted with palette->paperDefault.
    int spanStart = -1;
    uint32_t spanTint = 0;
    for (int sweep = 0; sweep <= _stacks; sweep++) {
        uint32_t paper = palette->paperDefault;
        if (sweep < _stacks) {
            VesperBeadFinish coat = vesperResolveBeadFinish(&ridge->beads[sweep], canvasState, palette, laneOrdinal, sweep);
            paper = coat.paper;
        }
        BOOL shouldPaint = (sweep < _stacks) && (paper != palette->paperDefault);
        if (shouldPaint && spanStart >= 0 && paper == spanTint) continue;
        if (spanStart >= 0) {
            CGRect quad = CGRectMake(VesperMarginAbscissa + spanStart * _beadWidth, ridgeTop,
                                     (sweep - spanStart) * _beadWidth, _beadHeight);
            CGContextSetRGBFillColor(graphics,
                                     ((spanTint >> 16) & 0xFF) / 255.0,
                                     ((spanTint >> 8) & 0xFF) / 255.0,
                                     (spanTint & 0xFF) / 255.0, 1.0);
            CGContextFillRect(graphics, quad);
        }
        if (shouldPaint) {
            spanStart = sweep;
            spanTint = paper;
        } else {
            spanStart = -1;
        }
    }

    // 2. Glyphs: AppKit text drawing on the exact cell grid. ASCII cells with
    //    identical style are drawn as one string; non-ASCII / wide cells are
    //    drawn separately so font fallback cannot drift the rest of the run.
    int sweep = 0;
    while (sweep < _stacks) {
        const VesperBead *bead = &ridge->beads[sweep];
        if (bead->span == 0) { sweep++; continue; }

        VesperBeadFinish coat = vesperResolveBeadFinish(bead, canvasState, palette, laneOrdinal, sweep);
        BOOL isPlainBead = (bead->scalar == ' ' && bead->accents[0] == 0 && bead->accents[1] == 0);
        if (coat.hidden || isPlainBead) { sweep++; continue; }

        BOOL narrowAscii = (bead->scalar >= 0x21 && bead->scalar <= 0x7E && bead->span == 1 &&
                      bead->accents[0] == 0 && bead->accents[1] == 0);
        CGFloat abscissa = VesperMarginAbscissa + sweep * _beadWidth;

        if (narrowAscii) {
            int ignite = sweep;
            int finish = sweep + 1;
            while (finish < _stacks) {
                const VesperBead *successor = &ridge->beads[finish];
                if (successor->scalar < 0x21 || successor->scalar > 0x7E || successor->span != 1 ||
                    successor->accents[0] != 0 || successor->accents[1] != 0) break;
                VesperBeadFinish neighborFinish = vesperResolveBeadFinish(successor, canvasState, palette, laneOrdinal, finish);
                if (neighborFinish.hidden || neighborFinish.ink != coat.ink || neighborFinish.traits != coat.traits) break;
                finish++;
            }
            int quantity = finish - ignite;
            char scratchBuffer[1024];
            char *glyphBuffer = scratchBuffer;
            char *heapBuffer = NULL;
            if (quantity + 1 > (int)sizeof(scratchBuffer)) {
                heapBuffer = malloc((size_t)quantity + 1);
                glyphBuffer = heapBuffer;
            }
            if (!glyphBuffer) { sweep = finish; continue; }
            for (int strideStep = 0; strideStep < quantity; strideStep++) glyphBuffer[strideStep] = (char)ridge->beads[ignite + strideStep].scalar;
            glyphBuffer[quantity] = '\0';
            NSString *glyphs = [[NSString alloc] initWithBytes:glyphBuffer
                                                        length:(NSUInteger)quantity
                                                      encoding:NSASCIIStringEncoding];
            free(heapBuffer);
            if (glyphs) {
                NSAttributedString *styledString = [[NSAttributedString alloc] initWithString:glyphs
                                                                         attributes:[self decorationsForFinish:coat]];
                [styledString drawAtPoint:NSMakePoint(abscissa, glyphTop)];
            }
            sweep = finish;
        } else {
            NSMutableString *glyphs = [NSMutableString string];
            vesperAppendScalar(glyphs, bead->scalar);
            vesperAppendScalar(glyphs, bead->accents[0]);
            vesperAppendScalar(glyphs, bead->accents[1]);
            NSAttributedString *styledString = [[NSAttributedString alloc] initWithString:glyphs
                                                                     attributes:[self decorationsForFinish:coat]];
            [styledString drawAtPoint:NSMakePoint(abscissa, glyphTop)];
            sweep++;
        }
    }
}

- (void)drawRect:(NSRect)soiledQuad {
    CGContextRef graphics = NSGraphicsContext.currentContext.CGContext;
    VesperPalette palette = [self activePalette];

    [vesperColorFromRGB(palette.paperDefault, 1.0) setFill];
    NSRectFill(soiledQuad);

    VesperCanvasState canvasState;
    [self assembleCanvasState:&canvasState];

    int leadingIndex = MAX(0, (int)floor((NSMinY(soiledQuad) - VesperMarginOrdinate) / _beadHeight));
    int trailingIndex = MIN(_ridges - 1, (int)ceil((NSMaxY(soiledQuad) - VesperMarginOrdinate) / _beadHeight));

    for (int entryValues = leadingIndex; entryValues <= trailingIndex; entryValues++) {
        const VesperRidge *ridge = [_mosaic ridgeForVisibleLane:entryValues];
        if (!ridge) continue;
        int laneOrdinal = [_mosaic ordinalForVisibleLane:entryValues];
        [self paintRidge:ridge visibleRidge:entryValues ordinalLane:laneOrdinal canvasState:&canvasState palette:&palette drawSurface:graphics];
    }

    // 3. Inactive cursor is an outline; the active cursor was painted as a
    //    solid cell background by vesperResolveBeadFinish.
    if (canvasState.cursorLane >= 0 && !canvasState.cursorAttended) {
        int entryValues = canvasState.cursorLane;
        if (!_mosaic.alternateStageLive) entryValues -= _mosaic.archiveShift;
        if (entryValues >= 0 && entryValues < _ridges) {
            CGRect quad = CGRectMake(VesperMarginAbscissa + canvasState.cursorColumn * _beadWidth,
                                     VesperMarginOrdinate + entryValues * _beadHeight,
                                     canvasState.cursorSpan * _beadWidth, _beadHeight);
            CGContextSetRGBStrokeColor(graphics,
                                       ((palette.inkDefault >> 16) & 0xFF) / 255.0,
                                       ((palette.inkDefault >> 8) & 0xFF) / 255.0,
                                       (palette.inkDefault & 0xFF) / 255.0, 1.0);
            CGContextSetLineWidth(graphics, 1.0);
            CGRect outlineQuad = CGRectInset(quad, 0.5, 0.5);
            CGContextStrokeRect(graphics, outlineQuad);
        }
    }

    // 4. IME pre-edit text, drawn as an overlay at the cursor. It is not
    //    committed to the PTY until insertText: arrives.
    if (self.hasMarkedText) {
        int ridge = _mosaic.cursorRidge;
        if (!_mosaic.alternateStageLive) ridge += _mosaic.archiveShift;
        ridge = MAX(0, MIN(_ridges - 1, ridge));
        int column = MAX(0, MIN(_stacks - 1, _mosaic.cursorColumn));
        CGFloat abscissa = VesperMarginAbscissa + column * _beadWidth;
        CGFloat ordinate = VesperMarginOrdinate + ridge * _beadHeight + _textDrop;

        NSDictionary *decorations = @{
            NSFontAttributeName: _typeface,
            NSForegroundColorAttributeName: vesperColorFromRGB(palette.compositionInk, 1.0),
            NSBackgroundColorAttributeName: vesperColorFromRGB(palette.compositionTint, 1.0),
            NSUnderlineStyleAttributeName: @(NSUnderlineStyleSingle),
        };
        NSAttributedString *preeditGlyphRun = [[NSAttributedString alloc] initWithString:_compositionText.string
                                                                     attributes:decorations];
        [preeditGlyphRun drawAtPoint:NSMakePoint(abscissa, ordinate)];
    }
}

@end
