/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* SSGridView -- spatial grid of settings pages: fixed bands, own vector icons,
 * search dimming, keyboard focus ring and "no results" state (P8-DIFF-3). */
#ifndef EDEN_SS_GRID_VIEW_H
#define EDEN_SS_GRID_VIEW_H

#import <Cocoa/Cocoa.h>
#import "SSTheme.h"

/* One hand-drawn vector silhouette per page (no SF Symbols, no Apple art). */
typedef NS_ENUM(NSInteger, SSIconKind) {
    SSIconKindGeneral = 0, /* graphite cog */
    SSIconKindAppearance,  /* amber brush + drop */
    SSIconKindPrivacy,     /* emerald shield + keyhole */
    SSIconKindDisplays,    /* indigo display + stand */
    SSIconKindSound,       /* coral speaker + waves */
    SSIconKindKeyboard,    /* slate keyboard keys */
    SSIconKindNetwork,     /* jade signal arcs */
    SSIconKindUsers,       /* olive person bust */
    SSIconKindDock,        /* sky dock bar + app tiles */
    SSIconKindBattery,     /* green battery + charge bar */
    SSIconKindDateTime,    /* slate/red analog clock face */
};

/* Shared icon painter (also used by smoke checks for tint sanity). */
void SSDrawSettingsIcon(NSRect iconRect, SSIconKind kind, NSColor *tint);

@interface SSGridTileView : NSView
@property (nonatomic, copy) NSString *paneIdentifier;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, assign) SSIconKind iconKind;
@property (nonatomic, strong) NSColor *iconTint;
@property (nonatomic, assign) BOOL dimmed;  /* search: not a match */
@property (nonatomic, assign) BOOL focused; /* keyboard focus ring */
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
/* EdenOS NSView has no accessibility category: this is our own stored label,
 * shadowing the macOS host category so both SDKs compile and run. */
@property (nonatomic, copy) NSString *accessibilityLabel;
@end

@interface SSGridView : NSView
@property (nonatomic, copy) NSArray<NSString *> *groupTitles;
@property (nonatomic, assign) BOOL showsNoResults;

- (void)addTile:(SSGridTileView *)tile group:(NSUInteger)groupIndex slot:(NSUInteger)slotIndex;
- (NSArray<SSGridTileView *> *)tiles; /* reading order */
- (NSArray<SSGridTileView *> *)tilesInGroup:(NSUInteger)groupIndex;
- (NSUInteger)groupCount;
- (NSUInteger)groupIndexOfTile:(SSGridTileView *)tile;
- (void)setTilesDimmed:(BOOL)dimmed exceptIdentifiers:(NSSet<NSString *> *)matchedIDs;
- (SSGridTileView *)focusedTile;
- (void)clearFocus;
- (void)moveFocusFromTile:(SSGridTileView *)origin
              groupOffset:(NSInteger)groupOffset
                  lateral:(NSInteger)lateralSteps;
- (SSGridTileView *)firstNonDimmedTile;
- (void)layoutTilesForWidth:(CGFloat)width; /* centers the 640pt column */
@end

#endif /* EDEN_SS_GRID_VIEW_H */
