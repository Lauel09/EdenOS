// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CFFileSecurity.h>
#include "CFInternal.h"
#include <dispatch/dispatch.h>

enum {
    kHasOwner = 1U << 0,
    kHasGroup = 1U << 1,
    kHasMode  = 1U << 2,
    kHasOwnerUUID = 1U << 3,
    kHasGroupUUID = 1U << 4,
    kHasACL   = 1U << 5
};

struct __CFFileSecurity {
    CFRuntimeBase _base;
    uint32_t _present;
    uid_t _owner;
    gid_t _group;
    mode_t _mode;
    CFUUIDRef _ownerUUID;
    CFUUIDRef _groupUUID;
    acl_t _acl;
};

static CFTypeID __kCFFileSecurityTypeID = _kCFRuntimeNotATypeID;

static void __CFFileSecurityDeallocate(CFTypeRef cf) {
    CFFileSecurityRef fs = (CFFileSecurityRef)cf;
    if (fs->_ownerUUID) CFRelease(fs->_ownerUUID);
    if (fs->_groupUUID) CFRelease(fs->_groupUUID);
    if (fs->_acl && fs->_acl != kCFFileSecurityRemoveACL) acl_free(fs->_acl);
}

static Boolean __CFFileSecurityEqual(CFTypeRef cf1, CFTypeRef cf2) {
    CFFileSecurityRef a = (CFFileSecurityRef)cf1;
    CFFileSecurityRef b = (CFFileSecurityRef)cf2;
    if (a->_present != b->_present) return false;
    if ((a->_present & kHasOwner) && a->_owner != b->_owner) return false;
    if ((a->_present & kHasGroup) && a->_group != b->_group) return false;
    if ((a->_present & kHasMode) && a->_mode != b->_mode) return false;
    if ((a->_present & kHasOwnerUUID) && (!a->_ownerUUID || !b->_ownerUUID || !CFEqual(a->_ownerUUID, b->_ownerUUID))) return false;
    if ((a->_present & kHasGroupUUID) && (!a->_groupUUID || !b->_groupUUID || !CFEqual(a->_groupUUID, b->_groupUUID))) return false;
    if ((a->_present & kHasACL) && a->_acl != b->_acl) return false;
    return true;
}

static CFStringRef __CFFileSecurityCopyDescription(CFTypeRef cf) {
    CFFileSecurityRef fs = (CFFileSecurityRef)cf;
    return CFStringCreateWithFormat(kCFAllocatorSystemDefault, NULL, CFSTR("<CFFileSecurity %p [present=0x%x]>"), fs, fs->_present);
}

static const CFRuntimeClass __CFFileSecurityClass = {
    0,
    "CFFileSecurity",
    NULL,
    NULL,
    __CFFileSecurityDeallocate,
    __CFFileSecurityEqual,
    NULL,
    NULL,
    __CFFileSecurityCopyDescription
};

CFTypeID CFFileSecurityGetTypeID(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        __kCFFileSecurityTypeID = _CFRuntimeRegisterClass(&__CFFileSecurityClass);
    });
    return __kCFFileSecurityTypeID;
}

CFFileSecurityRef CFFileSecurityCreate(CFAllocatorRef allocator) {
    CFFileSecurityRef fs = (CFFileSecurityRef)_CFRuntimeCreateInstance(allocator, CFFileSecurityGetTypeID(), sizeof(struct __CFFileSecurity) - sizeof(CFRuntimeBase), NULL);
    if (fs) {
        fs->_present = 0;
        fs->_owner = 0;
        fs->_group = 0;
        fs->_mode = 0;
        fs->_ownerUUID = NULL;
        fs->_groupUUID = NULL;
        fs->_acl = NULL;
    }
    return fs;
}

CFFileSecurityRef CFFileSecurityCreateCopy(CFAllocatorRef allocator, CFFileSecurityRef fileSec) {
    if (!fileSec) return NULL;
    CFFileSecurityRef copy = CFFileSecurityCreate(allocator);
    if (!copy) return NULL;
    copy->_present = fileSec->_present;
    copy->_owner = fileSec->_owner;
    copy->_group = fileSec->_group;
    copy->_mode = fileSec->_mode;
    if (fileSec->_ownerUUID) copy->_ownerUUID = (CFUUIDRef)CFRetain(fileSec->_ownerUUID);
    if (fileSec->_groupUUID) copy->_groupUUID = (CFUUIDRef)CFRetain(fileSec->_groupUUID);
    if (fileSec->_acl) {
        copy->_acl = (fileSec->_acl == kCFFileSecurityRemoveACL) ? kCFFileSecurityRemoveACL : acl_dup(fileSec->_acl);
    }
    return copy;
}

Boolean CFFileSecurityGetOwner(CFFileSecurityRef fileSec, uid_t *owner) {
    if (!fileSec || !(fileSec->_present & kHasOwner)) return false;
    if (owner) *owner = fileSec->_owner;
    return true;
}

Boolean CFFileSecuritySetOwner(CFFileSecurityRef fileSec, uid_t owner) {
    if (!fileSec) return false;
    fileSec->_owner = owner;
    fileSec->_present |= kHasOwner;
    return true;
}

Boolean CFFileSecurityGetGroup(CFFileSecurityRef fileSec, gid_t *group) {
    if (!fileSec || !(fileSec->_present & kHasGroup)) return false;
    if (group) *group = fileSec->_group;
    return true;
}

