/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "VesperOracle.h"
#import <stdlib.h>
#import <string.h>

typedef NS_ENUM(uint8_t, VesperParserPhase) {
    VesperPhaseGround = 0,
    VesperPhaseEscape,
    VesperPhaseEscapeIntermediate,
    VesperPhaseCharset,
    VesperPhaseCSIEntry,
    VesperPhaseCSIParam,
    VesperPhaseCSIIntermediate,
    VesperPhaseCSIIgnore,
    VesperPhaseOSC,
    VesperPhaseOSCEscape,
    VesperPhaseStringIgnore,
    VesperPhaseStringIgnoreEscape,
};

typedef struct {
    int entryValues[8];       // v[0] is the parameter; v[1..] are colon subparameters
    uint8_t quantity;      // number of valid entries, at least 1 for a live param
} VesperArgument;

typedef struct {
    int ridge;
    int column;
    uint32_t ink;
    uint32_t paper;
    uint32_t traits;
    BOOL originBound;
    BOOL insertArmed;
    char charsetZero;
    char charsetOne;
    int charsetLive;
} VesperCursorRelic;

typedef struct {
    uint32_t ink;
    uint32_t paper;
    uint32_t traits;
    BOOL originBound;
    BOOL insertArmed;
    BOOL cursorApplication;
    BOOL keypadApplication;
    BOOL lineFeedNewline;
    int charsetZero;
    int charsetOne;
    int charsetLive;
    int marginSummit;
    int marginFoot;
    uint32_t lastScalar;
} VesperAlternateRelic;

// Palette = macOS Terminal "Clear Light" ANSI colours, which stay legible
// against the classic white background.
static const uint32_t VesperPaletteSeeds[16] = {
    0x2D3840, 0xB45648, 0x6CAA71, 0xC4AC62, 0x5685A8, 0xAD64BE, 0x69C6C9, 0xC1C8CC,
    0x506573, 0xDF6C5A, 0x79BE7E, 0xE5C872, 0x49A2E1, 0xD389E5, 0x77E1E5, 0xD8E1E7,
};

static uint32_t vesperPaletteFromIndex(int slot) {
    if (slot < 0) slot = 0;
    if (slot > 255) slot = 255;
    if (slot < 16) return VesperPaletteSeeds[slot];
    if (slot < 232) {
        static const int paletteStep[6] = {0, 95, 135, 175, 215, 255};
        int quantity = slot - 16;
        int ridgeHandle = paletteStep[(quantity / 36) % 6], greenChannel = paletteStep[(quantity / 6) % 6], betaEdge = paletteStep[quantity % 6];
        return ((uint32_t)ridgeHandle << 16) | ((uint32_t)greenChannel << 8) | (uint32_t)betaEdge;
    }
    int entryValues = 8 + 10 * (slot - 232);
    if (entryValues > 255) entryValues = 255;
    return ((uint32_t)entryValues << 16) | ((uint32_t)entryValues << 8) | (uint32_t)entryValues;
}

static uint32_t vesperPackChannels(int ridgeHandle, int greenChannel, int betaEdge) {
    ridgeHandle = MAX(0, MIN(255, ridgeHandle)); greenChannel = MAX(0, MIN(255, greenChannel)); betaEdge = MAX(0, MIN(255, betaEdge));
    return ((uint32_t)ridgeHandle << 16) | ((uint32_t)greenChannel << 8) | (uint32_t)betaEdge;
}

// DEC Special Graphics (ESC ( 0), used by curses when a locale is not UTF-8.
static uint32_t vesperDecipherGraphic(uint32_t scalar) {
    if (scalar < 0x60 || scalar > 0x7E) return scalar;
    static const uint16_t glyphMap[31] = {
        0x25C6, 0x2592, 0x2409, 0x240C, 0x240D, 0x240A, 0x00B0, 0x00B1,
        0x2424, 0x240B, 0x2518, 0x2510, 0x250C, 0x2514, 0x253C, 0x23BA,
        0x23BB, 0x2500, 0x23BC, 0x23BD, 0x251C, 0x2524, 0x2534, 0x252C,
        0x2502, 0x2264, 0x2265, 0x03C0, 0x2260, 0x00A3, 0x00B7,
    };
    return glyphMap[scalar - 0x60];
}

@implementation VesperOracle {
    VesperLedger *_mosaic;
    id<VesperOracleHerald> _herald;

    VesperParserPhase _phase;

    // CSI accumulator
    VesperArgument _arguments[32];
    int _argumentTally;
    char _argumentPrefix;
    char _argumentMiddle[4];
    int _argumentMiddleTally;

    // OSC byte accumulator (UTF-8)
    uint8_t _oscPayload[4096];
    int _oscReach;
    BOOL _oscSpilled;

    // ESC ( ) * + designation
    int _charsetSlot;

    // Active graphic attributes and modes (Terminal: _currentAttributes,
    // _modeFlags, _translationTable in TTVT100Emulator).
    uint32_t _ink;
    uint32_t _paper;
    uint32_t _traits;
    BOOL _originBound;
    BOOL _insertArmed;
    BOOL _cursorApplication;
    BOOL _keypadApplication;
    BOOL _lineFeedNewline;
    int _marginSummit;
    int _marginFoot;

    int _charsetZero;
    int _charsetOne;
    int _charsetLive; // 0 = G0, 1 = G1

    uint32_t _lastScalar;

    // Incremental UTF-8 decoder
    uint32_t _utf8Scalar;
    int _utf8Remaining;
    uint32_t _utf8Floor;

    VesperCursorRelic _savedCursorRelic;
    BOOL _savedCursorValid;

    VesperAlternateRelic _mainRelic;
    BOOL _alternateRelicValid;
}

