/* SPDX-License-Identifier: MPL-2.0 */
/* Host-pinned private CoreFoundation constants (F49). Both host symbols hold
 * pointers to sandbox extension class names, not CF objects; the probe
 * tools/tests/F49-cf-private-keys.c pins the values. */

const char *kCFPreferencesSandboxExtensionRead = "com.apple.cfprefsd.read";
const char *kCFPreferencesSandboxExtensionWrite = "com.apple.cfprefsd.read-write";
