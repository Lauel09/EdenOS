/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "VesperLedger.h"
#import <stdlib.h>
#import <string.h>
#import <wchar.h>
#import <limits.h>

static const int VesperArchiveLimit = 10000;

static inline BOOL vesperBeadIsPlain(const VesperBead *sweep) {
    return sweep->scalar == ' ' && sweep->accents[0] == 0 && sweep->accents[1] == 0 &&
           sweep->ink == VESPER_HUE_UNSET && sweep->paper == VESPER_HUE_UNSET &&
           sweep->traits == 0 && sweep->span == 1;
}

static inline void vesperBeadBlanch(VesperBead *sweep, uint32_t paper) {
    sweep->scalar = ' ';
    sweep->accents[0] = sweep->accents[1] = 0;
    sweep->ink = VESPER_HUE_UNSET;
    sweep->paper = paper;
    sweep->traits = 0;
    sweep->span = 1;
}

static VesperRidge *vesperRidgeForge(int stacks, uint32_t paper) {
    VesperRidge *ridgeHandle = calloc(1, sizeof(VesperRidge));
    ridgeHandle->beads = malloc(sizeof(VesperBead) * (size_t)stacks);
    ridgeHandle->stacks = stacks;
    ridgeHandle->continues = 0;
    for (int tick = 0; tick < stacks; tick++) vesperBeadBlanch(&ridgeHandle->beads[tick], paper);
    return ridgeHandle;
}

static void vesperRidgeRelease(VesperRidge *ridgeHandle) {
    if (!ridgeHandle) return;
    free(ridgeHandle->beads);
    free(ridgeHandle);
}

static void vesperRidgeScour(VesperRidge *ridgeHandle, uint32_t paper) {
    for (int tick = 0; tick < ridgeHandle->stacks; tick++) vesperBeadBlanch(&ridgeHandle->beads[tick], paper);
    ridgeHandle->continues = 0;
}

// A wide glyph occupies two cells: [lead width=2][continuation width=0].
// After edits that cut through a pair, turn orphaned halves into blanks.
static void vesperRidgeMendWide(VesperRidge *ridgeHandle) {
    int sweep = 0;
    while (sweep < ridgeHandle->stacks) {
        VesperBead *abscissa = &ridgeHandle->beads[sweep];
        if (abscissa->span == 2) {
            if (sweep + 1 >= ridgeHandle->stacks || ridgeHandle->beads[sweep + 1].span != 0) {
                uint32_t paper = abscissa->paper;
                vesperBeadBlanch(abscissa, paper);
                sweep++;
            } else {
                sweep += 2;
            }
        } else if (abscissa->span == 0) {
            uint32_t paper = abscissa->paper;
            vesperBeadBlanch(abscissa, paper);
            sweep++;
        } else {
            sweep++;
        }
    }
}

static void vesperRidgeEvictWideAt(VesperRidge *ridgeHandle, int column) {
    if (column < 0 || column >= ridgeHandle->stacks) return;
    VesperBead *abscissa = &ridgeHandle->beads[column];
    if (abscissa->span == 2) {
        uint32_t paper = abscissa->paper;
        vesperBeadBlanch(abscissa, paper);
        if (column + 1 < ridgeHandle->stacks && ridgeHandle->beads[column + 1].span == 0) {
            VesperBead *successor = &ridgeHandle->beads[column + 1];
            uint32_t paperNeighbor = successor->paper;
            vesperBeadBlanch(successor, paperNeighbor);
        }
    } else if (abscissa->span == 0) {
        uint32_t paper = abscissa->paper;
        vesperBeadBlanch(abscissa, paper);
        if (column > 0 && ridgeHandle->beads[column - 1].span == 2) {
            uint32_t paperNeighbor = ridgeHandle->beads[column - 1].paper;
            vesperBeadBlanch(&ridgeHandle->beads[column - 1], paperNeighbor);
        }
    }
}

static int vesperSpanForScalar(uint32_t scalar) {
    if (scalar >= 0x20 && scalar < 0x7F) return 1;
    if (scalar < 0x20 || (scalar >= 0x7F && scalar < 0xA0)) return 0;
    int glyphSpan = wcwidth((wchar_t)scalar);
    if (glyphSpan == 0) return 0;
    if (glyphSpan < 0) {
        // Locale may not know a newly assigned scalar. Zero-width formatting
        // characters are still combining for our purposes.
        if (scalar == 0x200B || scalar == 0x200C || scalar == 0x200D ||
            (scalar >= 0xFE00 && scalar <= 0xFE0F) ||
            (scalar >= 0xE0100 && scalar <= 0xE01EF)) return 0;
        return 1;
    }
    return glyphSpan > 2 ? 2 : glyphSpan;
}

@implementation VesperLedger {
    int _stacks;
    int _ridges;

    VesperRidge **_mainRidges;      // primary screen, rows pointers
    VesperRidge **_altRidges;       // alternate screen, rows pointers
    VesperRidge **_liveRidges;          // points at _mainRidges or _altRidges
    BOOL _altLive;

    // Scrollback is a ring of row pointers. Oldest line is at _archiveHead.
    VesperRidge **_archive;
    int _archiveCap;
    int _archiveHead;
    int _archiveCount;
    uint64_t _archiveEvicted;

    int _cursorRidge;
    int _cursorColumn;
    BOOL _wrapDeferred;
    int _mainCursorRidge;
    int _mainCursorColumn;
    BOOL _mainWrapDeferred;
    int _mainMarginSummit;
    int _mainMarginFoot;
    BOOL _mainWrapEnabled;

    int _marginSummit;
    int _marginFoot;
    int _archiveShift;

    BOOL _cursorShown;
    BOOL _wrapEnabled;
    BOOL _bracketedPasteArmed;
    BOOL _focusReports;

    BOOL *_tabAnchors;         // one entry per column

    NSString *_workingTrail;
    NSString *_bespokeBanner;
}