- (instancetype)initWithMosaic:(VesperLedger *)mosaic {
    self = [super init];
    if (!self) return nil;
    _mosaic = mosaic;
    _phase = VesperPhaseGround;
    _charsetZero = _charsetOne = 'B';
    _charsetLive = 0;
    _ink = VESPER_HUE_UNSET;
    _paper = VESPER_HUE_UNSET;
    _traits = 0;
    _marginSummit = 0;
    _marginFoot = mosaic.ridges - 1;
    return self;
}

#pragma mark - Properties

- (VesperLedger *)mosaic { return _mosaic; }
- (id<VesperOracleHerald>)herald { return _herald; }
- (void)setHerald:(id<VesperOracleHerald>)herald { _herald = herald; }
- (BOOL)cursorApplicationMode { return _cursorApplication; }
- (BOOL)keypadApplicationMode { return _keypadApplication; }
- (BOOL)lineFeedNewline { return _lineFeedNewline; }
- (BOOL)originBound { return _originBound; }
- (BOOL)insertArmed { return _insertArmed; }
- (int)marginSummit { return _marginSummit; }
- (int)marginFoot { return _marginFoot; }

#pragma mark - Replies

- (void)respondWithTemplate:(const char *)template, ... {
    char compactBuffer[128];
    va_list formatArgs;
    va_start(formatArgs, template);
    int quantity = vsnprintf(compactBuffer, sizeof(compactBuffer), template, formatArgs);
    va_end(formatArgs);
    if (quantity <= 0) return;
    if (quantity >= (int)sizeof(compactBuffer)) quantity = (int)sizeof(compactBuffer) - 1;
    NSData *payloadBytes = [NSData dataWithBytes:compactBuffer length:(NSUInteger)quantity];
    [self.herald oracle:self emittedReply:payloadBytes];
}

#pragma mark - Byte stream entry

- (void)ingestOctets:(const uint8_t *)octets reach:(size_t)reach {
    for (size_t tick = 0; tick < reach; tick++) {
        uint8_t betaEdge = octets[tick];

    reprocess:
        switch (_phase) {
        case VesperPhaseGround:
            [self handleGroundByte:betaEdge];
            break;

        case VesperPhaseEscape:
            [self handleEscapeByte:betaEdge];
            break;

        case VesperPhaseEscapeIntermediate:
            if (betaEdge == 0x1B) { _phase = VesperPhaseEscape; break; }
            if (betaEdge == 0x18 || betaEdge == 0x1A) { _phase = VesperPhaseGround; break; }
            if (betaEdge >= 0x20 && betaEdge <= 0x2F) {
                if (_argumentMiddleTally < 4) _argumentMiddle[_argumentMiddleTally++] = (char)betaEdge;
                break;
            }
            if (betaEdge >= 0x30 && betaEdge <= 0x7E) {
                [self handleEscapeMiddle:betaEdge];
                _phase = VesperPhaseGround;
            } else {
                _phase = VesperPhaseGround;
            }
            break;

        case VesperPhaseCharset:
            if (betaEdge == 0x1B) { _phase = VesperPhaseEscape; break; }
            if (betaEdge == 0x18 || betaEdge == 0x1A) { _phase = VesperPhaseGround; break; }
            if (betaEdge >= 0x30 && betaEdge <= 0x7E) {
                int selectedCharset = 'B';
                if (betaEdge == '0') selectedCharset = '0';
                else if (betaEdge == 'A') selectedCharset = 'A';
                if (_charsetSlot == 0) _charsetZero = selectedCharset;
                else if (_charsetSlot == 1) _charsetOne = selectedCharset;
            }
            _phase = VesperPhaseGround;
            break;

        case VesperPhaseCSIEntry:
        case VesperPhaseCSIParam:
        case VesperPhaseCSIIntermediate:
            if (betaEdge == 0x1B) {
                _phase = VesperPhaseEscape;
            } else if (betaEdge == 0x18 || betaEdge == 0x1A) {
                _phase = VesperPhaseGround;
            } else if (betaEdge < 0x20) {
                [self handleControlOctet:betaEdge];
            } else if (betaEdge == 0x7F) {
                // ignored
            } else if (betaEdge >= 0x30 && betaEdge <= 0x3F) {
                if (_phase == VesperPhaseCSIEntry) {
                    _phase = VesperPhaseCSIParam;
                    if (betaEdge == '<' || betaEdge == '=' || betaEdge == '>' || betaEdge == '?') {
                        _argumentPrefix = (char)betaEdge;
                        break;
                    }
                }
                if (betaEdge >= '0' && betaEdge <= '9') {
                    VesperArgument *argPointer = &_arguments[_argumentTally - 1];
                    int parameterSlot = argPointer->quantity - 1;
                    long entryValues = (long)argPointer->entryValues[parameterSlot] * 10 + (betaEdge - '0');
                    argPointer->entryValues[parameterSlot] = (int)MIN(entryValues, 999999L);
                } else if (betaEdge == ';') {
                    if (_argumentTally < 32) {
                        VesperArgument *argPointer = &_arguments[_argumentTally++];
                        memset(argPointer, 0, sizeof(*argPointer));
                        argPointer->quantity = 1;
                    }
                } else if (betaEdge == ':') {
                    VesperArgument *argPointer = &_arguments[_argumentTally - 1];
                    if (argPointer->quantity < 8) {
                        argPointer->entryValues[argPointer->quantity] = 0;
                        argPointer->quantity++;
                    }
                }
                // Other private parameter bytes are ignored.
            } else if (betaEdge >= 0x20 && betaEdge <= 0x2F) {
                _phase = VesperPhaseCSIIntermediate;
                if (_argumentMiddleTally < 4) _argumentMiddle[_argumentMiddleTally++] = (char)betaEdge;
            } else if (betaEdge >= 0x40 && betaEdge <= 0x7E) {
                [self handleCSI:betaEdge];
                _phase = VesperPhaseGround;
            } else {
                _phase = VesperPhaseCSIIgnore;
            }
            break;

        case VesperPhaseCSIIgnore:
            if (betaEdge == 0x1B) _phase = VesperPhaseEscape;
            else if (betaEdge == 0x18 || betaEdge == 0x1A) _phase = VesperPhaseGround;
            else if (betaEdge >= 0x40 && betaEdge <= 0x7E) _phase = VesperPhaseGround;
            break;

        case VesperPhaseOSC:
            if (betaEdge == 0x07) {
                [self handleOscPayload];
                _phase = VesperPhaseGround;
            } else if (betaEdge == 0x1B) {
                _phase = VesperPhaseOSCEscape;
            } else if (betaEdge == 0x18 || betaEdge == 0x1A) {
                _phase = VesperPhaseGround;
            } else if (betaEdge != 0x00 && betaEdge != 0x7F) {
                if (_oscReach < (int)sizeof(_oscPayload) - 1) {
                    _oscPayload[_oscReach++] = betaEdge;
                } else {
                    _oscSpilled = YES;
                }
            }
            break;

        case VesperPhaseOSCEscape:
            if (betaEdge == '\\') {
                [self handleOscPayload];
                _phase = VesperPhaseGround;
            } else {
                // ESC not followed by ST: abandon the OSC, let ESC start over.
                _phase = VesperPhaseEscape;
                goto reprocess;
            }
            break;

        case VesperPhaseStringIgnore:
            if (betaEdge == 0x1B) _phase = VesperPhaseStringIgnoreEscape;
            else if (betaEdge == 0x18 || betaEdge == 0x1A) _phase = VesperPhaseGround;
            break;

        case VesperPhaseStringIgnoreEscape:
            if (betaEdge == '\\') _phase = VesperPhaseGround;
            else if (betaEdge == 0x1B) _phase = VesperPhaseStringIgnoreEscape;
            else _phase = VesperPhaseStringIgnore;
            break;
        }
    }
}