Boolean CFFileSecuritySetGroup(CFFileSecurityRef fileSec, gid_t group) {
    if (!fileSec) return false;
    fileSec->_group = group;
    fileSec->_present |= kHasGroup;
    return true;
}

Boolean CFFileSecurityGetMode(CFFileSecurityRef fileSec, mode_t *mode) {
    if (!fileSec || !(fileSec->_present & kHasMode)) return false;
    if (mode) *mode = fileSec->_mode;
    return true;
}

Boolean CFFileSecuritySetMode(CFFileSecurityRef fileSec, mode_t mode) {
    if (!fileSec) return false;
    fileSec->_mode = mode;
    fileSec->_present |= kHasMode;
    return true;
}

Boolean CFFileSecurityCopyOwnerUUID(CFFileSecurityRef fileSec, CFUUIDRef *ownerUUID) {
    if (!fileSec || !(fileSec->_present & kHasOwnerUUID) || !fileSec->_ownerUUID) return false;
    if (ownerUUID) *ownerUUID = (CFUUIDRef)CFRetain(fileSec->_ownerUUID);
    return true;
}

Boolean CFFileSecuritySetOwnerUUID(CFFileSecurityRef fileSec, CFUUIDRef ownerUUID) {
    if (!fileSec) return false;
    if (fileSec->_ownerUUID) { CFRelease(fileSec->_ownerUUID); fileSec->_ownerUUID = NULL; }
    if (ownerUUID) {
        fileSec->_ownerUUID = (CFUUIDRef)CFRetain(ownerUUID);
        fileSec->_present |= kHasOwnerUUID;
    } else {
        fileSec->_present &= ~kHasOwnerUUID;
    }
    return true;
}

Boolean CFFileSecurityCopyGroupUUID(CFFileSecurityRef fileSec, CFUUIDRef *groupUUID) {
    if (!fileSec || !(fileSec->_present & kHasGroupUUID) || !fileSec->_groupUUID) return false;
    if (groupUUID) *groupUUID = (CFUUIDRef)CFRetain(fileSec->_groupUUID);
    return true;
}

Boolean CFFileSecuritySetGroupUUID(CFFileSecurityRef fileSec, CFUUIDRef groupUUID) {
    if (!fileSec) return false;
    if (fileSec->_groupUUID) { CFRelease(fileSec->_groupUUID); fileSec->_groupUUID = NULL; }
    if (groupUUID) {
        fileSec->_groupUUID = (CFUUIDRef)CFRetain(groupUUID);
        fileSec->_present |= kHasGroupUUID;
    } else {
        fileSec->_present &= ~kHasGroupUUID;
    }
    return true;
}

Boolean CFFileSecurityCopyAccessControlList(CFFileSecurityRef fileSec, acl_t *accessControlList) {
    if (!fileSec || !(fileSec->_present & kHasACL) || !fileSec->_acl) return false;
    if (accessControlList) {
        *accessControlList = (fileSec->_acl == kCFFileSecurityRemoveACL) ? kCFFileSecurityRemoveACL : acl_dup(fileSec->_acl);
    }
    return true;
}

Boolean CFFileSecuritySetAccessControlList(CFFileSecurityRef fileSec, acl_t accessControlList) {
    if (!fileSec) return false;
    if (fileSec->_acl && fileSec->_acl != kCFFileSecurityRemoveACL) {
        acl_free(fileSec->_acl);
    }
    fileSec->_acl = NULL;
    if (accessControlList) {
        fileSec->_acl = (accessControlList == kCFFileSecurityRemoveACL) ? kCFFileSecurityRemoveACL : acl_dup(accessControlList);
        if (!fileSec->_acl) {
            fileSec->_present &= ~kHasACL;
            return false;
        }
        fileSec->_present |= kHasACL;
    } else {
        fileSec->_present &= ~kHasACL;
    }
    return true;
}

Boolean CFFileSecurityClearProperties(CFFileSecurityRef fileSec, CFFileSecurityClearOptions clearPropertyMask) {
    if (!fileSec) return false;
    if (clearPropertyMask & kCFFileSecurityClearOwner) { fileSec->_owner = 0; fileSec->_present &= ~kHasOwner; }
    if (clearPropertyMask & kCFFileSecurityClearGroup) { fileSec->_group = 0; fileSec->_present &= ~kHasGroup; }
    if (clearPropertyMask & kCFFileSecurityClearMode)  { fileSec->_mode = 0; fileSec->_present &= ~kHasMode; }
    if (clearPropertyMask & kCFFileSecurityClearOwnerUUID) {
        if (fileSec->_ownerUUID) { CFRelease(fileSec->_ownerUUID); fileSec->_ownerUUID = NULL; }
        fileSec->_present &= ~kHasOwnerUUID;
    }
    if (clearPropertyMask & kCFFileSecurityClearGroupUUID) {
        if (fileSec->_groupUUID) { CFRelease(fileSec->_groupUUID); fileSec->_groupUUID = NULL; }
        fileSec->_present &= ~kHasGroupUUID;
    }
    if (clearPropertyMask & kCFFileSecurityClearAccessControlList) {
        if (fileSec->_acl && fileSec->_acl != kCFFileSecurityRemoveACL) acl_free(fileSec->_acl);
        fileSec->_acl = NULL;
        fileSec->_present &= ~kHasACL;
    }
    return true;
}