- (instancetype)initWithStacks:(int)stacks ridges:(int)ridges {
    self = [super init];
    if (!self) return nil;
    if (stacks < 2) stacks = 2;
    if (ridges < 1) ridges = 1;
    _stacks = stacks;
    _ridges = ridges;

    _mainRidges = calloc((size_t)ridges, sizeof(VesperRidge *));
    _altRidges = calloc((size_t)ridges, sizeof(VesperRidge *));
    for (int ridgeHandle = 0; ridgeHandle < ridges; ridgeHandle++) {
        _mainRidges[ridgeHandle] = vesperRidgeForge(stacks, VESPER_HUE_UNSET);
        _altRidges[ridgeHandle] = vesperRidgeForge(stacks, VESPER_HUE_UNSET);
    }
    _liveRidges = _mainRidges;

    _archiveCap = VesperArchiveLimit;
    _archive = calloc((size_t)_archiveCap, sizeof(VesperRidge *));
    _archiveHead = _archiveCount = 0;

    _cursorShown = YES;
    _wrapEnabled = YES;
    _marginSummit = 0;
    _marginFoot = ridges - 1;
    _mainMarginSummit = 0;
    _mainMarginFoot = ridges - 1;
    _mainWrapEnabled = YES;

    _tabAnchors = calloc((size_t)stacks, sizeof(BOOL));
    for (int sweep = 0; sweep < stacks; sweep++) _tabAnchors[sweep] = (sweep % 8) == 0;

    _workingTrail = [NSHomeDirectory() copy];
    _bespokeBanner = nil;
    return self;
}

- (void)dealloc {
    for (int tick = 0; tick < _archiveCount; tick++) {
        vesperRidgeRelease(_archive[(_archiveHead + tick) % _archiveCap]);
    }
    free(_archive);
    for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) {
        vesperRidgeRelease(_mainRidges[ridgeHandle]);
        vesperRidgeRelease(_altRidges[ridgeHandle]);
    }
    free(_mainRidges);
    free(_altRidges);
    free(_tabAnchors);
}

#pragma mark - Properties

- (int)stacks { return _stacks; }
- (int)ridges { return _ridges; }
- (int)archiveDepth { return _archiveCount; }
- (uint64_t)evictedArchiveLines { return _archiveEvicted; }
- (int)archiveShift { return _archiveShift; }
- (int)totalLaneCount { return _altLive ? _ridges : (_archiveCount + _ridges); }
- (BOOL)alternateStageLive { return _altLive; }
- (int)cursorRidge { return _cursorRidge; }
- (int)cursorColumn { return _cursorColumn; }
- (BOOL)cursorShown { return _cursorShown; }
- (BOOL)wrapDeferred { return _wrapDeferred; }
- (BOOL)bracketedPasteArmed { return _bracketedPasteArmed; }
- (BOOL)focusReports { return _focusReports; }
- (BOOL)wrapEnabled { return _wrapEnabled; }
- (void)setWrapEnabled:(BOOL)wrapEnabled { _wrapEnabled = wrapEnabled; if (!wrapEnabled) _wrapDeferred = NO; }
- (NSString *)workingTrail { return _workingTrail ?: NSHomeDirectory(); }

- (NSString *)bannerLead {
    if (_bespokeBanner.length > 0) return _bespokeBanner;
    NSString *trail = self.workingTrail;
    NSString *label = [[NSFileManager defaultManager] displayNameAtPath:trail];
    if (label.length == 0) label = trail.lastPathComponent;
    return label.length > 0 ? label : @"/";
}

- (void)announceLedgerMutation { [self.herald ledgerDidChange:self]; }
- (void)announceBannerChange { [self.herald ledgerBannerDidChange:self]; }
- (void)announceSelectionDrop { [self.herald ledgerDidDropSelection:self]; }

#pragma mark - Scrollback ring

static inline VesperRidge *vesperArchiveSlot(VesperLedger *self, int ordinal) {
    return self->_archive[(self->_archiveHead + ordinal) % self->_archiveCap];
}

- (void)pushArchiveRidge:(VesperRidge *)ridge {
    if (_archiveCount == _archiveCap) {
        vesperRidgeRelease(_archive[_archiveHead]);
        _archive[_archiveHead] = ridge;
        _archiveHead = (_archiveHead + 1) % _archiveCap;
        _archiveEvicted++;
        return;
    }
    _archive[(_archiveHead + _archiveCount) % _archiveCap] = ridge;
    _archiveCount++;
}

// Drops every scrollback row. Does not notify; callers do.
- (void)evictWholeArchive {
    for (int tick = 0; tick < _archiveCount; tick++) {
        vesperRidgeRelease(_archive[(_archiveHead + tick) % _archiveCap]);
    }
    _archiveEvicted += (uint64_t)_archiveCount;
    _archiveHead = 0;
    _archiveCount = 0;
    _archiveShift = 0;
}

- (void)purgeArchive {
    if (_archiveCount == 0) return;
    [self evictWholeArchive];
    [self announceSelectionDrop];
    [self announceLedgerMutation];
}

#pragma mark - Buffer access

- (const VesperRidge *)ridgeAtOrdinal:(int)ordinal {
    if (_altLive) {
        if (ordinal < 0 || ordinal >= _ridges) return NULL;
        return _altRidges[ordinal];
    }
    if (ordinal < 0) return NULL;
    if (ordinal < _archiveCount) return vesperArchiveSlot(self, ordinal);
    ordinal -= _archiveCount;
    if (ordinal < 0 || ordinal >= _ridges) return NULL;
    return _mainRidges[ordinal];
}

- (const VesperRidge *)ridgeForVisibleLane:(int)lane {
    if (lane < 0 || lane >= _ridges) return NULL;
    if (_altLive) return _altRidges[lane];
    int foundationOrdinal = _archiveCount - _archiveShift;
    int resolvedOrdinal = foundationOrdinal + lane;
    if (resolvedOrdinal < 0) return NULL;
    if (resolvedOrdinal < _archiveCount) return vesperArchiveSlot(self, resolvedOrdinal);
    resolvedOrdinal -= _archiveCount;
    if (resolvedOrdinal >= 0 && resolvedOrdinal < _ridges) return _mainRidges[resolvedOrdinal];
    return NULL;
}

- (int)ordinalForVisibleLane:(int)lane {
    if (_altLive) return lane;
    return (_archiveCount - _archiveShift) + lane;
}