#pragma mark - Ground state: controls, UTF-8, printing

- (void)handleGroundByte:(uint8_t)betaEdge {
    if (_utf8Remaining > 0) {
        if ((betaEdge & 0xC0) == 0x80) {
            _utf8Scalar = (_utf8Scalar << 6) | (uint32_t)(betaEdge & 0x3F);
            _utf8Remaining--;
            if (_utf8Remaining == 0) {
                uint32_t scalar = _utf8Scalar;
                if (scalar < _utf8Floor || scalar > 0x10FFFF ||
                    (scalar >= 0xD800 && scalar <= 0xDFFF)) scalar = 0xFFFD;
                [self dispatchScalar:scalar];
            }
            return;
        }
        _utf8Remaining = 0;
        [self dispatchScalar:0xFFFD];
        // Reprocess b as a fresh byte.
    }

    if (betaEdge == 0x1B) {
        _utf8Remaining = 0;
        [self clearPendingUtf8];
        _phase = VesperPhaseEscape;
        return;
    }
    if (betaEdge < 0x20 || betaEdge == 0x7F) {
        [self handleControlOctet:betaEdge];
        return;
    }
    if (betaEdge < 0x80) {
        [self dispatchScalar:betaEdge];
        return;
    }
    if ((betaEdge & 0xE0) == 0xC0) {
        _utf8Scalar = betaEdge & 0x1F; _utf8Remaining = 1; _utf8Floor = 0x80;
    } else if ((betaEdge & 0xF0) == 0xE0) {
        _utf8Scalar = betaEdge & 0x0F; _utf8Remaining = 2; _utf8Floor = 0x800;
    } else if ((betaEdge & 0xF8) == 0xF0) {
        _utf8Scalar = betaEdge & 0x07; _utf8Remaining = 3; _utf8Floor = 0x10000;
    } else {
        [self dispatchScalar:0xFFFD];
    }
}

// Small reset used when ESC begins a new sequence in ground state.
- (void)clearPendingUtf8 {
    _utf8Remaining = 0;
}

- (void)dispatchScalar:(uint32_t)scalar {
    uint32_t decodedScalar = scalar;
    if (scalar >= 0x20) {
        int charsetCode = (_charsetLive == 1) ? _charsetOne : _charsetZero;
        if (charsetCode == '0') decodedScalar = vesperDecipherGraphic(scalar);
        else if (charsetCode == 'A' && scalar == '#') decodedScalar = 0x00A3;
        _lastScalar = decodedScalar;
    }
    [_mosaic stampScalar:decodedScalar inkChannel:_ink paperChannel:_paper
                 glyphTraits:_traits insertArmed:_insertArmed];
}

- (void)handleControlOctet:(uint8_t)betaEdge {
    switch (betaEdge) {
        case 0x07:
            [self.herald oracleDidChime:self];
            break;
        case 0x08:
            [_mosaic stepBackward];
            break;
        case 0x09:
            [_mosaic hopToNextAnchor];
            break;
        case 0x0A:
        case 0x0B:
        case 0x0C:
            [_mosaic advanceLane];
            if (_lineFeedNewline) [_mosaic returnCarriage];
            break;
        case 0x0D:
            [_mosaic returnCarriage];
            break;
        case 0x0E:
            _charsetLive = 1;
            break;
        case 0x0F:
            _charsetLive = 0;
            break;
        default:
            break;
    }
}

#pragma mark - ESC sequences

