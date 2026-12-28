// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOSERVICE_H
#define _HOST_IOKIT_IOSERVICE_H

#include <libkern/c++/OSObject.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSData.h>
#include <IOKit/IOTypes.h>
#include <vector>
#include <string>

class IOWorkLoop;
class IONotifier;
class IOService;

struct IORegistryPlane {
    const char *name;
};
extern const IORegistryPlane *gIOServicePlane;

class OSIterator : public OSObject {
    OSDeclareDefaultStructors(OSIterator) std::vector<OSObject *> fItems;
    size_t fIdx{0};

  public:
    void addItem(OSObject *o) {
        if (o) {
            o->retain();
            fItems.push_back(o);
        }
    }
    virtual OSObject *getNextObject() {
        if (fIdx < fItems.size())
            return fItems[fIdx++];
        return NULL;
    }
    virtual void reset() {
        fIdx = 0;
    }
    virtual void free() override {
        for (auto *o : fItems)
            o->release();
        fItems.clear();
        OSObject::free();
    }
};

class IORegistryEntry : public OSObject {
  OSDeclareDefaultStructors(IORegistryEntry) protected : OSDictionary *fProps;
    std::string fName;
    std::string fLocation;
    IORegistryEntry *fParent;
    std::vector<IORegistryEntry *> fChildren;

  public:
    virtual bool init(OSDictionary *dict = NULL) {
        if (!OSObject::init())
            return false;
        fProps = dict ? OSDictionary::withDictionary(dict) : OSDictionary::withCapacity(8);
        return fProps != NULL;
    }
    virtual void free() override {
        if (fProps) {
            fProps->release();
            fProps = NULL;
        }
        OSObject::free();
    }
    virtual void setName(const char *name, const IORegistryPlane *plane = NULL) {
        (void)plane;
        fName = name ? name : "";
    }
    virtual const char *getName(const IORegistryPlane *plane = NULL) const {
        (void)plane;
        return fName.c_str();
    }
    virtual void setLocation(const char *loc, const IORegistryPlane *plane = NULL) {
        (void)plane;
        fLocation = loc ? loc : "";
    }
    virtual const char *getLocation(const IORegistryPlane *plane = NULL) const {
        (void)plane;
        return fLocation.c_str();
    }
    virtual bool setProperty(const char *aKey, OSObject *anObject) {
        if (!fProps)
            fProps = OSDictionary::withCapacity(8);
        return fProps->setObject(aKey, anObject);
    }
    virtual bool setProperty(const OSSymbol *aKey, OSObject *anObject) {
        return aKey ? setProperty(aKey->getCStringNoCopy(), anObject) : false;
    }
    virtual bool setProperty(const char *aKey, const char *aString) {
        OSString *s = OSString::withCString(aString ? aString : "");
        bool ok = setProperty(aKey, s);
        s->release();
        return ok;
    }
    virtual bool setProperty(const char *aKey, bool aBoolean) {
        OSBoolean *b = OSBoolean::withBoolean(aBoolean);
        bool ok = setProperty(aKey, b);
        b->release();
        return ok;
    }
    virtual bool setProperty(const char *aKey, unsigned long long aValue,
                             unsigned int aNumberOfBits) {
        OSNumber *n = OSNumber::withNumber(aValue, aNumberOfBits);
        bool ok = setProperty(aKey, n);
        n->release();
        return ok;
    }
    virtual bool setProperty(const char *aKey, void *bytes, unsigned int length) {
        OSData *d = OSData::withBytes(bytes, length);
        bool ok = setProperty(aKey, d);
        d->release();
        return ok;
    }
    virtual OSObject *getProperty(const char *aKey) const {
        return fProps ? fProps->getObject(aKey) : NULL;
    }
    virtual OSObject *getProperty(const OSSymbol *aKey) const {
        return aKey ? getProperty(aKey->getCStringNoCopy()) : NULL;
    }
    virtual OSObject *copyProperty(const char *aKey) const {
        OSObject *o = getProperty(aKey);
        if (o)
            o->retain();
        return o;
    }
    virtual OSObject *copyProperty(const OSSymbol *aKey) const {
        return aKey ? copyProperty(aKey->getCStringNoCopy()) : NULL;
    }
    virtual void removeProperty(const char *aKey) {
        if (fProps)
            fProps->removeObject(aKey);
    }
    virtual bool attachToParent(IORegistryEntry *parent, const IORegistryPlane *plane) {
        (void)plane;
        if (!parent)
            return false;
        fParent = parent;
        parent->fChildren.push_back(this);
        this->retain();
        return true;
    }
    virtual void detachFromParent(IORegistryEntry *parent, const IORegistryPlane *plane) {
        (void)plane;
        if (!parent)
            return;
        for (auto it = parent->fChildren.begin(); it != parent->fChildren.end(); ++it) {
            if (*it == this) {
                parent->fChildren.erase(it);
                this->release();
                break;
            }
        }
        if (fParent == parent)
            fParent = NULL;
    }
    virtual IORegistryEntry *getParentEntry(const IORegistryPlane *plane) const {
        (void)plane;
        return fParent;
    }
    virtual OSIterator *getChildIterator(const IORegistryPlane *plane) const {
        (void)plane;
        OSIterator *it = new OSIterator();
        for (auto *c : fChildren)
            it->addItem(c);
        return it;
    }
};

