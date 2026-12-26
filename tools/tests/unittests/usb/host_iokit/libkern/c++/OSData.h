// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_LIBKERN_OSDATA_H
#define _HOST_LIBKERN_OSDATA_H

#include <libkern/c++/OSObject.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

class OSData : public OSObject {
    OSDeclareDefaultStructors(OSData) void *fBytes = NULL;
    unsigned int fLen = 0;

  public:
    static OSData *withBytes(const void *bytes, unsigned int numBytes) {
        OSData *d = new OSData();
        d->fLen = numBytes;
        if (numBytes) {
            d->fBytes = malloc(numBytes);
            if (!d->fBytes) {
                d->release();
                return NULL;
            }
            if (bytes)
                memcpy(d->fBytes, bytes, numBytes);
            else
                memset(d->fBytes, 0, numBytes);
        }
        return d;
    }
    const void *getBytesNoCopy() const {
        return fBytes;
    }
    unsigned int getLength() const {
        return fLen;
    }
    virtual void free() override {
        if (fBytes) {
            ::free(fBytes);
            fBytes = NULL;
        }
        OSObject::free();
    }
};

class OSNumber : public OSObject {
    OSDeclareDefaultStructors(OSNumber) uint64_t fVal = 0;
    unsigned int fBits = 32;

  public:
    static OSNumber *withNumber(unsigned long long value, unsigned int numberOfBits) {
        OSNumber *n = new OSNumber();
        n->fVal = value;
        n->fBits = numberOfBits;
        return n;
    }
    uint8_t unsigned8BitValue() const {
        return (uint8_t)fVal;
    }
    uint16_t unsigned16BitValue() const {
        return (uint16_t)fVal;
    }
    uint32_t unsigned32BitValue() const {
        return (uint32_t)fVal;
    }
    uint64_t unsigned64BitValue() const {
        return fVal;
    }
};

class OSString : public OSObject {
    OSDeclareDefaultStructors(OSString) char *fStr = NULL;

  public:
    static OSString *withCString(const char *s) {
        OSString *o = new OSString();
        o->fStr = strdup(s ? s : "");
        return o;
    }
    const char *getCStringNoCopy() const {
        return fStr ? fStr : "";
    }
    unsigned int getLength() const {
        return fStr ? (unsigned int)strlen(fStr) : 0;
    }
    bool isEqualTo(const char *s) const {
        return s && fStr && strcmp(fStr, s) == 0;
    }
    bool isEqualTo(const OSString *s) const {
        return s && isEqualTo(s->getCStringNoCopy());
    }
    virtual void free() override {
        if (fStr) {
            ::free(fStr);
            fStr = NULL;
        }
        OSObject::free();
    }
};

class OSSymbol : public OSString {
  OSDeclareDefaultStructors(OSSymbol) public : static const OSSymbol *withCString(const char *s) {
        OSSymbol *o = new OSSymbol();
        o->initWithCString(s);
        return o;
    }
    static const OSSymbol *withCStringNoCopy(const char *s) {
        return withCString(s);
    }
    void initWithCString(const char *s);
    const char *getCStringNoCopy() const {
        return fSym ? fSym : "";
    }
    bool isEqualTo(const char *s) const {
        return s && fSym && strcmp(fSym, s) == 0;
    }
    bool isEqualTo(const OSSymbol *s) const {
        return s && isEqualTo(s->getCStringNoCopy());
    }
    virtual void free() override {
        if (fSym) {
            ::free(fSym);
            fSym = NULL;
        }
        OSObject::free();
    }

  private:
    char *fSym = NULL;
};

class OSBoolean : public OSObject {
    OSDeclareDefaultStructors(OSBoolean) bool fVal = false;

  public:
    bool getValue() const {
        return fVal;
    }
    bool isTrue() const {
        return fVal;
    }
    bool isFalse() const {
        return !fVal;
    }
    static OSBoolean *withBoolean(bool v) {
        OSBoolean *b = new OSBoolean();
        b->fVal = v;
        return b;
    }
};

extern OSBoolean *kOSBooleanTrue;
extern OSBoolean *kOSBooleanFalse;

#endif
