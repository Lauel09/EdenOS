// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_LIBKERN_OSMETACLASS_H
#define _HOST_LIBKERN_OSMETACLASS_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

class OSObject;
class OSMetaClass;

class OSMetaClassBase {
  public:
    virtual ~OSMetaClassBase() {}
    virtual const OSMetaClass *getMetaClass() const = 0;
    virtual void retain() const = 0;
    virtual void release() const = 0;
    virtual int getRetainCount() const = 0;
    bool isEqualTo(const OSMetaClassBase *other) const {
        return this == other;
    }

    static OSMetaClassBase *safeMetaCast(const OSMetaClassBase *me, const OSMetaClass *toType);
};

class OSMetaClass {
  public:
    const char *fName;
    const OSMetaClass *fSuper;
    size_t fSize;
    OSMetaClass(const char *name, const OSMetaClass *super, size_t size)
        : fName(name), fSuper(super), fSize(size) {}
    const char *getClassName() const {
        return fName;
    }
    const OSMetaClass *getSuperClass() const {
        return fSuper;
    }
    bool isSubclassOf(const OSMetaClass *other) const {
        for (const OSMetaClass *c = this; c; c = c->fSuper) {
            if (c == other)
                return true;
        }
        return false;
    }
};

inline OSMetaClassBase *OSMetaClassBase::safeMetaCast(const OSMetaClassBase *me,
                                                      const OSMetaClass *toType) {
    if (!me || !toType)
        return NULL;
    const OSMetaClass *mc = me->getMetaClass();
    if (mc && mc->isSubclassOf(toType))
        return const_cast<OSMetaClassBase *>(me);
    return NULL;
}

#define OSDeclareCommonStructors(className)                                                        \
  public:                                                                                          \
    static const OSMetaClass *const metaClass;                                                     \
    static const OSMetaClass *const superClass;                                                    \
    virtual const OSMetaClass *getMetaClass() const override;                                      \
    className() = default;                                                                         \
    virtual ~className() override = default;

#define OSDeclareDefaultStructors(className)                                                       \
  OSDeclareCommonStructors(className) private : static OSMetaClass gMetaClass;                     \
                                                                                                   \
  protected:

#define OSDeclareAbstractStructors(className) OSDeclareDefaultStructors(className)

#define OSDefineMetaClass(className, superClassName)                                               \
    OSMetaClass className::gMetaClass(#className, superClassName::metaClass, sizeof(className));   \
    const OSMetaClass *const className::metaClass = &className::gMetaClass;                        \
    const OSMetaClass *const className::superClass = superClassName::metaClass;                    \
    const OSMetaClass *className::getMetaClass() const {                                           \
        return &gMetaClass;                                                                        \
    }

#define OSDefineDefaultStructors(className, superClassName)
#define OSDefineAbstractStructors(className, superClassName)
#define OSDefineMetaClassAndStructors(className, superClassName)                                   \
    OSDefineMetaClass(className, superClassName)
#define OSDefineMetaClassAndAbstractStructors(className, superClassName)                           \
    OSDefineMetaClass(className, superClassName)
#define OSDefineMetaClassAndStructorsWithInit(className, superClassName, initExpr)                 \
    OSDefineMetaClass(className, superClassName) struct className##_HostInit {                     \
        className##_HostInit() {                                                                   \
            initExpr;                                                                              \
        }                                                                                          \
    };                                                                                             \
    static className##_HostInit g_##className##_HostInit;
#define OSDefineMetaClassAndAbstractStructorsWithInit(className, superClassName, initExpr)         \
    OSDefineMetaClassAndStructorsWithInit(className, superClassName, initExpr)

#define OSMetaClassDeclareReservedUsed(className, index)
#define OSMetaClassDeclareReservedUnused(className, index)
#define OSMetaClassDefineReservedUsed(className, index)
#define OSMetaClassDefineReservedUnused(className, index)

#define OSDynamicCast(type, inst)                                                                  \
    (static_cast<type *>(OSMetaClassBase::safeMetaCast((inst), type::metaClass)))
#define OSTypeAlloc(type) (new type())
#define OSSafeReleaseNULL(inst)                                                                    \
    do {                                                                                           \
        if (inst) {                                                                                \
            (inst)->release();                                                                     \
            (inst) = NULL;                                                                         \
        }                                                                                          \
    } while (0)

#endif
