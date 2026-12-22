/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioUnit.framework umbrella library.
 * Re-exports AudioToolbox so AudioComponent*, AudioUnit*, AudioOutputUnit*,
 * and MusicDevice* symbols resolve through AudioUnit.framework as on macOS.
 */

const unsigned char AudioUnitVersionString[] __attribute__((visibility("default"))) =
    "@(#)PROGRAM:AudioUnit  PROJECT:EdenOS-1\n";
const double AudioUnitVersionNumber __attribute__((visibility("default"))) = 1.0;
