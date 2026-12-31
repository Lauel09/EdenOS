/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

// A colour is packed as 0x00RRGGBB. VESPER_HUE_UNSET means "use the profile's
// default foreground/background"; the renderer resolves it.
#define VESPER_HUE_UNSET UINT32_MAX

typedef NS_OPTIONS(uint32_t, VesperGlyphTrait) {
    VesperTraitBold      = 1u << 0,
    VesperTraitDim       = 1u << 1,
    VesperTraitSlant    = 1u << 2,
    VesperTraitUnderline = 1u << 3,
    VesperTraitBlink     = 1u << 4,
    VesperTraitInverse   = 1u << 5,
    VesperTraitVeil = 1u << 6,
    VesperTraitStrike    = 1u << 7,
};

// One character cell. Terminal.app stores run-length encoded UTF-8 plus
// TTAttributedString attribute runs; this clone deliberately uses the simpler
// classic cell model so the screen is easy to reason about and copy/reflow.
typedef struct {
    uint32_t scalar;        // Unicode scalar. Blank cells use U+0020.
    uint32_t accents[2];   // up to two combining scalars attached to this cell
    uint32_t ink;        // 0xRRGGBB or VESPER_HUE_UNSET
    uint32_t paper;        // 0xRRGGBB or VESPER_HUE_UNSET
    uint32_t traits;      // VesperGlyphTrait bitmask
    uint8_t span;      // 1 = narrow, 2 = wide lead cell, 0 = wide continuation
} VesperBead;

typedef struct {
    VesperBead *beads;
    int stacks;
    uint8_t continues;    // 1 when this row soft-wraps into the next row
} VesperRidge;

@class VesperLedger;

@protocol VesperLedgerHerald <NSObject>
- (void)ledgerDidChange:(VesperLedger *)mosaic;
- (void)ledgerBannerDidChange:(VesperLedger *)mosaic;
- (void)ledgerDidDropSelection:(VesperLedger *)mosaic;
@end

@interface VesperLedger : NSObject

@property (nonatomic, weak, nullable) id<VesperLedgerHerald> herald;

@property (nonatomic, readonly) int stacks;
@property (nonatomic, readonly) int ridges;
@property (nonatomic, readonly) int archiveDepth;
@property (nonatomic, readonly) uint64_t evictedArchiveLines;
@property (nonatomic, readonly) int archiveShift;
@property (nonatomic, readonly) int totalLaneCount;
@property (nonatomic, readonly) BOOL alternateStageLive;

@property (nonatomic, readonly) int cursorRidge;
@property (nonatomic, readonly) int cursorColumn;
@property (nonatomic, readonly) BOOL cursorShown;
@property (nonatomic, readonly) BOOL wrapDeferred;
@property (nonatomic, readonly) BOOL bracketedPasteArmed;
@property (nonatomic, readonly) BOOL focusReports;
@property (nonatomic, assign) BOOL wrapEnabled;

// Title information recovered from OSC 7 (working directory) and OSC 0/2.
@property (nonatomic, readonly, copy) NSString *workingTrail;
@property (nonatomic, readonly, copy) NSString *bannerLead;

- (instancetype)initWithStacks:(int)stacks ridges:(int)ridges NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

// Resize: primary buffer reflows soft-wrapped lines; alternate buffer is
// cropped/padded. Emulator owns cursor/mode restoration around this call.
- (void)reshapeToStacks:(int)stacks ridges:(int)ridges;

// Buffer access for the renderer. `line` is 0 (top visible row) to rows-1.
- (const VesperRidge *)ridgeForVisibleLane:(int)lane;
- (int)ordinalForVisibleLane:(int)lane;
- (NSInteger)ordinalForRidge:(const VesperRidge *)ridge;
- (const VesperRidge *)ridgeAtOrdinal:(int)ordinal;

- (void)glideByLanes:(int)stride;
- (void)glideToNewest;

// Selection copy: inclusive cell rectangle from start to end in absolute
// buffer coordinates, where 0 is the oldest scrollback line.
- (NSString *)glyphsFromOrdinal:(int)anchorLane
                            spoke:(int)anchorSpoke
                    toOrdinal:(int)finishLane
                            spoke:(int)finishSpoke;

// ---- Primitives used by VesperOracle --------------------------------
- (void)placeCursorAtRidge:(int)ridge spoke:(int)column;
- (void)stampScalar:(uint32_t)scalar
            inkChannel:(uint32_t)ink
            paperChannel:(uint32_t)paper
            glyphTraits:(uint32_t)traits
             insertArmed:(BOOL)inserting;
- (void)returnCarriage;
- (void)advanceLane;
- (void)retreatLane;
- (void)stepBackward;
- (void)hopToNextAnchor;
- (void)hopToPreviousAnchor:(int)tally;
- (void)installTabAnchor;
- (void)eraseTabAnchor:(int)scheme;

- (void)clearStage:(int)scheme paperChannel:(uint32_t)paper;
- (void)clearLane:(int)scheme paperChannel:(uint32_t)paper;
- (void)clearBeads:(int)tally paperChannel:(uint32_t)paper;
- (void)openBeads:(int)tally paperChannel:(uint32_t)paper;
- (void)removeBeads:(int)tally paperChannel:(uint32_t)paper;
- (void)openLanes:(int)tally paperChannel:(uint32_t)paper;
- (void)removeLanes:(int)tally paperChannel:(uint32_t)paper;
- (void)liftLanes:(int)tally;
- (void)dropLanes:(int)tally;
- (void)installMarginSummit:(int)summit foot:(int)foot;
- (void)restoreMargin;
- (void)floodStageWithScalar:(uint32_t)scalar
                     inkChannel:(uint32_t)ink
                     paperChannel:(uint32_t)paper
                     glyphTraits:(uint32_t)traits;

- (void)enterAlternateStage:(BOOL)wipe;
- (void)lowerAlternateStage;
- (void)purgeArchive;
- (void)purgeStageAndArchive;
- (void)setCursorShown:(BOOL)shown;
- (void)setBracketedPasteArmed:(BOOL)armed;
- (void)setFocusReports:(BOOL)armed;
- (void)installBespokeBanner:(nullable NSString *)caption;
- (void)installWorkingTrailURL:(NSString *)trailAddress;
- (void)scourEverything;

@end

NS_ASSUME_NONNULL_END
