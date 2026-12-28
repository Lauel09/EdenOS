/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef __MIDIDriver_h__
#define __MIDIDriver_h__
#include <CoreMIDI/MIDIServices.h>
#ifdef __cplusplus
extern "C" {
#endif
extern OSStatus MIDIEndpointSetRefCons(MIDIEndpointRef endpt, void *ref1, void *ref2);
extern OSStatus MIDIEndpointGetRefCons(MIDIEndpointRef endpt, void **ref1, void **ref2);
#ifdef __cplusplus
}
#endif
#endif
