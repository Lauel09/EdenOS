/* SPDX-License-Identifier: MPL-2.0
 * us_uchr_layout.h -- Standard Apple UCKeyboardLayout ('uchr', format 0x1002)
 * US-QWERTY binary keyboard layout table for Carbon TIS
 * (kTISPropertyUnicodeKeyLayoutData) and CoreServices UCKeyTranslate.
 */
#ifndef EDEN_CARBON_US_UCHR_LAYOUT_H
#define EDEN_CARBON_US_UCHR_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

#define EDEN_UCHR_HEADER_FORMAT     0x1002U
#define EDEN_UCHR_MOD_TO_TBL_FORMAT 0x3001U
#define EDEN_UCHR_K2C_INDEX_FORMAT  0x4001U
#define EDEN_UCHR_STATE_REC_FORMAT  0x5001U
#define EDEN_UCHR_STATE_TERM_FORMAT 0x6001U
#define EDEN_UCHR_STATE_ENTRY_TERM  0x0001U
#define EDEN_UCHR_STATE_IDX_MASK    0x4000U
#define EDEN_UCHR_NO_CHAR           0xFFFEU

/* Dead-key state numbers (1-based; 0 = no dead key active). */
#define EDEN_DK_ACUTE  1U /* Option+e (0x0E) -> U+00B4 */
#define EDEN_DK_GRAVE  2U /* Option+` (0x32) -> U+0060 */
#define EDEN_DK_CIRC   3U /* Option+i (0x22) -> U+02C6 */
#define EDEN_DK_UMLAUT 4U /* Option+u (0x20) -> U+00A8 */
#define EDEN_DK_TILDE  5U /* Option+n (0x2D) -> U+02DC */

/* State record indices encoded with EDEN_UCHR_STATE_IDX_MASK | idx. */
#define EDEN_SR_DK_ACUTE  (EDEN_UCHR_STATE_IDX_MASK | 0U)
#define EDEN_SR_DK_GRAVE  (EDEN_UCHR_STATE_IDX_MASK | 1U)
#define EDEN_SR_DK_CIRC   (EDEN_UCHR_STATE_IDX_MASK | 2U)
#define EDEN_SR_DK_UMLAUT (EDEN_UCHR_STATE_IDX_MASK | 3U)
#define EDEN_SR_DK_TILDE  (EDEN_UCHR_STATE_IDX_MASK | 4U)
#define EDEN_SR_LOWER_A   (EDEN_UCHR_STATE_IDX_MASK | 5U)
#define EDEN_SR_LOWER_E   (EDEN_UCHR_STATE_IDX_MASK | 6U)
#define EDEN_SR_LOWER_I   (EDEN_UCHR_STATE_IDX_MASK | 7U)
#define EDEN_SR_LOWER_O   (EDEN_UCHR_STATE_IDX_MASK | 8U)
#define EDEN_SR_LOWER_U   (EDEN_UCHR_STATE_IDX_MASK | 9U)
#define EDEN_SR_LOWER_Y   (EDEN_UCHR_STATE_IDX_MASK | 10U)
#define EDEN_SR_LOWER_N   (EDEN_UCHR_STATE_IDX_MASK | 11U)
#define EDEN_SR_SPACE     (EDEN_UCHR_STATE_IDX_MASK | 12U)
#define EDEN_SR_UPPER_A   (EDEN_UCHR_STATE_IDX_MASK | 13U)
#define EDEN_SR_UPPER_E   (EDEN_UCHR_STATE_IDX_MASK | 14U)
#define EDEN_SR_UPPER_I   (EDEN_UCHR_STATE_IDX_MASK | 15U)
#define EDEN_SR_UPPER_O   (EDEN_UCHR_STATE_IDX_MASK | 16U)
#define EDEN_SR_UPPER_U   (EDEN_UCHR_STATE_IDX_MASK | 17U)
#define EDEN_SR_UPPER_Y   (EDEN_UCHR_STATE_IDX_MASK | 18U)
#define EDEN_SR_UPPER_N   (EDEN_UCHR_STATE_IDX_MASK | 19U)

#define EDEN_UCHR_TABLE_COUNT 8U
#define EDEN_UCHR_STATE_RECS  20U
#define EDEN_UCHR_TERM_COUNT  5U

#pragma pack(push, 2)

