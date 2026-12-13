#include "HIServices.h"

/* No accessibility daemon or trust store exists in the guest, so no process is trusted. */
unsigned char AXAPIEnabled(void) { return 0; }
unsigned char AXIsProcessTrusted(void) { return 0; }
unsigned char AXIsProcessTrustedWithOptions(const void *options) { (void)options; return 0; }