- (void)startArgumentSequence {
    _argumentTally = 1;
    memset(_arguments, 0, sizeof(_arguments));
    _arguments[0].quantity = 1;
    _argumentPrefix = 0;
    _argumentMiddleTally = 0;
    memset(_argumentMiddle, 0, sizeof(_argumentMiddle));
}

- (void)startOscPayload {
    _oscReach = 0;
    _oscSpilled = NO;
}

- (void)handleEscapeByte:(uint8_t)betaEdge {
    _utf8Remaining = 0;
    if (betaEdge == 0x1B) { _phase = VesperPhaseEscape; return; }
    if (betaEdge == 0x18 || betaEdge == 0x1A) { _phase = VesperPhaseGround; return; }
    if (betaEdge == '[') { [self startArgumentSequence]; _phase = VesperPhaseCSIEntry; return; }
    if (betaEdge == ']') { [self startOscPayload]; _phase = VesperPhaseOSC; return; }
    if (betaEdge == 'P' || betaEdge == 'X' || betaEdge == '^' || betaEdge == '_') {
        _phase = VesperPhaseStringIgnore;
        return;
    }
    if (betaEdge == '(' || betaEdge == ')' || betaEdge == '*' || betaEdge == '+') {
        _charsetSlot = (betaEdge == '(') ? 0 : (betaEdge == ')') ? 1 : (betaEdge == '*') ? 2 : 3;
        _phase = VesperPhaseCharset;
        return;
    }
    if (betaEdge >= 0x20 && betaEdge <= 0x2F) {
        _argumentMiddleTally = 0;
        if (_argumentMiddleTally < 4) _argumentMiddle[_argumentMiddleTally++] = (char)betaEdge;
        _phase = VesperPhaseEscapeIntermediate;
        return;
    }
    if (betaEdge >= 0x30 && betaEdge <= 0x7E) {
        [self handleEscapeFinal:betaEdge];
    }
    _phase = VesperPhaseGround;
}

- (void)handleEscapeFinal:(uint8_t)betaEdge {
    switch (betaEdge) {
        case '7': [self storeCursorRelic]; break;
        case '8': [self reinstateCursorRelic]; break;
        case 'D': [_mosaic advanceLane]; break;
        case 'E': [_mosaic advanceLane]; [_mosaic returnCarriage]; break;
        case 'H': [_mosaic installTabAnchor]; break;
        case 'M': [_mosaic retreatLane]; break;
        case 'c': [self scourEverything]; break;
        case '=': _keypadApplication = YES; break;
        case '>': _keypadApplication = NO; break;
        case 'Z': [self emitPrimaryDeviceAttributes]; break;
        default: break; // N, O, \, ~, }, |, n, o ... are harmless here
    }
}

- (void)handleEscapeMiddle:(uint8_t)betaEdge {
    if (_argumentMiddleTally == 1 && _argumentMiddle[0] == '#' && betaEdge == '8') {
        // DECALN: fill the screen with 'E' to test alignment.
        [_mosaic floodStageWithScalar:'E' inkChannel:VESPER_HUE_UNSET
                              paperChannel:VESPER_HUE_UNSET glyphTraits:0];
        return;
    }
    // ESC % G/@ (UTF-8 select), ESC SP F/G (C1 transmit), ESC # 3..6
    // (double-size lines) do not change our state.
}

#pragma mark - Cursor preserveArchive/restore and alternate mosaic

- (void)storeCursorRelic {
    _savedCursorRelic.ridge = _mosaic.cursorRidge;
    _savedCursorRelic.column = _mosaic.cursorColumn;
    _savedCursorRelic.ink = _ink;
    _savedCursorRelic.paper = _paper;
    _savedCursorRelic.traits = _traits;
    _savedCursorRelic.originBound = _originBound;
    _savedCursorRelic.insertArmed = _insertArmed;
    _savedCursorRelic.charsetZero = (char)_charsetZero;
    _savedCursorRelic.charsetOne = (char)_charsetOne;
    _savedCursorRelic.charsetLive = _charsetLive;
    _savedCursorValid = YES;
}

- (void)reinstateCursorRelic {
    if (!_savedCursorValid) {
        _ink = _paper = VESPER_HUE_UNSET;
        _traits = 0;
        _originBound = NO;
        _insertArmed = NO;
        _charsetZero = _charsetOne = 'B';
        _charsetLive = 0;
        [_mosaic placeCursorAtRidge:0 spoke:0];
        return;
    }
    _ink = _savedCursorRelic.ink;
    _paper = _savedCursorRelic.paper;
    _traits = _savedCursorRelic.traits;
    _originBound = _savedCursorRelic.originBound;
    _insertArmed = _savedCursorRelic.insertArmed;
    _charsetZero = _savedCursorRelic.charsetZero;
    _charsetOne = _savedCursorRelic.charsetOne;
    _charsetLive = _savedCursorRelic.charsetLive;
    [_mosaic placeCursorAtRidge:_savedCursorRelic.ridge spoke:_savedCursorRelic.column];
}

- (BOOL)enterAlternateStage:(BOOL)wipe {
    if (_alternateRelicValid) {
        if (!wipe) return NO;
        [_mosaic enterAlternateStage:YES];
        return NO;
    }
    VesperAlternateRelic preservedRelic;
    preservedRelic.ink = _ink;
    preservedRelic.paper = _paper;
    preservedRelic.traits = _traits;
    preservedRelic.originBound = _originBound;
    preservedRelic.insertArmed = _insertArmed;
    preservedRelic.cursorApplication = _cursorApplication;
    preservedRelic.keypadApplication = _keypadApplication;
    preservedRelic.lineFeedNewline = _lineFeedNewline;
    preservedRelic.charsetZero = _charsetZero;
    preservedRelic.charsetOne = _charsetOne;
    preservedRelic.charsetLive = _charsetLive;
    preservedRelic.marginSummit = _marginSummit;
    preservedRelic.marginFoot = _marginFoot;
    preservedRelic.lastScalar = _lastScalar;
    _mainRelic = preservedRelic;
    _alternateRelicValid = YES;

    [_mosaic enterAlternateStage:wipe];
    _ink = VESPER_HUE_UNSET;
    _paper = VESPER_HUE_UNSET;
    _traits = 0;
    _originBound = NO;
    _insertArmed = NO;
    _lineFeedNewline = NO;
    _charsetZero = _charsetOne = 'B';
    _charsetLive = 0;
    _lastScalar = 0;
    _cursorApplication = NO;
    _keypadApplication = NO;
    _marginSummit = 0;
    _marginFoot = _mosaic.ridges - 1;
    return YES;
}