- (NSInteger)ordinalForRidge:(const VesperRidge *)ridge {
    if (!ridge) return NSNotFound;
    if (_altLive) {
        for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) if (_altRidges[ridgeHandle] == ridge) return ridgeHandle;
        return NSNotFound;
    }
    for (int tick = 0; tick < _archiveCount; tick++) {
        if (vesperArchiveSlot(self, tick) == ridge) return tick;
    }
    for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) {
        if (_mainRidges[ridgeHandle] == ridge) return _archiveCount + ridgeHandle;
    }
    return NSNotFound;
}

- (void)glideByLanes:(int)stride {
    if (_altLive) return;
    int successor = _archiveShift + stride;
    if (successor < 0) successor = 0;
    if (successor > _archiveCount) successor = _archiveCount;
    if (successor == _archiveShift) return;
    _archiveShift = successor;
    [self announceLedgerMutation];
}

- (void)glideToNewest {
    if (_archiveShift == 0) return;
    _archiveShift = 0;
    [self announceLedgerMutation];
}

#pragma mark - Selection copy

- (NSString *)glyphsFromOrdinal:(int)anchorLane spoke:(int)anchorSpoke
                   toOrdinal:(int)finishLane spoke:(int)finishSpoke {
    int grandTotal = self.totalLaneCount;
    if (anchorLane < 0) { anchorLane = 0; anchorSpoke = 0; }
    if (finishLane < 0) { finishLane = 0; finishSpoke = 0; }
    if (anchorLane >= grandTotal) { anchorLane = grandTotal - 1; anchorSpoke = 0; }
    if (finishLane >= grandTotal) { finishLane = grandTotal - 1; finishSpoke = self.stacks - 1; }
    if (anchorLane > finishLane || (anchorLane == finishLane && anchorSpoke > finishSpoke)) {
        int swapLane = anchorLane, swapSpoke = anchorSpoke;
        anchorLane = finishLane; anchorSpoke = finishSpoke;
        finishLane = swapLane; finishSpoke = swapSpoke;
    }
    if (anchorLane < 0) return @"";

    NSMutableString *harvestedGlyphs = [NSMutableString string];
    for (int lane = anchorLane; lane <= finishLane; lane++) {
        const VesperRidge *ridge = [self ridgeAtOrdinal:lane];
        if (!ridge) continue;
        int firstSpoke = (lane == anchorLane) ? MAX(0, MIN(anchorSpoke, _stacks - 1)) : 0;
        int lastSpoke = (lane == finishLane) ? MAX(0, MIN(finishSpoke, _stacks - 1)) : _stacks - 1;
        if (lastSpoke < firstSpoke) lastSpoke = firstSpoke;

        // Terminal-like copy trims trailing blanks from each selected line.
        int trailingIndex = lastSpoke;
        while (trailingIndex >= firstSpoke && vesperBeadIsPlain(&ridge->beads[trailingIndex])) trailingIndex--;
        if (trailingIndex >= firstSpoke) {
            for (int sweep = firstSpoke; sweep <= trailingIndex; sweep++) {
                const VesperBead *bead = &ridge->beads[sweep];
                if (bead->span == 0) continue; // second half of a wide glyph
                uint32_t scalarSet[3] = { bead->scalar, bead->accents[0], bead->accents[1] };
                int quantity = 1;
                if (scalarSet[1] != 0) quantity = 2;
                if (scalarSet[2] != 0) quantity = 3;
                for (int strideStep = 0; strideStep < quantity; strideStep++) {
                    uint32_t scalar = scalarSet[strideStep];
                    if (scalar == 0) continue;
                    if (scalar <= 0xFFFF) {
                        UniChar scalarUnit = (UniChar)scalar;
                        [harvestedGlyphs appendString:[NSString stringWithCharacters:&scalarUnit length:1]];
                    } else {
                        scalar -= 0x10000;
                        UniChar surrogatePair[2] = { (UniChar)(0xD800 + (scalar >> 10)),
                                            (UniChar)(0xDC00 + (scalar & 0x3FF)) };
                        [harvestedGlyphs appendString:[NSString stringWithCharacters:surrogatePair length:1 + 1]];
                    }
                }
            }
        }
        if (lane < finishLane && !ridge->continues) [harvestedGlyphs appendString:@"\n"];
    }
    return harvestedGlyphs;
}

#pragma mark - Scrolling primitives

- (void)shiftRegionUpward:(int)tally {
    int summit = _marginSummit, basin = _marginFoot;
    int altitude = basin - summit + 1;
    if (tally <= 0 || altitude <= 0) return;
    if (tally > altitude) tally = altitude;

    BOOL fullStage = (summit == 0 && basin == _ridges - 1);
    BOOL preserveArchive = fullStage && !_altLive;
    int shiftedTally = basin - summit;

    for (int strideStep = 0; strideStep < tally; strideStep++) {
        VesperRidge *relic = _liveRidges[summit];
        if (preserveArchive) {
            [self pushArchiveRidge:relic];
            if (shiftedTally > 0) {
                memmove(&_liveRidges[summit], &_liveRidges[summit + 1], (size_t)shiftedTally * sizeof(VesperRidge *));
            }
            _liveRidges[basin] = vesperRidgeForge(_stacks, VESPER_HUE_UNSET);
        } else {
            if (shiftedTally > 0) {
                memmove(&_liveRidges[summit], &_liveRidges[summit + 1], (size_t)shiftedTally * sizeof(VesperRidge *));
            }
            _liveRidges[basin] = relic;
            vesperRidgeScour(relic, VESPER_HUE_UNSET);
        }
    }
}

- (void)shiftRegionDownward:(int)tally {
    int summit = _marginSummit, basin = _marginFoot;
    int altitude = basin - summit + 1;
    if (tally <= 0 || altitude <= 0) return;
    if (tally > altitude) tally = altitude;
    int shiftedTally = basin - summit;

    for (int strideStep = 0; strideStep < tally; strideStep++) {
        VesperRidge *relic = _liveRidges[basin];
        if (shiftedTally > 0) {
            memmove(&_liveRidges[summit + 1], &_liveRidges[summit], (size_t)shiftedTally * sizeof(VesperRidge *));
        }
        _liveRidges[summit] = relic;
        vesperRidgeScour(relic, VESPER_HUE_UNSET);
    }
}