typedef struct EdenUCKeyboardTypeHeader {
    uint32_t keyboardTypeFirst;
    uint32_t keyboardTypeLast;
    uint32_t keyModifiersToTableNumOffset;
    uint32_t keyToCharTableIndexOffset;
    uint32_t keyStateRecordsIndexOffset;
    uint32_t keyStateTerminatorsOffset;
    uint32_t keySequenceDataIndexOffset;
} EdenUCKeyboardTypeHeader;

typedef struct EdenUCKeyboardLayoutHeader {
    uint16_t keyLayoutHeaderFormat;
    uint16_t keyLayoutDataVersion;
    uint32_t keyLayoutFeatureInfoOffset;
    uint32_t keyboardTypeCount;
    EdenUCKeyboardTypeHeader keyboardTypeList[1];
} EdenUCKeyboardLayoutHeader;

typedef struct EdenUCKeyModifiersToTableNum {
    uint16_t keyModifiersToTableNumFormat;
    uint16_t defaultTableNum;
    uint32_t modifiersCount;
    uint8_t tableNum[32];
} EdenUCKeyModifiersToTableNum;

typedef struct EdenUCKeyToCharTableIndex {
    uint16_t keyToCharTableIndexFormat;
    uint16_t keyToCharTableSize;
    uint32_t keyToCharTableCount;
    uint32_t keyToCharTableOffsets[EDEN_UCHR_TABLE_COUNT];
} EdenUCKeyToCharTableIndex;

typedef struct EdenUCKeyStateRecordsIndex {
    uint16_t keyStateRecordsIndexFormat;
    uint16_t keyStateRecordCount;
    uint32_t keyStateRecordOffsets[EDEN_UCHR_STATE_RECS];
} EdenUCKeyStateRecordsIndex;

typedef struct EdenUCKeyStateEntryTerminal {
    uint16_t curState;
    uint16_t charData;
} EdenUCKeyStateEntryTerminal;

typedef struct EdenUCKeyStateRecord0 {
    uint16_t stateZeroCharData;
    uint16_t stateZeroNextState;
    uint16_t stateEntryCount;
    uint16_t stateEntryFormat;
} EdenUCKeyStateRecord0;

typedef struct EdenUCKeyStateRecord5 {
    uint16_t stateZeroCharData;
    uint16_t stateZeroNextState;
    uint16_t stateEntryCount;
    uint16_t stateEntryFormat;
    EdenUCKeyStateEntryTerminal entries[5];
} EdenUCKeyStateRecord5;

typedef struct EdenUCKeyStateTerminators {
    uint16_t keyStateTerminatorsFormat;
    uint16_t keyStateTerminatorCount;
    uint16_t keyStateTerminators[EDEN_UCHR_TERM_COUNT];
    uint16_t pad;
} EdenUCKeyStateTerminators;

typedef struct EdenUSUCHRLayout {
    EdenUCKeyboardLayoutHeader header;
    EdenUCKeyModifiersToTableNum mod_to_table;
    EdenUCKeyToCharTableIndex k2c_index;
    uint16_t tables[EDEN_UCHR_TABLE_COUNT][128];
    EdenUCKeyStateRecordsIndex state_records_index;
    EdenUCKeyStateRecord0 sr_dk[5];
    EdenUCKeyStateRecord5 sr_comb[15];
    EdenUCKeyStateTerminators state_terminators;
} EdenUSUCHRLayout;

#pragma pack(pop)

_Static_assert(sizeof(EdenUCKeyboardTypeHeader) == 28, "UCKeyboardTypeHeader must be 28 bytes");
_Static_assert(sizeof(EdenUCKeyboardLayoutHeader) == 40, "UCKeyboardLayout header must be 40 bytes");