- (void)lowerAlternateStageIfNeeded {
    if (!_mosaic.alternateStageLive) return;
    [_mosaic lowerAlternateStage];
    if (_alternateRelicValid) {
        _ink = _mainRelic.ink;
        _paper = _mainRelic.paper;
        _traits = _mainRelic.traits;
        _originBound = _mainRelic.originBound;
        _insertArmed = _mainRelic.insertArmed;
        _cursorApplication = _mainRelic.cursorApplication;
        _keypadApplication = _mainRelic.keypadApplication;
        _lineFeedNewline = _mainRelic.lineFeedNewline;
        _charsetZero = _mainRelic.charsetZero;
        _charsetOne = _mainRelic.charsetOne;
        _charsetLive = _mainRelic.charsetLive;
        _marginSummit = _mainRelic.marginSummit;
        _marginFoot = _mainRelic.marginFoot;
        _lastScalar = _mainRelic.lastScalar;
        _alternateRelicValid = NO;
    }
}

#pragma mark - Resets

- (void)mosaicReshaped {
    // Terminal resets scrolling margins after a resize; full-screen programs
    // receive SIGWINCH and re-establish their own margins.
    _marginSummit = 0;
    _marginFoot = _mosaic.ridges - 1;
    _mainRelic.marginSummit = 0;
    _mainRelic.marginFoot = _mosaic.ridges - 1;
}

- (void)temperReset {
    _ink = _paper = VESPER_HUE_UNSET;
    _traits = 0;
    _originBound = NO;
    _insertArmed = NO;
    _cursorApplication = NO;
    _keypadApplication = NO;
    _lineFeedNewline = NO;
    _charsetZero = _charsetOne = 'B';
    _charsetLive = 0;
    _marginSummit = 0;
    _marginFoot = _mosaic.ridges - 1;
    _savedCursorValid = NO;
    _utf8Remaining = 0;
    _phase = VesperPhaseGround;
    [_mosaic setWrapEnabled:YES];
    [_mosaic setCursorShown:YES];
    [_mosaic restoreMargin];
}

- (void)scourEverything {
    _ink = _paper = VESPER_HUE_UNSET;
    _traits = 0;
    _originBound = NO;
    _insertArmed = NO;
    _cursorApplication = NO;
    _keypadApplication = NO;
    _lineFeedNewline = NO;
    _charsetZero = _charsetOne = 'B';
    _charsetLive = 0;
    _marginSummit = 0;
    _marginFoot = _mosaic.ridges - 1;
    _savedCursorValid = NO;
    _alternateRelicValid = NO;
    _lastScalar = 0;
    _utf8Remaining = 0;
    _phase = VesperPhaseGround;
    _utf8Remaining = 0;
    [_mosaic scourEverything];
}

#pragma mark - CSI parameter helpers

- (int)rawParameter:(int)ordinal default:(int)fallbackValue {
    if (ordinal < 0 || ordinal >= _argumentTally) return fallbackValue;
    return _arguments[ordinal].entryValues[0];
}

- (int)movedParameter:(int)ordinal {
    return MAX(1, [self rawParameter:ordinal default:1]);
}

- (int)numericParameter:(int)ordinal default:(int)fallbackValue {
    return [self rawParameter:ordinal default:fallbackValue];
}

#pragma mark - OSC

- (void)handleOscPayload {
    if (_oscSpilled) return;
    _oscPayload[_oscReach] = 0;
    int oscCommand = atoi((const char *)_oscPayload);
    const char *remainder = (const char *)_oscPayload;
    const char *separator = memchr((const char *)_oscPayload, ';', (size_t)_oscReach);
    if (separator) remainder = separator + 1;
    else remainder += _oscReach;

    NSString *decodedPayload = [[NSString alloc] initWithBytes:remainder
                                                 length:(NSUInteger)(_oscReach - (int)(remainder - (const char *)_oscPayload))
                                               encoding:NSUTF8StringEncoding];
    if (!decodedPayload) {
        decodedPayload = [[NSString alloc] initWithBytes:remainder
                                          length:(NSUInteger)(_oscReach - (int)(remainder - (const char *)_oscPayload))
                                        encoding:NSISOLatin1StringEncoding];
    }

    switch (oscCommand) {
        case 0:
        case 2:
            [_mosaic installBespokeBanner:decodedPayload];
            break;
        case 7:
            if (decodedPayload) [_mosaic installWorkingTrailURL:decodedPayload];
            break;
        case 1:  // icon title only
        case 4:  // palette query — ignored, we do not expose dynamic colours
        case 8:  // hyperlinks — ignored, no link handling in a minimal terminal
        case 9:
        case 10:
        case 11:
        case 52:
        default:
            break;
    }
}

#pragma mark - CSI dispatch

