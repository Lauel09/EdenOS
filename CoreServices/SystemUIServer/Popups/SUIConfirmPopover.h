/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUIConfirmPopover.h -- Confirmation dialog popover for Restart and Shut Down.
 */
#ifndef SUI_CONFIRM_POPOVER_H
#define SUI_CONFIRM_POPOVER_H

#include "SUIPopoverHost.h"

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_CONFIRM_POPOVER_WIDTH_PT 360.0

typedef enum SUIConfirmAction {
    SUI_CONFIRM_NONE = 0,
    SUI_CONFIRM_RESTART = 1,
    SUI_CONFIRM_SHUTDOWN = 2
} SUIConfirmAction;

typedef enum SUIConfirmTarget {
    SUI_CONFIRM_TARGET_NONE = -1,
    SUI_CONFIRM_TARGET_CANCEL = 0,
    SUI_CONFIRM_TARGET_ACCEPT = 1,
    SUI_CONFIRM_TARGET_COUNT = 2
} SUIConfirmTarget;

typedef struct SUIConfirmBackendOps {
    void *ctx;
    void (*onConfirm)(void *ctx, int action);
    void (*onCancel)(void *ctx);
} SUIConfirmBackendOps;

typedef struct SUIConfirmPopoverConfig {
    const SUIConfirmBackendOps *backend;
    int initialAction; /* SUIConfirmAction */
} SUIConfirmPopoverConfig;

typedef struct SUIConfirmLayout {
    bool valid;
    double widthPt;
    double totalHeightPt;
    double cornerRadiusPt;
    double paddingXPt;
    double paddingYPt;
    HSUIRectPt titleRectPt;
    HSUIRectPt messageRectPt;
    HSUIRectPt cancelRectPt;
    HSUIRectPt acceptRectPt;
    HSUIRectPt targetRectsPt[SUI_CONFIRM_TARGET_COUNT];
} SUIConfirmLayout;

typedef struct SUIConfirmPopover SUIConfirmPopover;

SUIConfirmPopover *SUIConfirmPopoverCreate(const SUIConfirmPopoverConfig *config);
void SUIConfirmPopoverDestroy(SUIConfirmPopover *popover);
SUIPopoverProvider SUIConfirmPopoverMakeProvider(SUIConfirmPopover *popover);

void SUIConfirmPopoverSetAction(SUIConfirmPopover *popover, int action);
int SUIConfirmPopoverGetAction(const SUIConfirmPopover *popover);
bool SUIConfirmPopoverGetLastLayout(const SUIConfirmPopover *popover,
                                    SUIConfirmLayout *outLayout);

#ifdef __cplusplus
}
#endif

#endif /* SUI_CONFIRM_POPOVER_H */