/* Shared numpad (0x41..0x5C) and nav/arrow/function (0x60..0x7E) key outputs. */
#define EDEN_US_COMMON_HIGH_KEYS                                                                  \
    [0x41] = '.', [0x42] = 0x001DU, [0x43] = '*', [0x45] = '+', [0x46] = 0x001CU,                 \
    [0x47] = 0x001BU, [0x48] = 0x001FU, [0x4B] = '/', [0x4C] = 0x0003U, [0x4D] = 0x001EU,         \
    [0x4E] = '-', [0x51] = '=', [0x52] = '0', [0x53] = '1', [0x54] = '2', [0x55] = '3',           \
    [0x56] = '4', [0x57] = '5', [0x58] = '6', [0x59] = '7', [0x5B] = '8', [0x5C] = '9',           \
    [0x60] = 0x0010U, [0x61] = 0x0010U, [0x62] = 0x0010U, [0x63] = 0x0010U, [0x64] = 0x0010U,     \
    [0x65] = 0x0010U, [0x66] = 0x0010U, [0x67] = 0x0010U, [0x68] = 0x0010U, [0x69] = 0x0010U,     \
    [0x6A] = 0x0010U, [0x6B] = 0x0010U, [0x6C] = 0x0010U, [0x6D] = 0x0010U, [0x6E] = 0x0010U,     \
    [0x6F] = 0x0010U, [0x70] = 0x0010U, [0x71] = 0x0010U, [0x72] = 0x0005U, [0x73] = 0x0001U,     \
    [0x74] = 0x000BU, [0x75] = 0x007FU, [0x76] = 0x0010U, [0x77] = 0x0004U, [0x78] = 0x0010U,     \
    [0x79] = 0x000CU, [0x7A] = 0x0010U, [0x7B] = 0x001CU, [0x7C] = 0x001DU, [0x7D] = 0x001FU,     \
    [0x7E] = 0x001EU

/* All unused slots initialized to EDEN_UCHR_NO_CHAR (0xFFFE). */
#define EDEN_US_UNUSED_SLOTS                                                                      \
    [0x34] = EDEN_UCHR_NO_CHAR, [0x36 ... 0x40] = EDEN_UCHR_NO_CHAR, [0x44] = EDEN_UCHR_NO_CHAR,  \
    [0x49] = EDEN_UCHR_NO_CHAR, [0x4A] = EDEN_UCHR_NO_CHAR, [0x4F] = EDEN_UCHR_NO_CHAR,           \
    [0x50] = EDEN_UCHR_NO_CHAR, [0x5A] = EDEN_UCHR_NO_CHAR, [0x5D ... 0x5F] = EDEN_UCHR_NO_CHAR,  \
    [0x7F] = EDEN_UCHR_NO_CHAR