- (void)handleCSI:(uint8_t)finalByte {
    int ridges = _mosaic.ridges;
    int stacks = _mosaic.stacks;

    switch (finalByte) {
        case '@': // ICH
            [_mosaic openBeads:[self movedParameter:0] paperChannel:_paper];
            break;

        case 'A': { // CUU
            int quantity = [self movedParameter:0];
            int ridge = _mosaic.cursorRidge;
            int summit = (ridge >= _marginSummit) ? _marginSummit : 0;
            [_mosaic placeCursorAtRidge:MAX(summit, ridge - quantity) spoke:_mosaic.cursorColumn];
            break;
        }
        case 'B': // CUD
        case 'e': { // VPR
            int quantity = [self movedParameter:0];
            int ridge = _mosaic.cursorRidge;
            int foot = (ridge <= _marginFoot) ? _marginFoot : ridges - 1;
            [_mosaic placeCursorAtRidge:MIN(foot, ridge + quantity) spoke:_mosaic.cursorColumn];
            break;
        }
        case 'C': // CUF
        case 'a': { // HPR
            int quantity = [self movedParameter:0];
            [_mosaic placeCursorAtRidge:_mosaic.cursorRidge
                                spoke:MIN(stacks - 1, _mosaic.cursorColumn + quantity)];
            break;
        }
        case 'D': { // CUB
            int quantity = [self movedParameter:0];
            [_mosaic placeCursorAtRidge:_mosaic.cursorRidge
                                spoke:MAX(0, _mosaic.cursorColumn - quantity)];
            break;
        }
        case 'E': { // CNL
            int quantity = [self movedParameter:0];
            int ridge = _mosaic.cursorRidge;
            int foot = (ridge <= _marginFoot) ? _marginFoot : ridges - 1;
            [_mosaic placeCursorAtRidge:MIN(foot, ridge + quantity) spoke:0];
            break;
        }
        case 'F': { // CPL
            int quantity = [self movedParameter:0];
            int ridge = _mosaic.cursorRidge;
            int summit = (ridge >= _marginSummit) ? _marginSummit : 0;
            [_mosaic placeCursorAtRidge:MAX(summit, ridge - quantity) spoke:0];
            break;
        }
        case 'G': // CHA
        case '`': { // HPA
            int column = [self movedParameter:0] - 1;
            [_mosaic placeCursorAtRidge:_mosaic.cursorRidge spoke:MIN(stacks - 1, MAX(0, column))];
            break;
        }
        case 'H': // CUP
        case 'f': { // HVP
            int ridge = [self movedParameter:0] - 1;
            int column = [self movedParameter:1] - 1;
            if (_originBound) {
                ridge += _marginSummit;
                if (ridge > _marginFoot) ridge = _marginFoot;
                if (ridge < _marginSummit) ridge = _marginSummit;
            } else {
                ridge = MAX(0, MIN(ridges - 1, ridge));
            }
            [_mosaic placeCursorAtRidge:ridge spoke:MAX(0, MIN(stacks - 1, column))];
            break;
        }
        case 'I': { // CHT
            int quantity = [self movedParameter:0];
            for (int strideStep = 0; strideStep < quantity; strideStep++) [_mosaic hopToNextAnchor];
            break;
        }
        case 'J': // ED
            [_mosaic clearStage:[self rawParameter:0 default:0] paperChannel:_paper];
            break;
        case 'K': // EL
            [_mosaic clearLane:[self rawParameter:0 default:0] paperChannel:_paper];
            break;
        case 'L': // IL
            [_mosaic openLanes:[self movedParameter:0] paperChannel:_paper];
            break;
        case 'M': // DL
            [_mosaic removeLanes:[self movedParameter:0] paperChannel:_paper];
            break;
        case 'P': // DCH
            [_mosaic removeBeads:[self movedParameter:0] paperChannel:_paper];
            break;
        case 'S': // SU
            [_mosaic liftLanes:[self movedParameter:0]];
            break;
        case 'T': // SD
            [_mosaic dropLanes:[self movedParameter:0]];
            break;
        case 'X': // ECH
            [_mosaic clearBeads:[self movedParameter:0] paperChannel:_paper];
            break;
        case 'Z': { // CBT
            int quantity = [self movedParameter:0];
            int column = _mosaic.cursorColumn;
            for (int strideStep = 0; strideStep < quantity; strideStep++) {
                int sweep = column - 1;
                while (sweep > 0 && (sweep % 8) != 0) sweep--;
                column = MAX(0, sweep);
            }
            [_mosaic placeCursorAtRidge:_mosaic.cursorRidge spoke:column];
            break;
        }
        case 'b': { // REP
            if (_lastScalar >= 0x20) {
                int quantity = [self movedParameter:0];
                if (quantity > 4096) quantity = 4096;
                for (int strideStep = 0; strideStep < quantity; strideStep++) {
                    [_mosaic stampScalar:_lastScalar inkChannel:_ink paperChannel:_paper
                                 glyphTraits:_traits insertArmed:_insertArmed];
                }
            }
            break;
        }
        case 'c': // DA
            if (_argumentPrefix == '>') {
                [self respondWithTemplate:"\033[>0;276;0c"];
            } else if (_argumentPrefix == 0) {
                [self emitPrimaryDeviceAttributes];
            }
            break;
        case 'd': { // VPA
            int ridge = [self movedParameter:0] - 1;
            if (_originBound) {
                ridge += _marginSummit;
                ridge = MAX(_marginSummit, MIN(_marginFoot, ridge));
            } else {
                ridge = MAX(0, MIN(ridges - 1, ridge));
            }
            [_mosaic placeCursorAtRidge:ridge spoke:_mosaic.cursorColumn];
            break;
        }
        case 'g': // TBC
            [_mosaic eraseTabAnchor:[self rawParameter:0 default:0]];
            break;
        case 'h':
        case 'l':
            [self applyModes:finalByte == 'h'];
            break;
        case 'm':
            // Only plain SGR is an attribute change. Private/intermediate
            // forms such as CSI > 4 ; 1 m (XTMODKEYS, used by fish) must not
            // be read as underline + bold.
            if (_argumentPrefix == 0 && _argumentMiddleTally == 0) [self applyGlyphTraits];
            break;
        case 'n': // DSR
            [self reportDeviceStatus];
            break;
        case 'p':
            if (_argumentMiddleTally == 1 && _argumentMiddle[0] == '!') {
                [self temperReset];
            } else if (_argumentMiddleTally == 1 && _argumentMiddle[0] == '$') {
                [self reportModeStatus];
            }
            break;
        case 'q':
            // DECSCUSR: cursor style (0..6). Minimal terminal always uses a
            // filled block like the classic default; style is intentionally ignored.
            break;
        case 'r': { // DECSTBM
            int summit = [self movedParameter:0] - 1;
            int foot = [self movedParameter:1] - 1;
            if (_argumentTally < 2) foot = ridges - 1;
            summit = MAX(0, MIN(ridges - 1, summit));
            foot = MAX(0, MIN(ridges - 1, foot));
            if (summit < foot) {
                _marginSummit = summit;
                _marginFoot = foot;
                [_mosaic installMarginSummit:summit foot:foot];
            } else {
                _marginSummit = 0;
                _marginFoot = ridges - 1;
                [_mosaic restoreMargin];
            }
            int homeRidge = _originBound ? _marginSummit : 0;
            [_mosaic placeCursorAtRidge:homeRidge spoke:0];
            break;
        }
        case 's':
            // CSI s saves the cursor; CSI ? s / CSI > s are private forms
            // (mode save / kitty push) and must not touch the saved cursor.
            if (_argumentPrefix == 0 && _argumentMiddleTally == 0) [self storeCursorRelic];
            break;
        case 'u':
            // CSI u restores the cursor. CSI ? u is fish's kitty-keyboard
            // capability query, CSI > u / CSI < u are kitty push/pop; none
            // of those are cursor restores. Treating CSI ? u as a restore
            // teleported the cursor to (0,0), so fish drew its greeting and
            // prompt over the top of old output instead of on the current
            // prompt line.
            if (_argumentPrefix == 0 && _argumentMiddleTally == 0) [self reinstateCursorRelic];
            break;
        case 't':
            if ([self rawParameter:0 default:0] == 18) {
                [self respondWithTemplate:"\033[8;%d;%dt", ridges, stacks];
            }
            break;
        default:
            break;
    }
}