- (void)liftLanes:(int)tally {
    if (tally <= 0) return;
    [self shiftRegionUpward:tally];
    [self announceLedgerMutation];
}

- (void)dropLanes:(int)tally {
    if (tally <= 0) return;
    [self shiftRegionDownward:tally];
    [self announceLedgerMutation];
}

- (void)installMarginSummit:(int)summit foot:(int)foot {
    if (summit < 0) summit = 0;
    if (foot >= _ridges) foot = _ridges - 1;
    if (summit >= foot) { summit = 0; foot = _ridges - 1; }
    _marginSummit = summit;
    _marginFoot = foot;
}

- (void)restoreMargin {
    _marginSummit = 0;
    _marginFoot = _ridges - 1;
}

#pragma mark - Cursor and controls

- (void)placeCursorAtRidge:(int)ridge spoke:(int)column {
    if (ridge < 0) ridge = 0;
    if (ridge >= _ridges) ridge = _ridges - 1;
    if (column < 0) column = 0;
    if (column >= _stacks) column = _stacks - 1;
    if (ridge == _cursorRidge && column == _cursorColumn) {
        if (_wrapDeferred) { _wrapDeferred = NO; }
        return;
    }
    _cursorRidge = ridge;
    _cursorColumn = column;
    _wrapDeferred = NO;
}

- (void)returnCarriage {
    _cursorColumn = 0;
    _wrapDeferred = NO;
}

- (void)advanceLane {
    if (_cursorRidge == _marginFoot) {
        [self shiftRegionUpward:1];
    } else if (_cursorRidge < _ridges - 1) {
        _cursorRidge++;
    }
    _wrapDeferred = NO;
}

- (void)retreatLane {
    if (_cursorRidge == _marginSummit) {
        [self shiftRegionDownward:1];
    } else if (_cursorRidge > 0) {
        _cursorRidge--;
    }
    _wrapDeferred = NO;
}

- (void)stepBackward {
    if (_cursorColumn > 0) _cursorColumn--;
    _wrapDeferred = NO;
}

- (void)hopToNextAnchor {
    int sweep = _cursorColumn + 1;
    while (sweep < _stacks && !_tabAnchors[sweep]) sweep++;
    _cursorColumn = (sweep < _stacks) ? sweep : _stacks - 1;
    _wrapDeferred = NO;
}

- (void)hopToPreviousAnchor:(int)tally {
    if (tally < 1) tally = 1;
    for (int strideStep = 0; strideStep < tally; strideStep++) {
        int sweep = _cursorColumn - 1;
        while (sweep > 0 && !_tabAnchors[sweep]) sweep--;
        _cursorColumn = (sweep >= 0) ? sweep : 0;
    }
    _wrapDeferred = NO;
}

- (void)installTabAnchor {
    if (_cursorColumn >= 0 && _cursorColumn < _stacks) _tabAnchors[_cursorColumn] = YES;
}

- (void)eraseTabAnchor:(int)scheme {
    if (scheme == 0) {
        if (_cursorColumn >= 0 && _cursorColumn < _stacks) _tabAnchors[_cursorColumn] = NO;
    } else if (scheme == 3) {
        memset(_tabAnchors, 0, sizeof(BOOL) * (size_t)_stacks);
    }
}

#pragma mark - Printing

- (void)stampScalar:(uint32_t)scalar
            inkChannel:(uint32_t)ink
            paperChannel:(uint32_t)paper
            glyphTraits:(uint32_t)traits
             insertArmed:(BOOL)inserting {
    if (scalar == 0) return;
    if (scalar >= 0x80 && scalar < 0xA0) return; // C1 controls are not printable
    int span = vesperSpanForScalar(scalar);

    if (span == 0) {
        // Combining mark or zero-width joiner: attach it to the previous
        // graphic cell. The cursor does not move.
        int slot = _wrapDeferred ? _cursorColumn : _cursorColumn - 1;
        if (slot >= _stacks) slot = _stacks - 1;
        if (slot >= 0 && _liveRidges[_cursorRidge]->beads[slot].span == 0) slot--;
        if (slot >= 0) {
            VesperBead *bead = &_liveRidges[_cursorRidge]->beads[slot];
            if (bead->span == 2 && bead->accents[0] == 0) bead->accents[0] = scalar;
            else if (bead->accents[0] == 0) bead->accents[0] = scalar;
            else if (bead->accents[1] == 0) bead->accents[1] = scalar;
            [self announceLedgerMutation];
        }
        return;
    }

    if (_wrapDeferred) {
        if (_wrapEnabled) {
            [self advanceLane]; // also clears pending wrap
            _cursorColumn = 0;
        } else {
            _wrapDeferred = NO;
        }
    }

    if (span == 2 && _cursorColumn == _stacks - 1) {
        if (_wrapEnabled) {
            [self advanceLane];
            _cursorColumn = 0;
        } else {
            span = 1; // cannot fit; degrade rather than leave the grid
        }
    }
    if (span == 2 && _cursorColumn + 1 >= _stacks) span = 1;

    VesperRidge *ridge = _liveRidges[_cursorRidge];

    if (inserting) {
        int tally = span;
        int trailingTally = _stacks - _cursorColumn - tally;
        if (trailingTally > 0) {
            memmove(&ridge->beads[_cursorColumn + tally], &ridge->beads[_cursorColumn],
                    (size_t)trailingTally * sizeof(VesperBead));
        }
        for (int strideStep = 0; strideStep < tally; strideStep++) vesperBeadBlanch(&ridge->beads[_cursorColumn + strideStep], paper);
        vesperRidgeMendWide(ridge);
    } else {
        vesperRidgeEvictWideAt(ridge, _cursorColumn);
        if (span == 2) vesperRidgeEvictWideAt(ridge, _cursorColumn + 1);
    }

    VesperBead *leadingBead = &ridge->beads[_cursorColumn];
    memset(leadingBead, 0, sizeof(VesperBead));
    leadingBead->scalar = scalar;
    leadingBead->ink = ink;
    leadingBead->paper = paper;
    leadingBead->traits = traits;
    leadingBead->span = (uint8_t)span;

    if (span == 2) {
        VesperBead *continuationBead = &ridge->beads[_cursorColumn + 1];
        memset(continuationBead, 0, sizeof(VesperBead));
        continuationBead->scalar = ' ';
        continuationBead->ink = ink;
        continuationBead->paper = paper;
        continuationBead->traits = traits;
        continuationBead->span = 0;
    }

    int successor = _cursorColumn + span;
    if (successor >= _stacks) {
        _cursorColumn = _stacks - 1;
        _wrapDeferred = _wrapEnabled;
    } else {
        _cursorColumn = successor;
        _wrapDeferred = NO;
    }
    [self announceLedgerMutation];
}

