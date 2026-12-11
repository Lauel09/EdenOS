/*
 * IOUSBFamily.cpp - globals declared in USBTracepoints.h. Zero defaults:
 * no tracepoints, no debug logging, until a boot-arg/sysctl sets flags.
 */

#include <IOKit/usb/USBTracepoints.h>

UInt32 gUSBStackDebugFlags = 0;
UInt32 gEHCIBandwidthLogLevel = 0;
UInt32 gEHCIRLvalue = 0;
UInt32 gXHCIEPlimit = 0;