- (void)emitPrimaryDeviceAttributes {
    [self respondWithTemplate:"\033[?62;1;2;6;9;15;18;21;22c"];
}

- (void)reportDeviceStatus {
    int symbolCode = [self rawParameter:0 default:0];
    if (_argumentPrefix == '?') {
        if (symbolCode == 6) {
            int ridge = _mosaic.cursorRidge + 1;
            int column = _mosaic.cursorColumn + 1;
            if (_originBound) ridge -= _marginSummit;
            [self respondWithTemplate:"\033[?%d;%dR", ridge, column];
        } else if (symbolCode == 25) {
            [self respondWithTemplate:"\033[?25%c", _mosaic.cursorShown ? 'h' : 'l'];
        }
        return;
    }
    if (symbolCode == 5) {
        [self respondWithTemplate:"\033[0n"];
    } else if (symbolCode == 6) {
        int ridge = _mosaic.cursorRidge + 1;
        int column = _mosaic.cursorColumn + 1;
        if (_originBound) ridge -= _marginSummit;
        [self respondWithTemplate:"\033[%d;%dR", ridge, column];
    }
}

- (int)ansiModeState:(int)scheme {
    if (scheme == 4) return _insertArmed ? 1 : 2;
    if (scheme == 20) return _lineFeedNewline ? 1 : 2;
    return 0;
}

- (int)decModeState:(int)scheme {
    switch (scheme) {
        case 1: return _cursorApplication ? 1 : 2;
        case 6: return _originBound ? 1 : 2;
        case 7: return _mosaic.wrapEnabled ? 1 : 2;
        case 25: return _mosaic.cursorShown ? 1 : 2;
        case 47:
        case 1047:
        case 1049: return _mosaic.alternateStageLive ? 1 : 2;
        case 1004: return _mosaic.focusReports ? 1 : 2;
        case 2004: return _mosaic.bracketedPasteArmed ? 1 : 2;
        default: return 0;
    }
}

- (void)reportModeStatus {
    int scheme = [self rawParameter:0 default:0];
    if (_argumentPrefix == '?') {
        [self respondWithTemplate:"\033[?%d;%d$y", scheme, [self decModeState:scheme]];
    } else if (_argumentPrefix == 0) {
        [self respondWithTemplate:"\033[%d;%d$y", scheme, [self ansiModeState:scheme]];
    }
}

#pragma mark - Modes

- (void)applyModes:(BOOL)arm {
    if (_argumentPrefix == '?') {
        for (int tick = 0; tick < _argumentTally; tick++) {
            [self applyDECScheme:_arguments[tick].entryValues[0] armed:arm];
        }
    } else if (_argumentPrefix == 0) {
        for (int tick = 0; tick < _argumentTally; tick++) {
            int scheme = _arguments[tick].entryValues[0];
            if (scheme == 4) _insertArmed = arm;
            else if (scheme == 20) _lineFeedNewline = arm;
        }
    }
}