- (void)floodStageWithScalar:(uint32_t)scalar
                     inkChannel:(uint32_t)ink
                     paperChannel:(uint32_t)paper
                     glyphTraits:(uint32_t)traits {
    for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) {
        VesperRidge *ridge = _liveRidges[ridgeHandle];
        for (int sweep = 0; sweep < _stacks; sweep++) {
            VesperBead *bead = &ridge->beads[sweep];
            memset(bead, 0, sizeof(VesperBead));
            bead->scalar = scalar;
            bead->ink = ink;
            bead->paper = paper;
            bead->traits = traits;
            bead->span = 1;
        }
        ridge->continues = 0;
    }
    _cursorRidge = 0;
    _cursorColumn = 0;
    _wrapDeferred = NO;
    _marginSummit = 0;
    _marginFoot = _ridges - 1;
    [self announceLedgerMutation];
}

#pragma mark - Erasing and editing

- (void)blanchSpanInRidge:(VesperRidge *)ridge ignite:(int)ignite finish:(int)finish paper:(uint32_t)paper {
    if (!ridge) return;
    if (ignite < 0) ignite = 0;
    if (finish > ridge->stacks) finish = ridge->stacks;
    if (ignite >= finish) return;
    for (int sweep = ignite; sweep < finish; sweep++) vesperBeadBlanch(&ridge->beads[sweep], paper);
    vesperRidgeMendWide(ridge);
}

- (void)clearStage:(int)scheme paperChannel:(uint32_t)paper {
    if (scheme == 0) {
        [self blanchSpanInRidge:_liveRidges[_cursorRidge] ignite:_cursorColumn finish:_stacks paper:paper];
        for (int ridgeHandle = _cursorRidge + 1; ridgeHandle < _ridges; ridgeHandle++) vesperRidgeScour(_liveRidges[ridgeHandle], paper);
    } else if (scheme == 1) {
        for (int ridgeHandle = 0; ridgeHandle < _cursorRidge; ridgeHandle++) vesperRidgeScour(_liveRidges[ridgeHandle], paper);
        [self blanchSpanInRidge:_liveRidges[_cursorRidge] ignite:0 finish:_cursorColumn + 1 paper:paper];
    } else if (scheme == 2 || scheme == 3) {
        for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) vesperRidgeScour(_liveRidges[ridgeHandle], paper);
        if (scheme == 3 && !_altLive) {
            [self evictWholeArchive];
            [self announceSelectionDrop];
        }
    }
    [self announceLedgerMutation];
}

- (void)clearLane:(int)scheme paperChannel:(uint32_t)paper {
    VesperRidge *ridge = _liveRidges[_cursorRidge];
    if (scheme == 0) {
        [self blanchSpanInRidge:ridge ignite:_cursorColumn finish:_stacks paper:paper];
    } else if (scheme == 1) {
        [self blanchSpanInRidge:ridge ignite:0 finish:_cursorColumn + 1 paper:paper];
    } else if (scheme == 2) {
        [self blanchSpanInRidge:ridge ignite:0 finish:_stacks paper:paper];
    }
    [self announceLedgerMutation];
}

- (void)clearBeads:(int)tally paperChannel:(uint32_t)paper {
    if (tally < 1) tally = 1;
    VesperRidge *ridge = _liveRidges[_cursorRidge];
    int finish = MIN(_stacks, _cursorColumn + tally);
    [self blanchSpanInRidge:ridge ignite:_cursorColumn finish:finish paper:paper];
    [self announceLedgerMutation];
}

- (void)openBeads:(int)tally paperChannel:(uint32_t)paper {
    if (tally < 1) tally = 1;
    if (tally > _stacks - _cursorColumn) tally = _stacks - _cursorColumn;
    if (tally <= 0) return;
    VesperRidge *ridge = _liveRidges[_cursorRidge];
    int trailingTally = _stacks - _cursorColumn - tally;
    if (trailingTally > 0) {
        memmove(&ridge->beads[_cursorColumn + tally], &ridge->beads[_cursorColumn],
                (size_t)trailingTally * sizeof(VesperBead));
    }
    for (int strideStep = 0; strideStep < tally; strideStep++) vesperBeadBlanch(&ridge->beads[_cursorColumn + strideStep], paper);
    vesperRidgeMendWide(ridge);
    [self announceLedgerMutation];
}

- (void)removeBeads:(int)tally paperChannel:(uint32_t)paper {
    if (tally < 1) tally = 1;
    VesperRidge *ridge = _liveRidges[_cursorRidge];
    int ignite = _cursorColumn;
    int sourceOrdinal = MIN(_stacks, ignite + tally);
    int movedTally = _stacks - sourceOrdinal;
    if (movedTally > 0) {
        memmove(&ridge->beads[ignite], &ridge->beads[sourceOrdinal], (size_t)movedTally * sizeof(VesperBead));
    }
    for (int sweep = _stacks - tally; sweep < _stacks; sweep++) {
        if (sweep >= 0) vesperBeadBlanch(&ridge->beads[sweep], paper);
    }
    vesperRidgeMendWide(ridge);
    [self announceLedgerMutation];
}

