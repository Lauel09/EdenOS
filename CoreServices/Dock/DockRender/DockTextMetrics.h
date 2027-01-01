/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockTextMetrics.h -- CoreText measurement shared with DockCore.
 *
 * Pure measurement (no AppKit, no views) so hover labels can be laid out by
 * the pure Swift layout engine before the renderer rasterizes the cartouche.
 */

#ifndef DOCK_TEXT_METRICS_H
#define DOCK_TEXT_METRICS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Measures a single line of the Dock's system UI font (logical points).
 * `text` is UTF-8.  Either out pointer may be NULL. */
void DockMeasureLabelText(const char *text, double fontSize, int bold,
                          double *outWidth, double *outHeight);

/* Padding added around hover-label text to form the cartouche quad, in
 * logical points.  Shared by DockCore (layout) and DockRender (texture). */
#define DOCK_LABEL_PAD_X_PT 10.0
#define DOCK_LABEL_PAD_Y_PT 4.0

#ifdef __cplusplus
}
#endif

#endif /* DOCK_TEXT_METRICS_H */
