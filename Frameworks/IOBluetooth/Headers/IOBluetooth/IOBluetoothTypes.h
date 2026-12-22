/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_TYPES_H
#define IOBLUETOOTH_TYPES_H

#include <stdint.h>

#if __has_include(<IOKit/IOReturn.h>)
#include <IOKit/IOReturn.h>
#else
typedef int32_t IOReturn;
#ifndef kIOReturnSuccess
#define kIOReturnSuccess ((IOReturn)0)
#endif
#ifndef kIOReturnError
#define kIOReturnError ((IOReturn)0xE00002BC)
#endif
#ifndef kIOReturnBadArgument
#define kIOReturnBadArgument ((IOReturn)0xE00002C2)
#endif
#ifndef kIOReturnUnsupported
#define kIOReturnUnsupported ((IOReturn)0xE00002C7)
#endif
#ifndef kIOReturnNotOpen
#define kIOReturnNotOpen ((IOReturn)0xE00002CD)
#endif
#ifndef kIOReturnNoDevice
#define kIOReturnNoDevice ((IOReturn)0xE00002C0)
#endif
#ifndef kIOReturnNotFound
#define kIOReturnNotFound ((IOReturn)0xE00002F0)
#endif
#endif /* __has_include(<IOKit/IOReturn.h>) */

#ifndef iokit_bluetooth_err
#define iokit_bluetooth_err(code) ((IOReturn)(0xE0000000U | (8U << 14) | ((uint32_t)(code))))
#endif

#define kIOBluetoothDeviceResetError iokit_bluetooth_err(1)
#define kIOBluetoothConnectionAlreadyExists iokit_bluetooth_err(2)
#define kIOBluetoothNoHCIController iokit_bluetooth_err(3)
#define kIOBluetoothHCIPowerStatesNotSupported iokit_bluetooth_err(4)

#endif /* IOBLUETOOTH_TYPES_H */