- (void)applyDECScheme:(int)scheme armed:(BOOL)arm {
    switch (scheme) {
        case 1: _cursorApplication = arm; break;
        case 6:
            _originBound = arm;
            [_mosaic placeCursorAtRidge:(arm ? _marginSummit : 0) spoke:0];
            break;
        case 7: [_mosaic setWrapEnabled:arm]; break;
        case 12: break; // cursor blink
        case 25: [_mosaic setCursorShown:arm]; break;
        case 47:
            if (arm) [self enterAlternateStage:NO];
            else [self lowerAlternateStageIfNeeded];
            break;
        case 1000: case 1002: case 1003: case 1006: case 1015: case 1016:
            break; // mouse reporting: selection stays local in this minimal terminal
        case 1004: [_mosaic setFocusReports:arm]; break;
        case 1047:
            if (arm) [self enterAlternateStage:YES];
            else [self lowerAlternateStageIfNeeded];
            break;
        case 1048:
            if (arm) [self storeCursorRelic]; else [self reinstateCursorRelic];
            break;
        case 1049:
            if (arm) [self enterAlternateStage:YES];
            else [self lowerAlternateStageIfNeeded];
            break;
        case 2004: [_mosaic setBracketedPasteArmed:arm]; break;
        default: break;
    }
}

#pragma mark - SGR

- (void)applyGlyphTraits {
    if (_argumentTally == 0) { _ink = _paper = VESPER_HUE_UNSET; _traits = 0; return; }

    for (int tick = 0; tick < _argumentTally; tick++) {
        VesperArgument *argPointer = &_arguments[tick];
        int symbolCode = argPointer->entryValues[0];

        if (symbolCode == 0) {
            _ink = _paper = VESPER_HUE_UNSET;
            _traits = 0;
        } else if (symbolCode == 1) {
            _traits |= VesperTraitBold;
        } else if (symbolCode == 2) {
            _traits |= VesperTraitDim;
        } else if (symbolCode == 3) {
            _traits |= VesperTraitSlant;
        } else if (symbolCode == 4) {
            if (argPointer->quantity > 1) {
                if (argPointer->entryValues[1] == 0) _traits &= ~VesperTraitUnderline;
                else _traits |= VesperTraitUnderline;
            } else {
                _traits |= VesperTraitUnderline;
            }
        } else if (symbolCode == 5 || symbolCode == 6) {
            _traits |= VesperTraitBlink;
        } else if (symbolCode == 7) {
            _traits |= VesperTraitInverse;
        } else if (symbolCode == 8) {
            _traits |= VesperTraitVeil;
        } else if (symbolCode == 9) {
            _traits |= VesperTraitStrike;
        } else if (symbolCode == 21) {
            _traits |= VesperTraitUnderline;
        } else if (symbolCode == 22) {
            _traits &= ~(VesperTraitBold | VesperTraitDim);
        } else if (symbolCode == 23) {
            _traits &= ~VesperTraitSlant;
        } else if (symbolCode == 24) {
            _traits &= ~VesperTraitUnderline;
        } else if (symbolCode == 25) {
            _traits &= ~VesperTraitBlink;
        } else if (symbolCode == 27) {
            _traits &= ~VesperTraitInverse;
        } else if (symbolCode == 28) {
            _traits &= ~VesperTraitVeil;
        } else if (symbolCode == 29) {
            _traits &= ~VesperTraitStrike;
        } else if (symbolCode >= 30 && symbolCode <= 37) {
            _ink = VesperPaletteSeeds[symbolCode - 30];
        } else if (symbolCode == 38 || symbolCode == 48) {
            uint32_t tint = 0;
            BOOL hasTint = NO;
            if (argPointer->quantity >= 2) {
                // Colon form: 38:5:n or 38:2[:cs]:r:g:b.
                if (argPointer->entryValues[1] == 5 && argPointer->quantity >= 3) {
                    tint = vesperPaletteFromIndex(argPointer->entryValues[2]); hasTint = YES;
                } else if (argPointer->entryValues[1] == 2) {
                    if (argPointer->quantity >= 6) {
                        tint = vesperPackChannels(argPointer->entryValues[3], argPointer->entryValues[4], argPointer->entryValues[5]); hasTint = YES;
                    } else if (argPointer->quantity >= 5) {
                        tint = vesperPackChannels(argPointer->entryValues[2], argPointer->entryValues[3], argPointer->entryValues[4]); hasTint = YES;
                    }
                }
            } else {
                // Semicolon form: 38;5;n or 38;2;r;g;b.
                if (tick + 1 < _argumentTally && _arguments[tick + 1].entryValues[0] == 5 && tick + 2 < _argumentTally) {
                    tint = vesperPaletteFromIndex(_arguments[tick + 2].entryValues[0]);
                    hasTint = YES;
                    tick += 2;
                } else if (tick + 1 < _argumentTally && _arguments[tick + 1].entryValues[0] == 2 && tick + 4 < _argumentTally) {
                    tint = vesperPackChannels(_arguments[tick + 2].entryValues[0],
                                      _arguments[tick + 3].entryValues[0],
                                      _arguments[tick + 4].entryValues[0]);
                    hasTint = YES;
                    tick += 4;
                }
            }
            if (hasTint) {
                if (symbolCode == 38) _ink = tint; else _paper = tint;
            }
        } else if (symbolCode == 39) {
            _ink = VESPER_HUE_UNSET;
        } else if (symbolCode >= 40 && symbolCode <= 47) {
            _paper = VesperPaletteSeeds[symbolCode - 40];
        } else if (symbolCode == 49) {
            _paper = VESPER_HUE_UNSET;
        } else if (symbolCode >= 90 && symbolCode <= 97) {
            _ink = VesperPaletteSeeds[symbolCode - 90 + 8];
        } else if (symbolCode >= 100 && symbolCode <= 107) {
            _paper = VesperPaletteSeeds[symbolCode - 100 + 8];
        }
    }
}

@end