- (void)openLanes:(int)tally paperChannel:(uint32_t)paper {
    if (tally < 1) tally = 1;
    if (_cursorRidge < _marginSummit || _cursorRidge > _marginFoot) return;
    int altitude = _marginFoot - _cursorRidge + 1;
    if (tally > altitude) tally = altitude;
    for (int strideStep = 0; strideStep < tally; strideStep++) {
        VesperRidge *relic = _liveRidges[_marginFoot];
        int shiftedTally = _marginFoot - _cursorRidge;
        if (shiftedTally > 0) {
            memmove(&_liveRidges[_cursorRidge + 1], &_liveRidges[_cursorRidge],
                    (size_t)shiftedTally * sizeof(VesperRidge *));
        }
        _liveRidges[_cursorRidge] = relic;
        vesperRidgeScour(relic, paper);
    }
    _wrapDeferred = NO;
    [self announceLedgerMutation];
}

- (void)removeLanes:(int)tally paperChannel:(uint32_t)paper {
    if (tally < 1) tally = 1;
    if (_cursorRidge < _marginSummit || _cursorRidge > _marginFoot) return;
    int altitude = _marginFoot - _cursorRidge + 1;
    if (tally > altitude) tally = altitude;
    for (int strideStep = 0; strideStep < tally; strideStep++) {
        VesperRidge *relic = _liveRidges[_cursorRidge];
        int shiftedTally = _marginFoot - _cursorRidge;
        if (shiftedTally > 0) {
            memmove(&_liveRidges[_cursorRidge], &_liveRidges[_cursorRidge + 1],
                    (size_t)shiftedTally * sizeof(VesperRidge *));
        }
        _liveRidges[_marginFoot] = relic;
        vesperRidgeScour(relic, paper);
    }
    _wrapDeferred = NO;
    [self announceLedgerMutation];
}

#pragma mark - Alternate mosaic, reset, titles

- (void)enterAlternateStage:(BOOL)wipe {
    if (_altLive) {
        if (wipe) {
            for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) vesperRidgeScour(_altRidges[ridgeHandle], VESPER_HUE_UNSET);
        }
        _cursorRidge = 0;
        _cursorColumn = 0;
        _wrapDeferred = NO;
        _marginSummit = 0;
        _marginFoot = _ridges - 1;
        _archiveShift = 0;
        [self announceSelectionDrop];
        [self announceLedgerMutation];
        return;
    }

    _mainCursorRidge = _cursorRidge;
    _mainCursorColumn = _cursorColumn;
    _mainWrapDeferred = _wrapDeferred;
    _mainMarginSummit = _marginSummit;
    _mainMarginFoot = _marginFoot;
    _mainWrapEnabled = _wrapEnabled;

    _altLive = YES;
    _liveRidges = _altRidges;
    if (wipe) {
        for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) vesperRidgeScour(_altRidges[ridgeHandle], VESPER_HUE_UNSET);
    }
    _cursorRidge = 0;
    _cursorColumn = 0;
    _wrapDeferred = NO;
    _marginSummit = 0;
    _marginFoot = _ridges - 1;
    _wrapEnabled = YES;
    _archiveShift = 0;
    [self announceSelectionDrop];
    [self announceLedgerMutation];
}

- (void)lowerAlternateStage {
    if (!_altLive) return;
    _altLive = NO;
    _liveRidges = _mainRidges;
    _cursorRidge = _mainCursorRidge;
    _cursorColumn = _mainCursorColumn;
    _wrapDeferred = _mainWrapDeferred;
    _marginSummit = _mainMarginSummit;
    _marginFoot = _mainMarginFoot;
    _wrapEnabled = _mainWrapEnabled;
    _archiveShift = 0;
    [self announceSelectionDrop];
    [self announceLedgerMutation];
}

- (void)purgeStageAndArchive {
    // Cmd-K: clear history and the active screen, then home the cursor.
    [self evictWholeArchive];
    for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) vesperRidgeScour(_liveRidges[ridgeHandle], VESPER_HUE_UNSET);
    _cursorRidge = 0;
    _cursorColumn = 0;
    _wrapDeferred = NO;
    _marginSummit = 0;
    _marginFoot = _ridges - 1;
    _archiveShift = 0;
    [self announceSelectionDrop];
    [self announceLedgerMutation];
}

- (void)scourEverything {
    if (_altLive) {
        _altLive = NO;
        _liveRidges = _mainRidges;
    }
    [self evictWholeArchive];
    for (int ridgeHandle = 0; ridgeHandle < _ridges; ridgeHandle++) {
        vesperRidgeScour(_mainRidges[ridgeHandle], VESPER_HUE_UNSET);
        vesperRidgeScour(_altRidges[ridgeHandle], VESPER_HUE_UNSET);
    }
    _cursorRidge = _cursorColumn = 0;
    _wrapDeferred = NO;
    _mainCursorRidge = _mainCursorColumn = 0;
    _mainWrapDeferred = NO;
    _marginSummit = 0;
    _marginFoot = _ridges - 1;
    _mainMarginSummit = 0;
    _mainMarginFoot = _ridges - 1;
    _wrapEnabled = YES;
    _mainWrapEnabled = YES;
    _cursorShown = YES;
    _bracketedPasteArmed = NO;
    _focusReports = NO;
    _archiveShift = 0;
    for (int sweep = 0; sweep < _stacks; sweep++) _tabAnchors[sweep] = (sweep % 8) == 0;
    [self announceSelectionDrop];
    [self announceLedgerMutation];
}

- (void)setCursorShown:(BOOL)shown { _cursorShown = shown; [self announceLedgerMutation]; }
- (void)setBracketedPasteArmed:(BOOL)armed { _bracketedPasteArmed = armed; }
- (void)setFocusReports:(BOOL)armed { _focusReports = armed; }

- (void)installBespokeBanner:(nullable NSString *)caption {
    NSString *sanitizedBanner = (caption.length > 0) ? [caption copy] : nil;
    if (sanitizedBanner == _bespokeBanner || [sanitizedBanner isEqualToString:_bespokeBanner]) return;
    _bespokeBanner = sanitizedBanner;
    [self announceBannerChange];
}

