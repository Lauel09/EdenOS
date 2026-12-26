// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IONOTIFIER_H
#define _HOST_IOKIT_IONOTIFIER_H
#include <libkern/c++/OSObject.h>
class IONotifier : public OSObject {
  OSDeclareDefaultStructors(IONotifier) public : virtual void remove() {
        release();
    }
    virtual bool disable() {
        return true;
    }
    virtual void enable(bool was) {
        (void)was;
    }
};
#endif
