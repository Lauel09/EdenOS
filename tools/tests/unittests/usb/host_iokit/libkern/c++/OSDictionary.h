// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_LIBKERN_OSDICTIONARY_H
#define _HOST_LIBKERN_OSDICTIONARY_H

#include <libkern/c++/OSData.h>
#include <string>
#include <map>
#include <vector>

class OSDictionary : public OSObject {
    OSDeclareDefaultStructors(OSDictionary) std::map<std::string, OSObject *> fMap;

  public:
    static OSDictionary *withCapacity(unsigned int cap = 8) {
        (void)cap;
        return new OSDictionary();
    }
    static OSDictionary *withDictionary(const OSDictionary *other) {
        OSDictionary *d = new OSDictionary();
        if (other) {
            for (const auto &kv : other->fMap)
                d->setObject(kv.first.c_str(), kv.second);
        }
        return d;
    }
    bool setObject(const char *key, const OSMetaClassBase *obj) {
        if (!key || !obj)
            return false;
        OSObject *o = const_cast<OSObject *>(static_cast<const OSObject *>(obj));
        o->retain();
        auto it = fMap.find(key);
        if (it != fMap.end())
            it->second->release();
        fMap[key] = o;
        return true;
    }
    bool setObject(const OSSymbol *key, const OSMetaClassBase *obj) {
        return key ? setObject(key->getCStringNoCopy(), obj) : false;
    }
    OSObject *getObject(const char *key) const {
        if (!key)
            return NULL;
        auto it = fMap.find(key);
        return it == fMap.end() ? NULL : it->second;
    }
    OSObject *getObject(const OSSymbol *key) const {
        return key ? getObject(key->getCStringNoCopy()) : NULL;
    }
    void removeObject(const char *key) {
        if (!key)
            return;
        auto it = fMap.find(key);
        if (it != fMap.end()) {
            it->second->release();
            fMap.erase(it);
        }
    }
    unsigned int getCount() const {
        return (unsigned int)fMap.size();
    }
    virtual void free() override {
        for (auto &kv : fMap)
            kv.second->release();
        fMap.clear();
        OSObject::free();
    }
};

class OSArray : public OSObject {
    OSDeclareDefaultStructors(OSArray) std::vector<OSObject *> fItems;

  public:
    static OSArray *withCapacity(unsigned int cap = 8) {
        (void)cap;
        return new OSArray();
    }
    bool setObject(const OSMetaClassBase *obj) {
        if (!obj)
            return false;
        OSObject *o = const_cast<OSObject *>(static_cast<const OSObject *>(obj));
        o->retain();
        fItems.push_back(o);
        return true;
    }
    unsigned int getCount() const {
        return (unsigned int)fItems.size();
    }
    OSObject *getObject(unsigned int idx) const {
        return idx < fItems.size() ? fItems[idx] : NULL;
    }
    virtual void free() override {
        for (auto *o : fItems)
            o->release();
        fItems.clear();
        OSObject::free();
    }
};

class OSSet : public OSArray {
  OSDeclareDefaultStructors(OSSet) public : static OSSet *withCapacity(unsigned int cap = 8) {
        (void)cap;
        return new OSSet();
    }
};

class OSCollectionIterator : public OSObject {
  OSDeclareDefaultStructors(OSCollectionIterator) public
      : static OSCollectionIterator *withCollection(const OSObject *) {
        return new OSCollectionIterator();
    }
    OSObject *getNextObject() {
        return NULL;
    }
};

#endif
