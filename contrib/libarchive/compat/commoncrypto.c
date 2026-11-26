/*-
 * ravynOS: CommonCrypto shim retired (sprint 9, D3).
 *
 * Apple's libarchive uses CommonCrypto for WinZip AES encrypted zip/XAR.
 * On macOS those symbols come from libSystem.B, which re-exports
 * /usr/lib/system/libcommonCrypto.dylib.  ravynOS now ships a clean-room
 * libcommonCrypto.dylib with the same re-export, so the shim that returned
 * kCCParamError is no longer used: libarchive links the real CC* symbols.
 *
 * This translation unit is intentionally empty of symbols so that the stale
 * entry in tools/tests/B3-build.sh still compiles harmlessly.  The C2 build
 * entry was removed (BSD/lib/libarchive/Makefile -> tools/tests/C2-build.sh).
 * Apple: MacOSX.sdk/usr/lib/system/libcommonCrypto.tbd; host bsdtar
 * --format zip --options zip:encryption=aes256 probe (tools/tests/D3-*).
 */
