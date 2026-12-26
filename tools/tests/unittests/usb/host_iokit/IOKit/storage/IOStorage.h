// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_STORAGE_IOSTORAGE_H
#define _HOST_IOKIT_STORAGE_IOSTORAGE_H
#include <IOKit/storage/IOMedia.h>
class IOStorage {
  public:
    static void complete(IOStorageCompletion *completion, IOReturn status, UInt64 actualByteCount) {
        if (completion && completion->action)
            completion->action(completion->target, completion->parameter, status, actualByteCount);
    }
};
#endif
