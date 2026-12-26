/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * NSTextAlignmentSupport.h -- per-architecture public NSTextAlignment values
 * and the arch-independent archived alignment conversion used by AppKit and
 * UIFoundation archives (NSCellFlags2 bits 26..28, NSParagraphStyle NSAlignment).
 */
#ifndef EDEN_NSTEXT_ALIGNMENT_SUPPORT_H
#define EDEN_NSTEXT_ALIGNMENT_SUPPORT_H

#ifndef EDEN_TARGET_ABI_USES_IOS_VALUES
#if defined(__arm64__) || defined(__aarch64__)
#define EDEN_TARGET_ABI_USES_IOS_VALUES 1
#else
#define EDEN_TARGET_ABI_USES_IOS_VALUES 0
#endif
#endif

#ifndef EDEN_NSTEXT_ALIGNMENT_DEFINED
#define EDEN_NSTEXT_ALIGNMENT_DEFINED 1
typedef NSInteger NSTextAlignment;
enum {
    NSTextAlignmentLeft = 0,
#if EDEN_TARGET_ABI_USES_IOS_VALUES
    NSTextAlignmentCenter = 1,
    NSTextAlignmentRight = 2,
#else
    NSTextAlignmentRight = 1,
    NSTextAlignmentCenter = 2,
#endif
    NSTextAlignmentJustified = 3,
    NSTextAlignmentNatural = 4,
};
#endif

/* Archived alignment is always the legacy NeXT/archive encoding: Right=1,
   Center=2, on every architecture. */
static inline NSTextAlignment NSTextAlignmentFromArchivedValue(NSInteger archivedValue) {
    switch (archivedValue) {
    case 1:
        return NSTextAlignmentRight;
    case 2:
        return NSTextAlignmentCenter;
    default:
        return (NSTextAlignment)archivedValue;
    }
}

static inline NSInteger NSTextAlignmentToArchivedValue(NSTextAlignment alignment) {
    switch (alignment) {
    case NSTextAlignmentRight:
        return 1;
    case NSTextAlignmentCenter:
        return 2;
    default:
        return (NSInteger)alignment;
    }
}

#endif