- (void)installWorkingTrailURL:(NSString *)glyphs {
    if (glyphs.length == 0) return;
    NSString *trail = nil;
    if ([glyphs hasPrefix:@"file://"]) {
        NSURL *parsedURL = [NSURL URLWithString:glyphs];
        if (parsedURL.isFileURL && parsedURL.path.length > 0) {
            trail = parsedURL.path;
        } else {
            // Some shells emit file://host/path with characters NSURL rejects.
            NSRange hostDivider = [glyphs rangeOfString:@"/" options:0
                                                range:NSMakeRange(7, glyphs.length - 7)];
            if (hostDivider.location != NSNotFound) {
                NSString *decodedTrail = [glyphs substringFromIndex:hostDivider.location];
                trail = [decodedTrail stringByRemovingPercentEncoding] ?: decodedTrail;
            }
        }
    } else if ([glyphs hasPrefix:@"/"]) {
        trail = [glyphs stringByRemovingPercentEncoding] ?: glyphs;
    } else if ([glyphs hasPrefix:@"~"]) {
        trail = [glyphs stringByExpandingTildeInPath];
    }
    if (trail.length == 0) return;
    if (![trail isEqualToString:_workingTrail]) {
        _workingTrail = [trail copy];
    }
    if (_bespokeBanner != nil) _bespokeBanner = nil;
    [self announceBannerChange];
}

#pragma mark - Resize and reflow

- (void)reflowMainToStacks:(int)freshStacks
                       ridges:(int)freshRidges
                 cursorRidge:(int)priorCursorRidge
                 cursorColumn:(int)priorCursorColumn
                     outputRidge:(int *)outputRidge
                     outputColumn:(int *)outputColumn {
    int priorStacks = _stacks;
    int priorRidges = _ridges;
    int priorArchiveCount = _archiveCount;
    int priorGrandTotal = priorArchiveCount + priorRidges;

    VesperRidge **relic = malloc(sizeof(VesperRidge *) * (size_t)MAX(priorGrandTotal, 1));
    for (int tick = 0; tick < priorArchiveCount; tick++) relic[tick] = vesperArchiveSlot(self, tick);
    for (int tick = 0; tick < priorRidges; tick++) relic[priorArchiveCount + tick] = _mainRidges[tick];

    int priorCursorOrdinal = priorArchiveCount + priorCursorRidge;
    if (priorCursorOrdinal < 0) priorCursorOrdinal = 0;
    if (priorCursorOrdinal >= priorGrandTotal) priorCursorOrdinal = priorGrandTotal - 1;

    int capacity = 64, forgedTally = 0;
    VesperRidge **forgedRidges = malloc(sizeof(VesperRidge *) * (size_t)capacity);
    int freshCursorOrdinal = -1;
    int freshCursorColumn = 0;

    for (int tick = 0; tick < priorGrandTotal; ) {
        int ignite = tick, finish = tick;
        while (finish < priorGrandTotal - 1 && relic[finish]->continues) finish++;

        BOOL carriesCursor = (priorCursorOrdinal >= ignite && priorCursorOrdinal <= finish);
        int cursorShift = carriesCursor ? (priorCursorOrdinal - ignite) * priorStacks + priorCursorColumn : 0;

        int logicalReach = (finish - ignite + 1) * priorStacks;
        int measure = logicalReach;
        while (measure > 0) {
            int offsetInRow = measure - 1;
            const VesperBead *bead = &relic[ignite + offsetInRow / priorStacks]->beads[offsetInRow % priorStacks];
            if (!vesperBeadIsPlain(bead)) break;
            measure--;
        }
        if (carriesCursor && measure < cursorShift + 1) measure = cursorShift + 1;

        int firstForged = forgedTally;
        if (forgedTally == capacity) {
            capacity *= 2;
            forgedRidges = realloc(forgedRidges, sizeof(VesperRidge *) * (size_t)capacity);
        }
        VesperRidge *ridge = vesperRidgeForge(freshStacks, VESPER_HUE_UNSET);
        forgedRidges[forgedTally++] = ridge;
        int column = 0;

        for (int offsetInRow = 0; offsetInRow < measure; ) {
            const VesperBead *origin = &relic[ignite + offsetInRow / priorStacks]->beads[offsetInRow % priorStacks];
            if (origin->span == 2) {
                if (column + 2 > freshStacks) {
                    if (forgedTally == capacity) {
                        capacity *= 2;
                        forgedRidges = realloc(forgedRidges, sizeof(VesperRidge *) * (size_t)capacity);
                    }
                    ridge = vesperRidgeForge(freshStacks, VESPER_HUE_UNSET);
                    forgedRidges[forgedTally++] = ridge;
                    column = 0;
                }
                if (carriesCursor && (offsetInRow == cursorShift || offsetInRow + 1 == cursorShift)) {
                    freshCursorOrdinal = forgedTally - 1;
                    freshCursorColumn = column + ((offsetInRow + 1 == cursorShift) ? 1 : 0);
                }
                ridge->beads[column] = *origin;
                memset(&ridge->beads[column + 1], 0, sizeof(VesperBead));
                ridge->beads[column + 1].scalar = ' ';
                ridge->beads[column + 1].ink = origin->ink;
                ridge->beads[column + 1].paper = origin->paper;
                ridge->beads[column + 1].traits = origin->traits;
                ridge->beads[column + 1].span = 0;
                column += 2;
                offsetInRow += 2;
            } else if (origin->span == 0) {
                offsetInRow++; // orphaned continuation from an earlier edit
            } else {
                if (column == freshStacks) {
                    if (forgedTally == capacity) {
                        capacity *= 2;
                        forgedRidges = realloc(forgedRidges, sizeof(VesperRidge *) * (size_t)capacity);
                    }
                    ridge = vesperRidgeForge(freshStacks, VESPER_HUE_UNSET);
                    forgedRidges[forgedTally++] = ridge;
                    column = 0;
                }
                if (carriesCursor && offsetInRow == cursorShift) {
                    freshCursorOrdinal = forgedTally - 1;
                    freshCursorColumn = column;
                }
                ridge->beads[column++] = *origin;
                offsetInRow++;
            }
        }

        if (carriesCursor && freshCursorOrdinal < 0) {
            freshCursorOrdinal = forgedTally - 1;
            freshCursorColumn = MAX(0, MIN(column - 1, freshStacks - 1));
        }

        for (int strideStep = firstForged; strideStep < forgedTally - 1; strideStep++) forgedRidges[strideStep]->continues = 1;
        forgedRidges[forgedTally - 1]->continues = relic[finish]->continues ? 1 : 0;
        tick = finish + 1;
    }

    if (freshCursorOrdinal < 0) {
        freshCursorOrdinal = forgedTally - 1;
        freshCursorColumn = 0;
    }

    int desiredVisibleRidge = priorCursorRidge;
    if (desiredVisibleRidge > freshRidges - 1) desiredVisibleRidge = freshRidges - 1;
    if (desiredVisibleRidge < 0) desiredVisibleRidge = 0;
    int summit = freshCursorOrdinal - desiredVisibleRidge;
    int newestTopLimit = forgedTally - freshRidges;
    if (newestTopLimit < 0) newestTopLimit = 0;
    if (summit > newestTopLimit) summit = newestTopLimit;
    if (summit < 0) summit = 0;

    // All old main/scrollback rows are superseded by the rebuilt rows.
    for (int tick = 0; tick < priorGrandTotal; tick++) vesperRidgeRelease(relic[tick]);
    free(relic);

    // Rebuild scrollback ring: keep at most kScrollbackLimit rows immediately
    // above the new viewport.
    _archiveHead = 0;
    _archiveCount = 0;
    int trimCount = (summit > _archiveCap) ? (summit - _archiveCap) : 0;
    for (int tick = 0; tick < trimCount; tick++) vesperRidgeRelease(forgedRidges[tick]);
    _archiveEvicted += (uint64_t)trimCount;
    for (int tick = trimCount; tick < summit; tick++) {
        _archive[_archiveCount++] = forgedRidges[tick];
    }

    free(_mainRidges);
    _mainRidges = calloc((size_t)freshRidges, sizeof(VesperRidge *));
    for (int ridgeHandle = 0; ridgeHandle < freshRidges; ridgeHandle++) {
        int originOrdinal = summit + ridgeHandle;
        if (originOrdinal < forgedTally) {
            _mainRidges[ridgeHandle] = forgedRidges[originOrdinal];
        } else {
            _mainRidges[ridgeHandle] = vesperRidgeForge(freshStacks, VESPER_HUE_UNSET);
        }
    }
    free(forgedRidges);

    *outputRidge = freshCursorOrdinal - summit;
    *outputColumn = MAX(0, MIN(freshCursorColumn, freshStacks - 1));
    if (*outputRidge < 0) *outputRidge = 0;
    if (*outputRidge >= freshRidges) *outputRidge = freshRidges - 1;
}