static const EdenUSUCHRLayout s_us_uchr_layout = {
    .header = {
        .keyLayoutHeaderFormat = EDEN_UCHR_HEADER_FORMAT,
        .keyLayoutDataVersion = 0x0100U,
        .keyLayoutFeatureInfoOffset = 0U,
        .keyboardTypeCount = 1U,
        .keyboardTypeList = {{
            .keyboardTypeFirst = 0U,
            .keyboardTypeLast = 0U,
            .keyModifiersToTableNumOffset = (uint32_t)offsetof(EdenUSUCHRLayout, mod_to_table),
            .keyToCharTableIndexOffset = (uint32_t)offsetof(EdenUSUCHRLayout, k2c_index),
            .keyStateRecordsIndexOffset = (uint32_t)offsetof(EdenUSUCHRLayout, state_records_index),
            .keyStateTerminatorsOffset = (uint32_t)offsetof(EdenUSUCHRLayout, state_terminators),
            .keySequenceDataIndexOffset = 0U,
        }},
    },
    .mod_to_table = {
        .keyModifiersToTableNumFormat = EDEN_UCHR_MOD_TO_TBL_FORMAT,
        .defaultTableNum = 0U,
        .modifiersCount = 32U,
        /* Modifier bits (Carbon modifiers >> 8):
         * 0x01=cmd, 0x02=shift, 0x04=caps, 0x08=option, 0x10=control */
        .tableNum = {
            /* 0x00..0x07: no option, no control */
            0, 0, 1, 0, 2, 0, 1, 0,
            /* 0x08..0x0F: option, no control */
            3, 5, 4, 4, 7, 5, 4, 4,
            /* 0x10..0x1F: control set */
            6, 6, 6, 6, 6, 6, 6, 6,
            6, 6, 6, 6, 6, 6, 6, 6,
        },
    },
    .k2c_index = {
        .keyToCharTableIndexFormat = EDEN_UCHR_K2C_INDEX_FORMAT,
        .keyToCharTableSize = 128U,
        .keyToCharTableCount = EDEN_UCHR_TABLE_COUNT,
        .keyToCharTableOffsets = {
            (uint32_t)offsetof(EdenUSUCHRLayout, tables[0]),
            (uint32_t)offsetof(EdenUSUCHRLayout, tables[1]),
            (uint32_t)offsetof(EdenUSUCHRLayout, tables[2]),
            (uint32_t)offsetof(EdenUSUCHRLayout, tables[3]),
            (uint32_t)offsetof(EdenUSUCHRLayout, tables[4]),
            (uint32_t)offsetof(EdenUSUCHRLayout, tables[5]),
            (uint32_t)offsetof(EdenUSUCHRLayout, tables[6]),
            (uint32_t)offsetof(EdenUSUCHRLayout, tables[7]),
        },
    },
    .tables = {
        /* Table 0: Plain (and Cmd) */
        [0] = {
            [0x00] = EDEN_SR_LOWER_A, [0x01] = 's', [0x02] = 'd', [0x03] = 'f', [0x04] = 'h',
            [0x05] = 'g', [0x06] = 'z', [0x07] = 'x', [0x08] = 'c', [0x09] = 'v',
            [0x0A] = 0x00A7U, [0x0B] = 'b', [0x0C] = 'q', [0x0D] = 'w', [0x0E] = EDEN_SR_LOWER_E,
            [0x0F] = 'r', [0x10] = EDEN_SR_LOWER_Y, [0x11] = 't', [0x12] = '1', [0x13] = '2',
            [0x14] = '3', [0x15] = '4', [0x16] = '6', [0x17] = '5', [0x18] = '=', [0x19] = '9',
            [0x1A] = '7', [0x1B] = '-', [0x1C] = '8', [0x1D] = '0', [0x1E] = ']',
            [0x1F] = EDEN_SR_LOWER_O, [0x20] = EDEN_SR_LOWER_U, [0x21] = '[',
            [0x22] = EDEN_SR_LOWER_I, [0x23] = 'p', [0x24] = '\r', [0x25] = 'l', [0x26] = 'j',
            [0x27] = '\'', [0x28] = 'k', [0x29] = ';', [0x2A] = '\\', [0x2B] = ',', [0x2C] = '/',
            [0x2D] = EDEN_SR_LOWER_N, [0x2E] = 'm', [0x2F] = '.', [0x30] = '\t',
            [0x31] = EDEN_SR_SPACE, [0x32] = '`', [0x33] = 0x0008U, [0x35] = 0x001BU,
            EDEN_US_COMMON_HIGH_KEYS, EDEN_US_UNUSED_SLOTS,
        },
        /* Table 1: Shift (and Shift+CapsLock) */
        [1] = {
            [0x00] = EDEN_SR_UPPER_A, [0x01] = 'S', [0x02] = 'D', [0x03] = 'F', [0x04] = 'H',
            [0x05] = 'G', [0x06] = 'Z', [0x07] = 'X', [0x08] = 'C', [0x09] = 'V',
            [0x0A] = 0x00B1U, [0x0B] = 'B', [0x0C] = 'Q', [0x0D] = 'W', [0x0E] = EDEN_SR_UPPER_E,
            [0x0F] = 'R', [0x10] = EDEN_SR_UPPER_Y, [0x11] = 'T', [0x12] = '!', [0x13] = '@',
            [0x14] = '#', [0x15] = '$', [0x16] = '^', [0x17] = '%', [0x18] = '+', [0x19] = '(',
            [0x1A] = '&', [0x1B] = '_', [0x1C] = '*', [0x1D] = ')', [0x1E] = '}',
            [0x1F] = EDEN_SR_UPPER_O, [0x20] = EDEN_SR_UPPER_U, [0x21] = '{',
            [0x22] = EDEN_SR_UPPER_I, [0x23] = 'P', [0x24] = '\r', [0x25] = 'L', [0x26] = 'J',
            [0x27] = '"', [0x28] = 'K', [0x29] = ':', [0x2A] = '|', [0x2B] = '<', [0x2C] = '?',
            [0x2D] = EDEN_SR_UPPER_N, [0x2E] = 'M', [0x2F] = '>', [0x30] = '\t',
            [0x31] = EDEN_SR_SPACE, [0x32] = '~', [0x33] = 0x0008U, [0x35] = 0x001BU,
            EDEN_US_COMMON_HIGH_KEYS, EDEN_US_UNUSED_SLOTS,
        },
        /* Table 2: CapsLock */
        [2] = {
            [0x00] = EDEN_SR_UPPER_A, [0x01] = 'S', [0x02] = 'D', [0x03] = 'F', [0x04] = 'H',
            [0x05] = 'G', [0x06] = 'Z', [0x07] = 'X', [0x08] = 'C', [0x09] = 'V',
            [0x0A] = 0x00A7U, [0x0B] = 'B', [0x0C] = 'Q', [0x0D] = 'W', [0x0E] = EDEN_SR_UPPER_E,
            [0x0F] = 'R', [0x10] = EDEN_SR_UPPER_Y, [0x11] = 'T', [0x12] = '1', [0x13] = '2',
            [0x14] = '3', [0x15] = '4', [0x16] = '6', [0x17] = '5', [0x18] = '=', [0x19] = '9',
            [0x1A] = '7', [0x1B] = '-', [0x1C] = '8', [0x1D] = '0', [0x1E] = ']',
            [0x1F] = EDEN_SR_UPPER_O, [0x20] = EDEN_SR_UPPER_U, [0x21] = '[',
            [0x22] = EDEN_SR_UPPER_I, [0x23] = 'P', [0x24] = '\r', [0x25] = 'L', [0x26] = 'J',
            [0x27] = '\'', [0x28] = 'K', [0x29] = ';', [0x2A] = '\\', [0x2B] = ',', [0x2C] = '/',
            [0x2D] = EDEN_SR_UPPER_N, [0x2E] = 'M', [0x2F] = '.', [0x30] = '\t',
            [0x31] = EDEN_SR_SPACE, [0x32] = '`', [0x33] = 0x0008U, [0x35] = 0x001BU,
            EDEN_US_COMMON_HIGH_KEYS, EDEN_US_UNUSED_SLOTS,
        },
        /* Table 3: Option (with dead keys on e, `, i, u, n) */
        [3] = {
            [0x00] = 0x00E5U, [0x01] = 0x00DFU, [0x02] = 0x2202U, [0x03] = 0x0192U,
            [0x04] = 0x02D9U, [0x05] = 0x00A9U, [0x06] = 0x03A9U, [0x07] = 0x2248U,
            [0x08] = 0x00E7U, [0x09] = 0x221AU, [0x0A] = 0x00A7U, [0x0B] = 0x222BU,
            [0x0C] = 0x0153U, [0x0D] = 0x2211U, [0x0E] = EDEN_SR_DK_ACUTE, [0x0F] = 0x00AEU,
            [0x10] = 0x00A5U, [0x11] = 0x2020U, [0x12] = 0x00A1U, [0x13] = 0x2122U,
            [0x14] = 0x00A3U, [0x15] = 0x00A2U, [0x16] = 0x00A7U, [0x17] = 0x221EU,
            [0x18] = 0x2260U, [0x19] = 0x00AAU, [0x1A] = 0x00B6U, [0x1B] = 0x2013U,
            [0x1C] = 0x2022U, [0x1D] = 0x00BAU, [0x1E] = 0x2018U, [0x1F] = 0x00F8U,
            [0x20] = EDEN_SR_DK_UMLAUT, [0x21] = 0x201CU, [0x22] = EDEN_SR_DK_CIRC,
            [0x23] = 0x03C0U, [0x24] = '\r', [0x25] = 0x00ACU, [0x26] = 0x2206U,
            [0x27] = 0x00E6U, [0x28] = 0x02DAU, [0x29] = 0x2026U, [0x2A] = 0x00ABU,
            [0x2B] = 0x2264U, [0x2C] = 0x00F7U, [0x2D] = EDEN_SR_DK_TILDE, [0x2E] = 0x00B5U,
            [0x2F] = 0x2265U, [0x30] = '\t', [0x31] = 0x00A0U, [0x32] = EDEN_SR_DK_GRAVE,
            [0x33] = 0x0008U, [0x35] = 0x001BU,
            EDEN_US_COMMON_HIGH_KEYS, EDEN_US_UNUSED_SLOTS,
        },
        /* Table 4: Option+Shift */
        [4] = {
            [0x00] = 0x00C5U, [0x01] = 0x00CDU, [0x02] = 0x00CEU, [0x03] = 0x00CFU,
            [0x04] = 0x00D3U, [0x05] = 0x02DDU, [0x06] = 0x00B8U, [0x07] = 0x02DBU,
            [0x08] = 0x00C7U, [0x09] = 0x25CAU, [0x0A] = 0x00B1U, [0x0B] = 0x0131U,
            [0x0C] = 0x0152U, [0x0D] = 0x201EU, [0x0E] = 0x00B4U, [0x0F] = 0x2030U,
            [0x10] = 0x00C1U, [0x11] = 0x02C7U, [0x12] = 0x2044U, [0x13] = 0x20ACU,
            [0x14] = 0x2039U, [0x15] = 0x203AU, [0x16] = 0xFB02U, [0x17] = 0xFB01U,
            [0x18] = 0x00B1U, [0x19] = 0x00B7U, [0x1A] = 0x2021U, [0x1B] = 0x2014U,
            [0x1C] = 0x00B0U, [0x1D] = 0x201AU, [0x1E] = 0x2019U, [0x1F] = 0x00D8U,
            [0x20] = 0x00A8U, [0x21] = 0x201DU, [0x22] = 0x02C6U, [0x23] = 0x220FU,
            [0x24] = '\r', [0x25] = 0x00D2U, [0x26] = 0x00D4U, [0x27] = 0x00C6U,
            [0x28] = 0xF8FFU, [0x29] = 0x00DAU, [0x2A] = 0x00BBU, [0x2B] = 0x00AFU,
            [0x2C] = 0x00BFU, [0x2D] = 0x02DCU, [0x2E] = 0x00C2U, [0x2F] = 0x02D8U,
            [0x30] = '\t', [0x31] = 0x00A0U, [0x32] = 0x0060U, [0x33] = 0x0008U,
            [0x35] = 0x001BU,
            EDEN_US_COMMON_HIGH_KEYS, EDEN_US_UNUSED_SLOTS,
        },
        /* Table 5: Cmd+Option (non-dead spacing accents) */
        [5] = {
            [0x00] = 0x00E5U, [0x01] = 0x00DFU, [0x02] = 0x2202U, [0x03] = 0x0192U,
            [0x04] = 0x02D9U, [0x05] = 0x00A9U, [0x06] = 0x03A9U, [0x07] = 0x2248U,
            [0x08] = 0x00E7U, [0x09] = 0x221AU, [0x0A] = 0x00A7U, [0x0B] = 0x222BU,
            [0x0C] = 0x0153U, [0x0D] = 0x2211U, [0x0E] = 0x00B4U, [0x0F] = 0x00AEU,
            [0x10] = 0x00A5U, [0x11] = 0x2020U, [0x12] = 0x00A1U, [0x13] = 0x2122U,
            [0x14] = 0x00A3U, [0x15] = 0x00A2U, [0x16] = 0x00A7U, [0x17] = 0x221EU,
            [0x18] = 0x2260U, [0x19] = 0x00AAU, [0x1A] = 0x00B6U, [0x1B] = 0x2013U,
            [0x1C] = 0x2022U, [0x1D] = 0x00BAU, [0x1E] = 0x2018U, [0x1F] = 0x00F8U,
            [0x20] = 0x00A8U, [0x21] = 0x201CU, [0x22] = 0x02C6U, [0x23] = 0x03C0U,
            [0x24] = '\r', [0x25] = 0x00ACU, [0x26] = 0x2206U, [0x27] = 0x00E6U,
            [0x28] = 0x02DAU, [0x29] = 0x2026U, [0x2A] = 0x00ABU, [0x2B] = 0x2264U,
            [0x2C] = 0x00F7U, [0x2D] = 0x02DCU, [0x2E] = 0x00B5U, [0x2F] = 0x2265U,
            [0x30] = '\t', [0x31] = 0x00A0U, [0x32] = 0x0060U, [0x33] = 0x0008U,
            [0x35] = 0x001BU,
            EDEN_US_COMMON_HIGH_KEYS, EDEN_US_UNUSED_SLOTS,
        },
        /* Table 6: Control */
        [6] = {
            [0x00] = 0x0001U, [0x01] = 0x0013U, [0x02] = 0x0004U, [0x03] = 0x0006U,
            [0x04] = 0x0008U, [0x05] = 0x0007U, [0x06] = 0x001AU, [0x07] = 0x0018U,
            [0x08] = 0x0003U, [0x09] = 0x0016U, [0x0A] = '0', [0x0B] = 0x0002U,
            [0x0C] = 0x0011U, [0x0D] = 0x0017U, [0x0E] = 0x0005U, [0x0F] = 0x0012U,
            [0x10] = 0x0019U, [0x11] = 0x0014U, [0x12] = '1', [0x13] = '2', [0x14] = '3',
            [0x15] = '4', [0x16] = '6', [0x17] = '5', [0x18] = '=', [0x19] = '9', [0x1A] = '7',
            [0x1B] = 0x001FU, [0x1C] = '8', [0x1D] = '0', [0x1E] = 0x001DU, [0x1F] = 0x000FU,
            [0x20] = 0x0015U, [0x21] = 0x001BU, [0x22] = 0x0009U, [0x23] = 0x0010U, [0x24] = '\r',
            [0x25] = 0x000CU, [0x26] = 0x000AU, [0x27] = '\'', [0x28] = 0x000BU, [0x29] = ';',
            [0x2A] = 0x001CU, [0x2B] = ',', [0x2C] = '/', [0x2D] = 0x000EU, [0x2E] = 0x000DU,
            [0x2F] = '.', [0x30] = '\t', [0x31] = ' ', [0x32] = '`', [0x33] = 0x0008U,
            [0x35] = 0x001BU,
            EDEN_US_COMMON_HIGH_KEYS, EDEN_US_UNUSED_SLOTS,
        },
        /* Table 7: Option+CapsLock */
        [7] = {
            [0x00] = 0x00C5U, [0x01] = 0x00DFU, [0x02] = 0x2202U, [0x03] = 0x0192U,
            [0x04] = 0x02D9U, [0x05] = 0x00A9U, [0x06] = 0x03A9U, [0x07] = 0x2248U,
            [0x08] = 0x00C7U, [0x09] = 0x221AU, [0x0A] = 0x00A7U, [0x0B] = 0x222BU,
            [0x0C] = 0x0152U, [0x0D] = 0x2211U, [0x0E] = EDEN_SR_DK_ACUTE, [0x0F] = 0x00AEU,
            [0x10] = 0x00A5U, [0x11] = 0x2020U, [0x12] = 0x00A1U, [0x13] = 0x2122U,
            [0x14] = 0x00A3U, [0x15] = 0x00A2U, [0x16] = 0x00A7U, [0x17] = 0x221EU,
            [0x18] = 0x2260U, [0x19] = 0x00AAU, [0x1A] = 0x00B6U, [0x1B] = 0x2013U,
            [0x1C] = 0x2022U, [0x1D] = 0x00BAU, [0x1E] = 0x2018U, [0x1F] = 0x00D8U,
            [0x20] = EDEN_SR_DK_UMLAUT, [0x21] = 0x201CU, [0x22] = EDEN_SR_DK_CIRC,
            [0x23] = 0x03C0U, [0x24] = '\r', [0x25] = 0x00ACU, [0x26] = 0x2206U,
            [0x27] = 0x00C6U, [0x28] = 0x02DAU, [0x29] = 0x2026U, [0x2A] = 0x00ABU,
            [0x2B] = 0x2264U, [0x2C] = 0x00F7U, [0x2D] = EDEN_SR_DK_TILDE, [0x2E] = 0x00B5U,
            [0x2F] = 0x2265U, [0x30] = '\t', [0x31] = 0x00A0U, [0x32] = EDEN_SR_DK_GRAVE,
            [0x33] = 0x0008U, [0x35] = 0x001BU,
            EDEN_US_COMMON_HIGH_KEYS, EDEN_US_UNUSED_SLOTS,
        },
    },
    .state_records_index = {
        .keyStateRecordsIndexFormat = EDEN_UCHR_STATE_REC_FORMAT,
        .keyStateRecordCount = EDEN_UCHR_STATE_RECS,
        .keyStateRecordOffsets = {
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_dk[0]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_dk[1]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_dk[2]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_dk[3]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_dk[4]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[0]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[1]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[2]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[3]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[4]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[5]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[6]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[7]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[8]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[9]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[10]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[11]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[12]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[13]),
            (uint32_t)offsetof(EdenUSUCHRLayout, sr_comb[14]),
        },
    },
    .sr_dk = {
        { EDEN_UCHR_NO_CHAR, EDEN_DK_ACUTE,  0, EDEN_UCHR_STATE_ENTRY_TERM },
        { EDEN_UCHR_NO_CHAR, EDEN_DK_GRAVE,  0, EDEN_UCHR_STATE_ENTRY_TERM },
        { EDEN_UCHR_NO_CHAR, EDEN_DK_CIRC,   0, EDEN_UCHR_STATE_ENTRY_TERM },
        { EDEN_UCHR_NO_CHAR, EDEN_DK_UMLAUT, 0, EDEN_UCHR_STATE_ENTRY_TERM },
        { EDEN_UCHR_NO_CHAR, EDEN_DK_TILDE,  0, EDEN_UCHR_STATE_ENTRY_TERM },
    },
    .sr_comb = {
        /* 0: 'a' */
        { 'a', 0, 5, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00E1U }, { EDEN_DK_GRAVE, 0x00E0U }, { EDEN_DK_CIRC, 0x00E2U },
            { EDEN_DK_UMLAUT, 0x00E4U }, { EDEN_DK_TILDE, 0x00E3U },
        }},
        /* 1: 'e' */
        { 'e', 0, 4, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00E9U }, { EDEN_DK_GRAVE, 0x00E8U }, { EDEN_DK_CIRC, 0x00EAU },
            { EDEN_DK_UMLAUT, 0x00EBU }, { 0, 0 },
        }},
        /* 2: 'i' */
        { 'i', 0, 4, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00EDU }, { EDEN_DK_GRAVE, 0x00ECU }, { EDEN_DK_CIRC, 0x00EEU },
            { EDEN_DK_UMLAUT, 0x00EFU }, { 0, 0 },
        }},
        /* 3: 'o' */
        { 'o', 0, 5, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00F3U }, { EDEN_DK_GRAVE, 0x00F2U }, { EDEN_DK_CIRC, 0x00F4U },
            { EDEN_DK_UMLAUT, 0x00F6U }, { EDEN_DK_TILDE, 0x00F5U },
        }},
        /* 4: 'u' */
        { 'u', 0, 4, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00FAU }, { EDEN_DK_GRAVE, 0x00F9U }, { EDEN_DK_CIRC, 0x00FBU },
            { EDEN_DK_UMLAUT, 0x00FCU }, { 0, 0 },
        }},
        /* 5: 'y' */
        { 'y', 0, 1, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_UMLAUT, 0x00FFU }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 },
        }},
        /* 6: 'n' */
        { 'n', 0, 1, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_TILDE, 0x00F1U }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 },
        }},
        /* 7: ' ' */
        { ' ', 0, 5, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00B4U }, { EDEN_DK_GRAVE, 0x0060U }, { EDEN_DK_CIRC, 0x02C6U },
            { EDEN_DK_UMLAUT, 0x00A8U }, { EDEN_DK_TILDE, 0x02DCU },
        }},
        /* 8: 'A' */
        { 'A', 0, 5, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00C1U }, { EDEN_DK_GRAVE, 0x00C0U }, { EDEN_DK_CIRC, 0x00C2U },
            { EDEN_DK_UMLAUT, 0x00C4U }, { EDEN_DK_TILDE, 0x00C3U },
        }},
        /* 9: 'E' */
        { 'E', 0, 4, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00C9U }, { EDEN_DK_GRAVE, 0x00C8U }, { EDEN_DK_CIRC, 0x00CAU },
            { EDEN_DK_UMLAUT, 0x00CBU }, { 0, 0 },
        }},
        /* 10: 'I' */
        { 'I', 0, 4, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00CDU }, { EDEN_DK_GRAVE, 0x00CCU }, { EDEN_DK_CIRC, 0x00CEU },
            { EDEN_DK_UMLAUT, 0x00CFU }, { 0, 0 },
        }},
        /* 11: 'O' */
        { 'O', 0, 5, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00D3U }, { EDEN_DK_GRAVE, 0x00D2U }, { EDEN_DK_CIRC, 0x00D4U },
            { EDEN_DK_UMLAUT, 0x00D6U }, { EDEN_DK_TILDE, 0x00D5U },
        }},
        /* 12: 'U' */
        { 'U', 0, 4, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_ACUTE, 0x00DAU }, { EDEN_DK_GRAVE, 0x00D9U }, { EDEN_DK_CIRC, 0x00DBU },
            { EDEN_DK_UMLAUT, 0x00DCU }, { 0, 0 },
        }},
        /* 13: 'Y' */
        { 'Y', 0, 1, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_UMLAUT, 0x0178U }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 },
        }},
        /* 14: 'N' */
        { 'N', 0, 1, EDEN_UCHR_STATE_ENTRY_TERM, {
            { EDEN_DK_TILDE, 0x00D1U }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 },
        }},
    },
    .state_terminators = {
        .keyStateTerminatorsFormat = EDEN_UCHR_STATE_TERM_FORMAT,
        .keyStateTerminatorCount = EDEN_UCHR_TERM_COUNT,
        .keyStateTerminators = { 0x00B4U, 0x0060U, 0x02C6U, 0x00A8U, 0x02DCU },
        .pad = 0U,
    },
};

#endif /* EDEN_CARBON_US_UCHR_LAYOUT_H */
