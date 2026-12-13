/* SPDX-License-Identifier: MPL-2.0 */
/* Host-SDK libunwind exports that LLVM 17 libunwind lacks; facts in
   Docs/compat/C46.md. */
#include <libunwind.h>

int unw_resume_with_frames_walked(unw_cursor_t *cursor, unsigned walked_frames) {
  (void)walked_frames;
  return unw_resume(cursor);
}

int __unw_is_pointer_auth_enabled(void) {
#if defined(__arm64e__)
  return 1;
#else
  return 0;
#endif
}
