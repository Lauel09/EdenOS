// SPDX-License-Identifier: MPL-2.0
// Compatibility placeholder for EdenOS Swift runtime shim dylibs
// (libswift_errno and libswiftCompatibilitySpan re-export the real runtime
// symbols from libswiftDarwin / libswiftCore; this keeps the dylib non-empty).

void __eden_span_stub(void) {}