enum {
    kIOServiceSynchronous = 0x00000001,
    kIOServiceAsynchronous = 0x00000002,
    kIOServiceRequired = 0x00000004
};

class IOService : public IORegistryEntry {
  OSDeclareDefaultStructors(IOService) protected : IOService *fProviderService;
    IOService *fOpenClient;
    bool fTerminated;
    bool fRegistered;

  public:
    virtual bool init(OSDictionary *dictionary = NULL) override {
        return IORegistryEntry::init(dictionary);
    }
    virtual bool attach(IOService *provider) {
        if (!provider)
            return false;
        fProviderService = provider;
        return attachToParent(provider, gIOServicePlane);
    }
    virtual void detach(IOService *provider) {
        if (!provider)
            return;
        if (fProviderService == provider)
            fProviderService = NULL;
        detachFromParent(provider, gIOServicePlane);
    }
    virtual IOService *getProvider() const {
        return fProviderService;
    }
    virtual IOService *probe(IOService *provider, SInt32 *score) {
        (void)provider;
        (void)score;
        return this;
    }
    virtual bool start(IOService *provider) {
        (void)provider;
        return true;
    }
    virtual void stop(IOService *provider) {
        (void)provider;
    }
    virtual void registerService(IOOptionBits options = 0) {
        (void)options;
        fRegistered = true;
    }
    virtual bool open(IOService *forClient, IOOptionBits options = 0, void *arg = NULL) {
        (void)options;
        (void)arg;
        if (fOpenClient && fOpenClient != forClient)
            return false;
        fOpenClient = forClient;
        return true;
    }
    virtual void close(IOService *forClient, IOOptionBits options = 0) {
        (void)options;
        if (fOpenClient == forClient)
            fOpenClient = NULL;
    }
    virtual bool isOpen(const IOService *forClient = NULL) const {
        return forClient ? (fOpenClient == forClient) : (fOpenClient != NULL);
    }
    virtual bool handleOpen(IOService *forClient, IOOptionBits options, void *arg) {
        return open(forClient, options, arg);
    }
    virtual void handleClose(IOService *forClient, IOOptionBits options) {
        close(forClient, options);
    }
    virtual bool handleIsOpen(const IOService *forClient) const {
        return isOpen(forClient);
    }
    virtual bool terminate(IOOptionBits options = 0) {
        (void)options;
        fTerminated = true;
        return true;
    }
    virtual bool finalize(IOOptionBits options) {
        (void)options;
        return true;
    }
    virtual bool requestTerminate(IOService *provider, IOOptionBits options) {
        (void)provider;
        (void)options;
        return true;
    }
    virtual bool willTerminate(IOService *provider, IOOptionBits options) {
        (void)provider;
        (void)options;
        return true;
    }
    virtual bool didTerminate(IOService *provider, IOOptionBits options, bool *defer) {
        (void)provider;
        (void)options;
        if (defer)
            *defer = false;
        return true;
    }
    virtual bool isInactive() const {
        return fTerminated;
    }
    virtual IOReturn message(UInt32 type, IOService *provider, void *argument = NULL) {
        (void)type;
        (void)provider;
        (void)argument;
        return kIOReturnSuccess;
    }
    virtual IOReturn messageClients(UInt32 type, void *argument = NULL, vm_size_t argSize = 0) {
        (void)type;
        (void)argument;
        (void)argSize;
        return kIOReturnSuccess;
    }
    virtual bool matchPropertyTable(OSDictionary *table) {
        (void)table;
        return true;
    }
    virtual bool matchPropertyTable(OSDictionary *table, SInt32 *score) {
        (void)table;
        (void)score;
        return true;
    }
    virtual IOWorkLoop *getWorkLoop() const {
        return NULL;
    }
    virtual bool compareProperty(OSDictionary *matching, const char *key) {
        OSObject *a = getProperty(key);
        OSObject *b = matching ? matching->getObject(key) : NULL;
        if (!b)
            return true;
        if (!a)
            return false;
        return a->isEqualTo(b);
    }
    static void PMinit() {}
    static void PMstop() {}
    static bool joinPMtree(IOService *) {
        return true;
    }
};

#endif
