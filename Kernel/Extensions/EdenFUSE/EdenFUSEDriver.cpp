/*
 * EdenFUSEDriver.cpp - IOKit bootstrapper for EdenFUSE (/dev/fuse + fuse VFS).
 *
 * Matches IOResources at boot so /dev/fuse and the "fuse" VFS filesystem are
 * registered automatically on both arm64 and amd64.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include "EdenFUSE.h"

class EdenFUSEDriver : public IOService {
    OSDeclareDefaultStructors(EdenFUSEDriver);

public:
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;
};

#define super IOService
OSDefineMetaClassAndStructors(EdenFUSEDriver, IOService);

bool
EdenFUSEDriver::start(IOService *provider)
{
    if (!super::start(provider)) {
        return false;
    }

    int err = edenfuse_dev_register();
    if (err != 0) {
        IOLog("EdenFUSE: failed to register /dev/fuse (%d)\n", err);
        return false;
    }

    err = edenfuse_vfs_register();
    if (err != 0) {
        IOLog("EdenFUSE: failed to register fuse VFS (%d)\n", err);
        edenfuse_dev_unregister();
        return false;
    }

    IOLog("EdenFUSE: /dev/fuse and VFS 'fuse' ready (FUSE %d.%d)\n",
          FUSE_KERNEL_VERSION, FUSE_KERNEL_MINOR_VERSION);
    registerService();
    return true;
}

void
EdenFUSEDriver::stop(IOService *provider)
{
    edenfuse_vfs_unregister();
    edenfuse_dev_unregister();
    super::stop(provider);
}