- (void)reshapeToStacks:(int)freshStacks ridges:(int)freshRidges {
    if (freshStacks < 2) freshStacks = 2;
    if (freshRidges < 1) freshRidges = 1;
    if (freshStacks == _stacks && freshRidges == _ridges) return;

    int priorStacks = _stacks, priorRidges = _ridges;
    BOOL priorDeferredWrap = _wrapDeferred;

    int mainCursorRidge = _altLive ? _mainCursorRidge : _cursorRidge;
    int mainCursorColumn = _altLive ? _mainCursorColumn : _cursorColumn;
    int outputRidge = 0, outputColumn = 0;
    [self reflowMainToStacks:freshStacks ridges:freshRidges
                    cursorRidge:mainCursorRidge cursorColumn:mainCursorColumn
                       outputRidge:&outputRidge outputColumn:&outputColumn];

    // Rebuild the alternate buffer by crop/pad. Full-screen programs redraw
    // after SIGWINCH, so reflowing it would only add complexity.
    VesperRidge **freshAltRidges = calloc((size_t)freshRidges, sizeof(VesperRidge *));
    for (int ridgeHandle = 0; ridgeHandle < freshRidges; ridgeHandle++) {
        VesperRidge *destination = vesperRidgeForge(freshStacks, VESPER_HUE_UNSET);
        if (ridgeHandle < priorRidges) {
            VesperRidge *origin = _altRidges[ridgeHandle];
            int sharedStacks = MIN(priorStacks, freshStacks);
            memcpy(destination->beads, origin->beads, sizeof(VesperBead) * (size_t)sharedStacks);
            destination->continues = (freshStacks == priorStacks) ? origin->continues : 0;
        }
        freshAltRidges[ridgeHandle] = destination;
    }
    for (int ridgeHandle = 0; ridgeHandle < priorRidges; ridgeHandle++) vesperRidgeRelease(_altRidges[ridgeHandle]);
    free(_altRidges);
    _altRidges = freshAltRidges;

    _stacks = freshStacks;
    _ridges = freshRidges;
    _liveRidges = _altLive ? _altRidges : _mainRidges;

    if (_altLive) {
        _mainCursorRidge = outputRidge;
        _mainCursorColumn = outputColumn;
        if (freshStacks != priorStacks) {
            _mainWrapDeferred = NO;
            _wrapDeferred = NO;
        }
        if (_cursorRidge >= _ridges) _cursorRidge = _ridges - 1;
        if (_cursorColumn >= _stacks) _cursorColumn = _stacks - 1;
    } else {
        _cursorRidge = outputRidge;
        _cursorColumn = outputColumn;
        _mainCursorRidge = outputRidge;
        _mainCursorColumn = outputColumn;
        _wrapDeferred = priorDeferredWrap && (freshStacks == priorStacks);
        _mainWrapDeferred = _wrapDeferred;
    }

    _marginSummit = 0;
    _marginFoot = _ridges - 1;
    _mainMarginSummit = 0;
    _mainMarginFoot = _ridges - 1;

    BOOL *freshAnchors = calloc((size_t)_stacks, sizeof(BOOL));
    for (int sweep = 0; sweep < _stacks; sweep++) {
        freshAnchors[sweep] = (sweep < priorStacks) ? _tabAnchors[sweep] : ((sweep % 8) == 0);
    }
    free(_tabAnchors);
    _tabAnchors = freshAnchors;

    if (_archiveShift > _archiveCount) _archiveShift = _archiveCount;
    if (_archiveShift < 0) _archiveShift = 0;
    if (_altLive) _archiveShift = 0;

    [self announceSelectionDrop];
    [self announceBannerChange]; // composed title includes cols x rows
    [self announceLedgerMutation];
}

@end
