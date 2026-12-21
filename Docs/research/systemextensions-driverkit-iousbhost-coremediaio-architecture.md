# Research Track #37 — `SystemExtensions`, `DriverKit` (`.dext`), `IOUSBHost` / `IOUSBLib` (`libusb` Parity) & `CoreMediaIO` (`CMIOExtension`) Architecture

**Phase / Stage:** Phase 8, Stage 37 (`P8-DEXT-1` .. `P8-DEXT-4`)  
**Target Platform:** EdenOS (Dual-Arch `arm64` HVF + `amd64` TCG `-mno-avx -mno-avx2`)  
**Policy Baseline:** Upstream-First (Permissive SPDX Only: `APSL-2.0`, `BSD-2/3-Clause`, `MIT`, `ISC`, `Apache-2.0`, `MPL-2.0`) & **FREEDOM Policy** (zero SIP, zero notarization/entitlement lockdown, zero blocking Gatekeeper/TCC walls)  
**Companion Specifications:** Complements `P8-PERIPH-1..5` (`Docs/research/wireless-bluetooth-camera-peripherals-architecture.md`, Track #18), `P8-EXT-1..4` (`Docs/research/app-extensions-pluginkit-servicemanagement-sharing-architecture.md`, Track #34), `P8-UX-1..4` (`Docs/research/display-colorsync-hid-input-architecture.md`), `P8-MEDIA-1..4` (`Docs/research/coreaudio-avfoundation-media-architecture.md`), `P8-CAP-1..4` (`Docs/research/screencapturekit-virtual-display-audio-tap-remote-desktop-architecture.md`), and `P8-MIDI-2` (`Docs/research/coremidi-auv3-proaudio-plugin-architecture.md`) with **zero file overlap**.

---

## 1. Verified EdenOS Codebase Inventory & Cross-Track Boundary Matrix

Every statement below was verified by read-only inspection of `/Users/ariya/eden-os/EdenOS`.

### 1.1 Kernel `DriverKit` & `IOUserServer` Subsystem (Already Compiled In-Tree)

A major architectural finding of this audit is that **XNU's kernel-side DriverKit (`UEXT` / `IOUserServer`) IPC runtime is already present and compiled into EdenOS**, while its userspace counterpart (`DriverKit.framework`, `sysextd`, `systemextensionsctl`) is absent:

| Component / Path | Verified State (`file:line`) | Architectural Significance |
| :--- | :--- | :--- |
| `Kernel/xnu/iokit/conf/files:13-26, 109` | Compiles all 14 DriverKit `.iig.cpp` generated stubs (`OSObject`, `OSAction`, `IOService`, `IOUserClient`, `IOMemoryDescriptor`, `IOBufferMemoryDescriptor`, `IOMemoryMap`, `IODispatchSource`, `IODispatchQueue`, `IOInterruptDispatchSource`, `IODataQueueDispatchSource`, `IOServiceNotificationDispatchSource`, `IOUserServer`, `IODMACommand`) plus `iokit/Kernel/IOUserServer.cpp` under `optional iokitcpp`. | Zero kernel-IPC reinvention needed; XNU already speaks Apple's exact `IORPC` Mach wire protocol. |
| `Kernel/xnu/iokit/DriverKit/` (47 files) | Contains Apple OSS (`APSL-2.0`) `.iig` definitions, pre-generated `iig(DriverKit-254)` `.h` / `.iig.cpp`, `IORPC.h`, `IOReturn.h`, `IOTypes.h`, `IOKitKeys.h`. `Kernel/xnu/iokit/DriverKit/Makefile:39-61` copies pre-generated `.iig.cpp` unless `REBUILD_IIG_CPP=1` (`${IIG}`). | Preserves Apple's binary `IORPC` message IDs and C++ vtable ABI without requiring `iig` at every build. |
| `Kernel/xnu/iokit/IOKit/IOKitDebug.h:132-143` | Defines `kIODKEnable = 0x1`, `kIODKDisableDextLaunch = 0x1000`, `kIODKDisableDextTag = 0x2000`, `kIODKDisableCDHashChecking = 0x4000`, `kIODKDisableEntitlementChecking = 0x8000`. | Exact bitmasks governing DriverKit policy enforcement in XNU. |
| `Kernel/xnu/iokit/Kernel/IOUserServer.cpp:73` | `SInt64 gIODKDebug = kIODKEnable;` — DriverKit is enabled, **but entitlement and CDHash checking remain ON by default**. | **Blocker for FREEDOM policy today:** unsigned/ad-hoc `.dext` binaries fail check-in and matching. |
| `Kernel/xnu/iokit/Kernel/IOUserServer.cpp:1630-1695, 1716-1785, 3032-3044, 3370-3397` | `IOUserServer::withTask` (L3034) checks `gIODriverKitEntitlementKey`; `checkEntitlements` (L1716) checks `gIOServiceDEXTEntitlementsKey`; `serviceNewUserClient` (L3370) checks `gIODriverKitUserClientEntitlementsKey`; `serviceMatchesCDHash` (L1630) compares `gIOUserServerCDHashKey` against `get_task_cdhash(owningTask)`. All gated by `kIODKDisableEntitlementChecking` / `kIODKDisableCDHashChecking`. | Setting `gIODKDebug = kIODKEnable \| kIODKDisableEntitlementChecking \| kIODKDisableCDHashChecking` cleanly unlocks unsigned/ad-hoc `.dext` processes while retaining full process/Mach-port isolation. |
| `Kernel/xnu/iokit/Kernel/IOUserServer.cpp:431, 503, 682, 786, 1292, 1953, 2200, 2218, 2341, 2474, 4010-4090` | Full kernel-side UEXT runtime live: `uext_server` (L2200), `IOUserServer::server` (L2218), `IOUserServerUEXTTrap` (L2341), `IOUserServer::rpc` (L2474), `objectInstantiate` (L1953), `IOBufferMemoryDescriptor::Create` (`kIOMemoryKernelUserShared`, L431), `IODMACommand::PrepareForDMA` (L503), `OSAction::Create` (L682), `IOInterruptDispatchSource` + `waitInterruptTrap` (L786, L1292), `IOUserUserClient::externalMethod` / `clientMemoryForType` (L4010-4090). | Userspace `DriverKit.framework` only needs to speak this existing `IORPC` + Mach trap protocol. |
| `Kernel/xnu/iokit/Kernel/IOService.cpp:66, 3681, 4345-4399` & `Kernel/xnu/libkern/c++/OSKext.cpp:9923, 9947` | `isDext = (NULL != match->getObject(gIOUserServerNameKey))` (L3681). `IOService::startCandidate` (L4345-4399) calls `OSKext::requestDaemonLaunch(bundleID, serverName, serverTag)` (`OSKext.cpp:9923`, queuing `kKextRequestPredicateRequestDaemonLaunch` = `"Dext Daemon Launch"`, L9947), waits up to `kIOUserServerCheckInTimeoutSecs = 120ULL` (L66), and enforces `kIODKDisableCDHashChecking` (L4368) / `kIODKDisableEntitlementChecking` (L4394). | `sysextd` drains `kKextRequestPredicateGetKernelRequests` (or receives a `kextd`/host-special-port ping) and asks `launchd` to spawn the matching `.dext` process. |

### 1.2 `IOKitUser`, `IOUSBFamily`, `EdenXHCIPort`, `IOHIDFamily`, `coreaudiod` & `AVFoundation`

| Component / Path | Verified State (`file:line`) | Gap Analysis for Stage 37 |
| :--- | :--- | :--- |
| `Kernel/IOKitUser/Makefile:111, 492-500` | Builds `IOKit.framework` (`APSL-2.0`) for `arm64` & `amd64` with `-DHAVE_CFPLUGIN` (L111), `IOKitLib.c`, `IOCFPlugIn.c`, `IODataQueueClient.c`, `IOMIGMachPort.c`, `hid.subproj/`, `hidsystem.subproj/`. Stages only a 1-file `DriverKit.framework/Headers/OSMetaClass.h` stub (L492-500). | `IOKit.framework` core & `IOHIDManager` are already live; `DriverKit.framework` library binary is missing. |
| `Kernel/IOKitUser/IOCFPlugIn.c:80-290` | `IOCreatePlugInInterfaceForService()` is live: reads `kIOCFPlugInTypesKey` (`IOCFPlugInTypes`) from IORegistry, resolves absolute path or `/System/Library/Extensions/` & `/Library/Extensions/`, loads via `CFPlugInCreate` → `QueryInterface` → `Probe` → `Start`. | Ready to host `IOUSBLib.plugin` once `IOUSBDevice`/`IOUSBInterface` publish `IOCFPlugInTypes` and user clients. |
| `Kernel/IOKitUser/usb.subproj/IOUSBLib.c:1-46` | **Empty stub:** all `#include`s commented out; exports only `const char _IOKIT_USB_IOUSBLIB_C_subproj_workaround[]`. Headers exist in `Frameworks/IOKit/usb/IOUSBLib.h` (309,252 bytes) & `IOUSBHostFamilyDefinitions.h`. | Must export `kIOUSBDeviceUserClientTypeID` / `kIOUSBInterfaceUserClientTypeID` / `kIOUSBDeviceInterfaceID*` / `kIOUSBInterfaceInterfaceID*` UUIDs and ship `IOUSBLib.plugin`. |
| `Kernel/Extensions/IOUSBFamily/src/IOUSBDevice.cpp:145-171, 267-335, 344, 462, 468` & `IOUSBInterface.cpp:1-210` & `Info.plist:1-80` | PureDarwin reconstruction. Publishes `idVendor`, `idProduct`, `bcdDevice`, `bDeviceClass/SubClass/Protocol`, `"USB Vendor Name"`, `"USB Product Name"`, `"USB Serial Number"` (`IOUSBDevice.cpp:145-171`) and creates `IOUSBInterface` nubs in `SetConfiguration` (`L267-335`). **Zero `newUserClient` methods** anywhere in `IOUSBFamily`; **zero `IOCFPlugInTypes`** in `Info.plist` or `SetProperties`. `IOUSBInterfaceUserClient.h:1-4` is a 4-line empty stub. `ResetDevice()` (L344) is stubbed; `SuspendDevice()` (L462) and `ReEnumerateDevice()` (L468) return `kIOReturnUnsupported`. | `libusb` / `adb` / `dfu-util` / `openocd` cannot open any USB device or interface from userspace until `IOUSBDeviceUserClient` + `IOUSBInterfaceUserClient` + `IOCFPlugInTypes` are implemented. |
| `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.h:170-185` & `EdenXHCIUSBBus.cpp:25-143` | `SlotResources` has only 3 rings (`ep0Ring`, `bulkInRing`, `bulkOutRing`; interrupt-IN reuses `bulkInRing`). `UIMOpenPipe` rejects interrupt-OUT (`L56`) and isoch (`L66`). `UIMClosePipe` (`L70-76`) and `UIMAbortPipe` (`L78-81`) are no-ops. `UIMDeviceRequest` (`L106`) unconditionally sets `request->wLenDone = request->wLength` (corrupting short-packet control reads!). `UIMReadWrite` (`L110-143`) is synchronous-only. | `P8-PERIPH-1` owns the 31-DCI ring table, isoch TRBs, and async `UIMReadWrite`; `P8-DEXT-3` depends on `P8-PERIPH-1` (or fixes `wLenDone` short-packet length & async completion hook on `IOUSBDeviceUserClient`/`IOUSBInterfaceUserClient`). |
| `Kernel/Extensions/IOHIDFamily/HIDDriverKit/` (42 files) & `Makefile:106, 114-122` | 42 Apple OSS `APSL-2.0` `HIDDriverKit` files (`IOUserHIDDevice.iig`, `IOUserHIDEventDriver.iig`, `IOUserUSBHostHIDDevice.iig`, etc.) are **already in-tree**, but `Makefile:114-122` only builds `IOHIDFamily.kext` + `IOHIDSystem`. Line 106 runs `touch .../IOKit.framework/Headers/usb/IOUSBHostFamily.h`. | `P8-DEXT-2` can wire `HIDDriverKit.framework` directly from existing in-tree `APSL-2.0` sources with zero re-vendoring. |
| `Services/coreaudiod/coreaudiod_plugin.h:1-95` | Defines full Apple-ABI C-COM `AudioServerPlugInHostInterface` & `AudioServerPlugInDriverInterface`, loading plugins from `/Library/Audio/Plug-Ins/HAL`. | Clean drop-in bridge target for `AudioDriverKit` via a single `AudioDriverKitHALBridge.driver` plugin. |
| `Frameworks/AVFoundation/AVAssetPlayer.m:1252-1325` | `AVCaptureDevice` returns 1 hardcoded virtual audio device (`eden-default-audio-in`), 0 video devices; FREEDOM policy already returns `AVAuthorizationStatusAuthorized` and `handler(YES)`. `CoreVideo` (`IOSurface`-backed `CVPixelBuffer`) & `CoreMedia` (`CMSampleBuffer`) already exist. | Ready for `CoreMediaIO` / `CMIOExtension` camera enumeration and zero-copy `CVPixelBuffer` streaming. |
| Missing directories (`Frameworks/`, `CoreServices/`, `Services/`, `BSD/usr.sbin/`, `BSD/usr.bin/`) | **Absent:** `Frameworks/SystemExtensions`, `Frameworks/DriverKit` (library), `Frameworks/IOUSBHost`, `Frameworks/CoreMediaIO`, `Frameworks/PlugInKit`, `CoreServices/sysextd`, `Services/cmio-assistantd`, `BSD/usr.sbin/systemextensionsctl`, `BSD/usr.sbin/system_profiler`. | Defines the exact net-new footprint for `P8-DEXT-1..4`. |

### 1.3 Cross-Track Ownership Boundary Matrix (Zero File Overlap)

| Adjacent Track / Stage | Owned Paths in Adjacent Track | Clean Boundary with Stage 37 (`P8-DEXT-1..4`) |
| :--- | :--- | :--- |
| **Track #18 (`P8-PERIPH-1`)** | `Kernel/Extensions/EdenXHCIPort/*`, `Kernel/Extensions/IOUSBFamily/src/IOUSBController*.cpp`, `Kernel/Extensions/EdenUAC2Audio/*` | `P8-PERIPH-1` upgrades xHCI to 31-DCI per-endpoint rings, `TRB_TYPE_ISOCH`, real `UIMClosePipe`/`UIMAbortPipe`, and async `IsocIO`. **`P8-DEXT-3` does NOT touch `EdenXHCIPort/` or `IOUSBController*.cpp`**; it adds `IOUSBDeviceUserClient.cpp`, `IOUSBInterfaceUserClient.cpp`, `IOUSBLib.plugin`, and `Frameworks/IOUSBHost/`. |
| **Track #18 (`P8-PERIPH-5`)** | Originally proposed `EdenUVCVideo.kext`, `CMSimpleQueue`, `CoreMediaIO`, `cmio-assistantd`, `EdenVirtualCamera`, `AVCapture*`. | **Explicit Coordination Split (Director Decision):** Narrow `P8-PERIPH-5` to hardware USB UVC (`Kernel/Extensions/EdenUVCVideo/*`), `Frameworks/CoreMedia/CMSimpleQueue.*`, `CVPixelBuffer` YUY2 conversion, and `Frameworks/AVFoundation/AVCapture*.m` consumer wiring. **`P8-DEXT-4` exclusively owns `Frameworks/CoreMediaIO/*` (both legacy DAL `CMIOHardware` + modern `CMIOExtension`), `Services/cmio-assistantd/*`, and `Services/EdenVirtualCamera/*` (implemented as a real `.systemextension` `CMIOExtension` provider).** Zero file overlap; `EdenUVCVideo.kext` registers its UVC streams into `cmio-assistantd` over a documented Mach/IOSurface socket. |
| **Track #34 (`P8-EXT-1..4`)** | `CoreServices/pkd/*`, `BSD/usr.bin/pluginkit/*`, `Frameworks/PlugInKit/*`, `Frameworks/Foundation/NSExtension*`, `CoreServices/backgroundtaskmanagementd/*`, `Frameworks/ServiceManagement/ServiceManagement.m`, `Frameworks/ExtensionFoundation/*`, `Frameworks/ExtensionKit/*` | `P8-DEXT-1` builds `Frameworks/SystemExtensions/*`, `CoreServices/sysextd/*`, and `BSD/usr.sbin/systemextensionsctl/*` as a disjoint sibling. `cmio-assistantd` (`P8-DEXT-4`) queries `sysextd` for `.systemextension` camera extensions and optionally `pkd` (via `PlugInKit` XPC if present) for app-embedded `.appex` extensions. |
| **Display & HID (`P8-UX-3..4`)** | `CoreServices/eden-hidd/*`, `Frameworks/CoreGraphics/CGEventTap*`, `Frameworks/AppKit/NSEvent*` | `P8-DEXT-2` (`HIDDriverKit`) injects HID reports into `IOHIDSystem` / `IOHIDDevice` nubs in-kernel, which `eden-hidd` already consumes; zero edits to `eden-hidd`. |
| **Media (`P8-MEDIA-1..4`)** | `Kernel/Extensions/IOAudioFamily/*`, `Services/coreaudiod/*`, `Frameworks/AudioToolbox/*`, `Frameworks/VideoToolbox/*` | `P8-DEXT-2` (`AudioDriverKit`) bridges to `coreaudiod` via a standalone HAL plugin (`Libraries/AudioDriverKitHALBridge/` installed to `/Library/Audio/Plug-Ins/HAL/AudioDriverKitBridge.driver`) using `coreaudiod_plugin.h` without editing `Services/coreaudiod/*`. |
| **Capture (`P8-CAP-1..4`)** | `CoreServices/SkyLightServer/*`, `Frameworks/ScreenCaptureKit/*` | `P8-DEXT-4` (`CMIOExtension`) uses the identical `IOSurfaceCreateMachPort` / `IOSurfaceLookupFromMachPort` zero-copy convention so `ScreenCaptureKit` or OBS frames pass directly into a `CMIOExtensionStream` without CPU readback. |
| **MIDI (`P8-MIDI-2`)** | `Kernel/Extensions/IOUSBHostMIDI/*` | Disjoint class driver kext matching `IOUSBInterface` (`0x01/0x03`). |

---

## 2. Pillar 1 — `SystemExtensions.framework` & `sysextd` Under FREEDOM Policy

### 2.1 Public Objective-C API (`Frameworks/SystemExtensions/`)

`SystemExtensions.framework` exports Apple's exact macOS 10.15–15 ABI so macOS apps (OBS, Karabiner-Elements, Little Snitch-class network filters, USB/audio hardware installers, and `CMIOExtension` camera hosts) link and activate extensions unmodified:

- **`OSSystemExtensionRequest`:**
  - `+ (instancetype)activationRequestForExtension:(NSString *)identifier queue:(dispatch_queue_t)queue;`
  - `+ (instancetype)deactivationRequestForExtension:(NSString *)identifier queue:(dispatch_queue_t)queue;`
  - `+ (instancetype)propertiesRequestForExtension:(NSString *)identifier queue:(dispatch_queue_t)queue;` (macOS 12+ — queries installed versions/states without mutating).
  - `@property (weak) id<OSSystemExtensionRequestDelegate> delegate;`
  - `@property (readonly) NSString *identifier;`
- **`OSSystemExtensionManager`:**
  - `@property (class, readonly) OSSystemExtensionManager *sharedManager;`
  - `- (void)submitRequest:(OSSystemExtensionRequest *)request;`
- **`OSSystemExtensionRequestDelegate`:**
  - `- (OSSystemExtensionReplacementAction)request:(OSSystemExtensionRequest *)request actionForReplacingExtension:(OSSystemExtensionProperties *)existing withExtension:(OSSystemExtensionProperties *)ext;` (`Cancel = 0`, `Replace = 1`)
  - `- (void)requestNeedsUserApproval:(OSSystemExtensionRequest *)request;`
  - `- (void)request:(OSSystemExtensionRequest *)request didFinishWithResult:(OSSystemExtensionRequestResult)result;` (`Completed = 0`, `WillCompleteAfterReboot = 1`)
  - `- (void)request:(OSSystemExtensionRequest *)request didFailWithError:(NSError *)error;`
  - `- (void)request:(OSSystemExtensionRequest *)request foundProperties:(NSArray<OSSystemExtensionProperties *> *)properties;` (optional, macOS 12+)
- **`OSSystemExtensionProperties`:** `URL`, `bundleIdentifier`, `bundleVersion`, `bundleShortVersion`, `isEnabled`, `isAwaitingUserApproval`, `isUninstalling`.
- **`OSSystemExtensionErrorDomain`** (`OSSystemExtensionErrorCode` 1..13: `Unknown`, `MissingEntitlement`, `UnsupportedParentBundleLocation`, `ExtensionNotFound`, `ExtensionMissingIdentifier`, `DuplicateExtensionIdentifer`, `UnknownExtensionCategory`, `CodeSignatureInvalid`, `ValidationFailed`, `ForbiddenBySystemPolicy`, `RequestCanceled`, `RequestSuperseded`, `AuthorizationRequired`).

### 2.2 Staging Layout & `sysextd` State Machine

`/Library/SystemExtensions/` follows macOS's atomic staging directory layout:

```text
/Library/SystemExtensions/
├── db.sqlite3                       # Authoritative state DB (contrib/sqlite3; WAL mode)
├── db.plist                         # Mirror export for macOS diagnostic tool compatibility
├── staging/                         # Atomic copy-in before validation & swap
└── <UUID>/                          # Immutable active bundle directory
    └── <bundleID>.dext              #   or <bundleID>.systemextension
        └── Contents/
            ├── Info.plist           #   IOKitPersonalities (dext) or CMIOExtensionMachServiceName
            └── MacOS/<executable>
```

**Extension Categories Recognized by `sysextd`:**
1. **`com.apple.system_extension.driver_extension` (`.dext`):** Has `OSBundleUsageDescription` / `IOKitPersonalities` containing `IOUserServerName` and `IOClass = IOUserService` (or family subclass).
2. **`com.apple.system_extension.cmio` (`.systemextension`):** Has `CMIOExtensionMachServiceName` in `Info.plist` (or `NSExtensionPointIdentifier = com.apple.cmio.extension`).
3. **`com.apple.system_extension.network_extension` / `endpoint_security`:** Staged and lifecycle-managed by `sysextd` for future stages without rejecting unknown categories during staging.

### 2.3 `sysextd` ↔ `launchd` ↔ `IOKit` Coordination Loop

1. **Activation (`OSSystemExtensionManager.submitRequest:`):**
   - App sends XPC message over Mach service `com.apple.sysextd` containing caller bundle path, requested `identifier`, and target bundle relative path (`Contents/Library/SystemExtensions/<id>.{dext,systemextension}`).
   - `sysextd` verifies the bundle exists, parses `Info.plist`, checks `db.sqlite3` for an existing active version (invoking `actionForReplacingExtension:withExtension:` over the XPC reply channel if version differs), and atomically copies the bundle into `/Library/SystemExtensions/<UUID>/`.
2. **FREEDOM Policy Gate (Zero SIP / Zero Notarization / Zero Entitlement Lockdown):**
   - **Unsigned and ad-hoc signed bundles are explicitly permitted.** `sysextd` computes a SHA-256 content hash (stored in `db.sqlite3` for integrity tracking and upgrade detection) instead of requiring Apple Developer ID notarization, provisioning profiles, or `com.apple.developer.system-extension.install` entitlements.
   - **Normal root/owner consent only:** If the caller is `uid == 0` (e.g., `systemextensionsctl` or root installer) or the owning desktop user has `developer mode` enabled (default **ON** in EdenOS dev images, toggleable via `systemextensionsctl developer on|off`), activation completes immediately without blocking modal dialogs. If a non-root app activates a new extension while `developer mode` is off, `sysextd` invokes standard local-owner authorization (`sudo`/Authorization Services prompt, never a hidden System Settings reboot loop).
   - **No parent-app `/Applications` jail:** Unlike macOS's `UnsupportedParentBundleLocation` rejection, EdenOS allows activating extensions from build directories, `/usr/local/`, or `/Applications/` under FREEDOM policy.
3. **Registration with `launchd` & `IOKit`:**
   - **For `.dext` bundles:** `sysextd` generates a `launchd` job plist in `/Library/LaunchDaemons/com.edenos.dext.<bundleID>.plist` (with `MachServices` publishing `IOUserServerName` and `RunAtLoad = false`, `KeepAlive = false`, on-demand launch), submits it to `launchd` (`B14_ROUTINE_BOOTSTRAP`), and pushes the bundle's `IOKitPersonalities` into XNU via `IOCatalogueSendData(kIOMainPortDefault, kIOCatalogAddDrivers, ...)` (using existing `IOKit.framework` SPI).
   - **On hardware match:** XNU `IOService::startCandidate` (`Kernel/xnu/iokit/Kernel/IOService.cpp:4345-4399`) detects `gIOUserServerNameKey` and calls `OSKext::requestDaemonLaunch` (`OSKext.cpp:9923`). `sysextd` runs a dedicated Mach listener thread (registered as the kernel-request handler via `OSKext` `kKextRequestPredicateGetKernelRequests` polling / host kextd port) that receives `"Dext Daemon Launch"` (`bundleID`, `serverName`, `serverTag`) and triggers `launchd` to spawn the `.dext` process with `IOUserServerName` and `IOUserServerTag` in its environment/arguments.
   - **For `.systemextension` (`CMIOExtension`) bundles:** `sysextd` registers a `launchd` job publishing `CMIOExtensionMachServiceName` and notifies `cmio-assistantd` over XPC so `AVCaptureSession` immediately sees the new virtual camera device without reboot.
4. **`systemextensionsctl` CLI (`BSD/usr.sbin/systemextensionsctl/`):**
   - `systemextensionsctl list`: Prints macOS-compatible tabular output (`enabled`, `active`, `teamID` (`FREEDOM` if unsigned), `bundleID (version)`, `name`, `[state]`).
   - `systemextensionsctl developer [on|off]`: Toggles FREEDOM developer auto-approval (no SIP check).
   - `systemextensionsctl reset`: Terminates running extension jobs via `launchd` bootout, removes personalities from `IOCatalogue`, and clears `/Library/SystemExtensions/db.sqlite3`.
   - `systemextensionsctl uninstall <teamID|-> <bundleID>`: Deactivates and removes a single extension cleanly.

---

## 3. Pillar 2 — `DriverKit` Userspace Driver Runtime (`.dext`)

### 3.1 Exact Kernel-to-Userspace `IORPC` Mechanics (Verified Against XNU In-Tree)

Because `Kernel/xnu/iokit/Kernel/IOUserServer.cpp` is already compiled into XNU, `Frameworks/DriverKit/` MUST match its exact Mach IPC protocol rather than inventing a custom RPC layer:

1. **Process Bootstrap & Check-In (`DriverKitMain`):**
   - A `.dext` binary links `DriverKit.framework` (and optionally `USBDriverKit`, `HIDDriverKit`, `AudioDriverKit`). Its `main()` calls `DriverKitMain(argc, argv)` (or `IOUserServerMain`).
   - `DriverKit` looks up its `IOUserServerName` & `IOUserServerTag` from launch arguments, calls `IOServiceGetMatchingService` / `IOServiceOpen` on `IOUserServer` (`IOUserServer::withTask`, `IOUserServer.cpp:3032`) to obtain the server Mach send/receive port pair (`uext_server`, L2200), and spawns a `libdispatch` / pthread Mach message server loop receiving `IORPCMessageMach` messages from the kernel.
2. **XNU FREEDOM Policy Patch (`Kernel/xnu/iokit/Kernel/IOUserServer.cpp:73`):**
   - Change default `gIODKDebug` from `kIODKEnable` to:
     ```cpp
     SInt64 gIODKDebug = kIODKEnable | kIODKDisableEntitlementChecking | kIODKDisableCDHashChecking;
     ```
     (Retaining boot-arg `dk=` override so developers can still toggle `kIODKLogSetup | kIODKLogIPC` for debugging.)
   - This single verified change bypasses the three entitlement gates (`IOUserServer.cpp:3034, 3370`, `IOService.cpp:4394`) and the CDHash check (`IOService.cpp:4368`, `IOUserServer.cpp:1630-1695`) while preserving full userspace address-space isolation, object-handle capability tables (`OSObjectRef`), and kernel-enforced memory bounds.
3. **`IORPC` Framing & C++ Vtable Dispatch:**
   - Every cross-boundary call packs an `IORPCMessageMach` header + `IORPCMessage` payload (`msgid`, `flags`, `objectRefs`) defined in `Kernel/xnu/iokit/DriverKit/IORPC.h`.
   - **Kernel → Dext:** XNU calls `IOUserServer::rpc()` (`IOUserServer.cpp:2474`), sending a Mach message to the dext's receive port. The dext looks up the `OSObject*` by `OSObjectRef`, invokes `obj->Dispatch(rpc)` (the generated `.iig.cpp` `switch (msgid)` table), and replies on the Mach reply port.
   - **Dext → Kernel:** The dext invokes `IORPC` via `IOUserServerUEXTTrap` (`IOUserServer.cpp:2341`) or `mach_msg` to the kernel's `uext_server` port.
4. **Zero-Copy Shared Memory & DMA Rings:**
   - **`IOBufferMemoryDescriptor::Create(options, capacity, alignment, &mem)`** calls into XNU (`IOUserServer.cpp:431`), allocating a kernel `IOBufferMemoryDescriptor` with `kIOMemoryKernelUserShared`, and **`CreateMapping`** maps the exact physical pages into the `.dext` task via `mach_vm_map` (zero copy).
   - **`IODMACommand::PrepareForDMA`** (`IOUserServer.cpp:503`) pins pages and returns physical scatter-gather segments (`IOAddressSegment`) for DMA-capable drivers (USB/audio/PCI).
   - **`IODataQueueDispatchSource`** wraps a shared-memory lock-free ring buffer (`IODataQueueMemory`) with Mach-port edge notifications for high-rate HID/audio/sensor events without per-packet RPC overhead.
5. **Async Callbacks (`OSAction`) & Dispatch Queues (`IODispatchQueue`):**
   - `OSAction::Create(target, targetmsgid, referenceSize, &action)` (`IOUserServer.cpp:682`) binds a dext `OSObject` + method selector + inline context blob to a kernel-tracked `OSAction` object. When an interrupt or USB/DMA transfer completes, the kernel fires the `OSAction` back to the dext's `IODispatchQueue` (backed by a `libdispatch` serial queue).
   - `IOInterruptDispatchSource` uses `IOUserServer::waitInterruptTrap` (`IOUserServer.cpp:1292`) to wake dext threads on hardware interrupts with microsecond-class latency.

### 3.2 `.iig` Interface Generation vs. C++ Vtable ABI Evaluation

| Option | Assessment | Recommendation |
| :--- | :--- | :--- |
| **Apple OSS `DriverKit` (`APSL-2.0`) headers + pre-generated `.iig.cpp` + userspace `libDriverKit`** | `Kernel/xnu/iokit/DriverKit/` ALREADY ships the exact `iig(DriverKit-254)` `.h` and `.iig.cpp` files used by the kernel (`IOKit/DriverKit/Makefile:39-61`), and `Kernel/Extensions/IOHIDFamily/HIDDriverKit/` already ships 42 `APSL-2.0` files. Userspace `DriverKit.framework` only needs `OSObject`, `OSMetaClass`, `OSContainer`/`OSCollection` (`OSData`, `OSString`, `OSNumber`, `OSArray`, `OSDictionary`), `IODispatchQueue`, `IORPC` transport, and `DriverKitMain` (~3.5k LOC C++). | **RECOMMENDED.** Gives 100% binary compatibility with Apple's `.iig` `msgid` hashes and `IOUserServer.cpp` in XNU. |
| **Clean-room custom C IPC runtime (non-IORPC)** | Would require ripping out or duplicating `IOUserServer.cpp` in XNU and breaks ABI compatibility with any Apple/third-party DriverKit `.dext` binary. | **REJECTED.** Violates Upstream-First and binary compatibility. |
| **Building Apple's `iig` (Clang LibTooling) compiler tool** | Optional build-time convenience only. In-tree XNU & `HIDDriverKit` already have pre-generated `.iig.cpp`; EdenOS-authored dexts (`P8-DEXT-2` test dext, `AudioDriverKit`, `USBDriverKit`) can either commit generated `.iig.cpp` or use a tiny 200-line Python/Clang `iig-lite` header generator that computes the exact FNV/CRC64 `msgid` hashes matching `IORPC.h`. | **Phase-in:** Use pre-generated `.iig.cpp` + `iig-lite` script only when adding new `.iig` interfaces; avoid pulling full LLVM LibTooling into the EdenOS build. |

### 3.3 Top Three DriverKit Families

1. **`USBDriverKit.framework` (`P8-DEXT-2` + `P8-DEXT-3`):**
   - Exposes `IOUSBHostDevice`, `IOUSBHostInterface`, `IOUSBHostPipe` `.iig` proxy classes in userspace, backed by the kernel `IOUSBDevice` / `IOUSBInterface` nubs (via `IOUSBHostDevice::Dispatch` / `IOUserServer` provider wrapping).
   - Enables userspace USB class drivers (e.g., vendor-specific USB-serial, JTAG, custom industrial/audio dongles) to run isolated in `.dext` processes without writing a kernel kext.
2. **`HIDDriverKit.framework` (`P8-DEXT-2`):**
   - Activates the 42 already-in-tree `APSL-2.0` files in `Kernel/Extensions/IOHIDFamily/HIDDriverKit/` (`IOUserHIDDevice`, `IOUserHIDEventDriver`, `IOUserHIDEventService`, `IOUserUSBHostHIDDevice`).
   - Kernel `IOHIDInterface` / `IOHIDDevice` nubs forward HID input reports over `IOBufferMemoryDescriptor` to the `.dext`, and parsed HID events (`dispatchKeyboardEvent`, `dispatchRelativePointerEvent`, `dispatchScrollWheelEvent`) flow back into `IOHIDSystem` → `eden-hidd` (zero edits to `eden-hidd`).
3. **`AudioDriverKit.framework` (`P8-DEXT-2`):**
   - Exposes `IOUserAudioDriver`, `IOUserAudioDevice`, `IOUserAudioStream`, `IOUserAudioClockDevice`, `IOUserAudioControl` (volume/mute/selector).
   - **Zero-Copy Bridge to `coreaudiod`:** Instead of touching `Services/coreaudiod/*` (`P8-MEDIA-1`), `P8-DEXT-2` ships a lightweight CoreAudio HAL plugin (`Libraries/AudioDriverKitHALBridge/` → `/Library/Audio/Plug-Ins/HAL/AudioDriverKitBridge.driver`) implementing `AudioServerPlugInDriverInterface` (`Services/coreaudiod/coreaudiod_plugin.h:1-95`).
   - When an `AudioDriverKit` `.dext` starts, it registers its `IOUserAudioDevice` metadata and `IOBufferMemoryDescriptor` ring buffer (PCM ring + timestamp/sample-rate atomic header) with `AudioDriverKitBridge.driver` over Mach IPC. `coreaudiod` then drives real-time `DoIOOperation` (`ReadInput` / `WriteMix`) directly against the shared memory ring with zero extra kernel crossings.

---

## 4. Pillar 3 — `IOUSBHost.framework`, Legacy `IOKit/usb/IOUSBLib.h` & Unmodified `libusb` Parity

### 4.1 Exact Requirements of Unmodified Homebrew `libusb` (Darwin Backend) & Developer Tools

Unmodified `libusb` (`os/darwin_usb.c`), `adb`, `dfu-util`, `esptool`, `openocd`, `lsusb`, YubiKey/CCID, and QMK/VIA rely on a very specific IOKit surface on macOS:

1. **Discovery & Hotplug (`IOKit.framework` — already live):**
   - `IOServiceMatching(kIOUSBDeviceClassName)` (`"IOUSBDevice"`) and `"IOUSBHostDevice"` (alias/match support in `IOUSBDevice::matchPropertyTable` so modern `libusb >= 1.0.24` and `IOUSBHost` clients match on both class names!).
   - `IONotificationPortCreate` + `IOServiceAddMatchingNotification` (`kIOMatchedNotification`, `kIOTerminatedNotification`) on a `CFRunLoopSource`.
   - Required IORegistry properties on `IOUSBDevice`: `idVendor`, `idProduct`, `bcdDevice`, `bDeviceClass`, `bDeviceSubClass`, `bDeviceProtocol`, `bMaxPacketSize0`, `bNumConfigurations`, `locationID` (32-bit bus/port topology ID — **critical:** `libusb` uses `locationID` as the unique device key!), `sessionID` (64-bit unique ID), `USB Address`, `PortNum`, `Device Speed`, `USB Vendor Name`, `USB Product Name`, `USB Serial Number`, `IOCFPlugInTypes`.
   - Required IORegistry properties on `IOUSBInterface`: `bInterfaceNumber`, `bAlternateSetting`, `bNumEndpoints`, `bInterfaceClass`, `bInterfaceSubClass`, `bInterfaceProtocol`, `bConfigurationValue`, `idVendor`, `idProduct`, `locationID`, `IOCFPlugInTypes`.
2. **Legacy `IOCFPlugIn` COM Interfaces (`IOUSBLib.plugin`):**
   - `IOCreatePlugInInterfaceForService(service, kIOUSBDeviceUserClientTypeID, kIOCFPlugInInterfaceID, &plugIn, &score)` → `QueryInterface` for `kIOUSBDeviceInterfaceID942` (falling back through `650`, `500`, `320`, `300`, `245`, `197`, `187`, `182` — all binary-compatible prefix extensions of the same struct!).
   - `IOCreatePlugInInterfaceForService(ifaceService, kIOUSBInterfaceUserClientTypeID, kIOCFPlugInInterfaceID, &plugIn, &score)` → `QueryInterface` for `kIOUSBInterfaceInterface942` (falling back through `700`, `650`, `550`, `500`, `300`, `245`, `220`, `197`, `190`, `183`, `182`).
   - **Critical `IOUSBDeviceInterface` methods:** `CreateDeviceAsyncEventSource`, `USBDeviceOpen`, `USBDeviceOpenSeize`, `USBDeviceClose`, `GetNumberOfConfigurations`, `GetConfigurationDescriptorPtr`, `SetConfiguration`, `GetConfiguration`, `DeviceRequest`, `DeviceRequestAsync`, `DeviceRequestTO`, `DeviceRequestAsyncTO`, `ResetDevice`, `USBDeviceReEnumerate`, `CreateInterfaceIterator`, `GetLocationID`, `GetDeviceAddress`, `GetDeviceSpeed`, `GetDeviceBusMicroFrameNumber`, `USBDeviceSuspend`.
   - **Critical `IOUSBInterfaceInterface` methods:** `CreateInterfaceAsyncEventSource`, `USBInterfaceOpen`, `USBInterfaceOpenSeize`, `USBInterfaceClose`, `GetNumEndpoints`, `GetPipeProperties`, `GetPipeStatus`, `SetAlternateInterface`, `ReadPipe`, `WritePipe`, `ReadPipeAsync`, `WritePipeAsync`, `ReadPipeTO`, `WritePipeTO`, `ReadPipeAsyncTO`, `WritePipeAsyncTO`, `ReadIsochPipeAsync`, `WriteIsochPipeAsync`, `ControlRequest`, `ControlRequestAsync`, `ControlRequestTO`, `ControlRequestAsyncTO`, `AbortPipe`, `ResetPipe`, `ClearPipeStall`, `ClearPipeStallBothEnds`, `GetBusMicroFrameNumber`.
3. **Modern `IOUSBHost.framework` (Objective-C / Swift, macOS 10.15+):**
   - `IOUSBHostObject` (base class: `initWithIOService:options:queue:error:interestHandler:`, `enqueueDeviceRequest:data:completionTimeout:error:`, `enqueueDeviceRequest:data:completionTimeout:completionHandler:`, `descriptorWithType:length:index:languageID:requestType:requestRecipient:error:`, `ioDataWithCapacity:error:`).
   - `IOUSBHostDevice` (`configureWithValue:matchInterfaces:error:`, `resetWithError:`, `configurationDescriptorWithIndex:error:`, `deviceDescriptor`).
   - `IOUSBHostInterface` (`selectAlternateSetting:error:`, `copyPipeWithAddress:error:`, `interfaceDescriptor`, `configurationDescriptor`).
   - `IOUSBHostPipe` (`enqueueIORequestWithData:completionTimeout:error:`, `enqueueIORequestWithData:completionTimeout:completionHandler:`, `enqueueIORequestWithData:frameList:frameListCount:firstFrameNumber:completionHandler:`, `abortWithOption:error:`, `clearStallWithError:`, `descriptors`).

### 4.2 Kernel / Userspace Split & Transfer Dataflow

```text
  [Homebrew libusb / adb / dfu-util / openocd]        [Modern macOS / Swift / DriverKit App]
                       │                                                │
       IOCreatePlugInInterfaceForService()                   IOUSBHostDevice / IOUSBHostPipe
                       ▼                                                ▼
  [/System/Library/Extensions/IOUSBFamily.kext/Contents/PlugIns/IOUSBLib.plugin]  [IOUSBHost.framework]
                       └──────────────────┬─────────────────────────────┘
                                          │  IOConnectCallMethod / IOConnectCallAsyncMethod
                                          │  (Mach trap + IOAsyncReference64 CFRunLoopSource)
  ════════════════════════════════════════╪══════════════════════════════════════════════════
  KERNEL (XNU)                            ▼
     IOUSBDeviceUserClient / IOUSBInterfaceUserClient  (Kernel/Extensions/IOUSBFamily/src/)
       • Exclusive open / OpenSeize (detaches non-critical or yields to root/owner)
       • Control EP0 (wLenDone short-packet fix!), Bulk/Interrupt/Isoch async completion
       • Descriptor caching (GetConfigurationDescriptorPtr without re-querying bus)
       • ClearPipeStallBothEnds (UIMClearPipeStall + CLEAR_FEATURE ENDPOINT_HALT)
       • ResetDevice / ReEnumerateDevice (port reset + re-publish IOUSBInterface nubs)
                                          │
                                          ▼
     IOUSBDevice / IOUSBInterface / IOUSBPipe  →  EdenXHCIPort (31-DCI rings from P8-PERIPH-1)
                                          │
                                          ▼
                                 QEMU qemu-xhci (arm64 HVF & amd64 TCG)
```

**Key Kernel Details Required in `P8-DEXT-3`:**
- **`locationID` & `sessionID`:** `IOUSBDevice::SetProperties` must publish deterministic `locationID` (`(bus << 24) | (port1 << 20) | ...`) and monotonic `sessionID` (`uint64_t`) plus `IOUserClientClass = "IOUSBDeviceUserClient"` and `IOCFPlugInTypes` mapping `9dc7b780-9ec0-11d4-a54f-000a27052861` → `IOUSBFamily.kext/Contents/PlugIns/IOUSBLib.plugin`. Likewise `IOUSBInterface` publishes `IOUserClientClass = "IOUSBInterfaceUserClient"` and `IOCFPlugInTypes` mapping `2d9786c6-9ef3-11d4-ad51-000a27052861` → `IOUSBLib.plugin`.
- **Short-Packet Control Length Bug:** In `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.cpp:106`, `UIMDeviceRequest` unconditionally sets `request->wLenDone = request->wLength`. `IOUSBDeviceUserClient` (and `P8-PERIPH-1`'s `EdenXHCIPort` update) must propagate the true transferred byte count (`wLength - residualLength`) so `libusb` descriptor fetches (e.g., 255-byte string descriptor requests returning 26 bytes) do not read garbage or fail length validation.
- **Async Transfers (`IOConnectCallAsyncMethod`):** `IOUSBInterfaceUserClient` allocates an `IOMemoryDescriptor::withAddressRange` in the client's `task_t`, pins it for the transfer duration, submits to `IOUSBPipe::Read/Write` with an `IOUSBCompletion` callback, and invokes `sendAsyncResult64(asyncRef, status, {bytesTransferred})` on completion—waking `libusb`'s `IONotificationPortGetRunLoopSource` immediately.
- **HID Tools (`hidapi`, YubiKey FIDO2, QMK/VIA):** Already largely served by `Kernel/IOKitUser/hid.subproj/` (`IOHIDManager`) + `IOHIDFamily.kext`; `P8-DEXT-3` verifies `hidapi` (`BSD-3-Clause`) enumerates and exchanges feature/input reports on QEMU `usb-kbd`/`usb-mouse` alongside `libusb` bulk/control transfers.
- **`system_profiler SPUSBDataType` (`BSD/usr.sbin/system_profiler/`):** Walks `IOServiceMatching("IOUSBDevice")` in IORegistry and formats Apple-compatible tree + `-json` output (`_name`, `vendor_id`, `product_id`, `bcd_device`, `serial_num`, `manufacturer`, `location_id`, `device_speed`).

### 4.3 Strict License Boundary (`LGPL-2.1` Prohibition)

- **`libusb` (`LGPL-2.1-or-later`) MUST NEVER be vendored into EdenOS base OS (`Libraries/`, `contrib/`, `Frameworks/`, or `Kernel/`).**
- Instead, EdenOS implements the native `APSL-2.0` / `MIT` `IOKit/usb/IOUSBLib.h` + `IOUSBLib.plugin` + `IOUSBHost.framework` ABI. Third-party/Homebrew `libusb`, `adb` (`Apache-2.0`), `dfu-util` (`GPL-2.0`), `esptool` (`GPL-2.0`), and `openocd` (`GPL-2.0`) remain strictly **external user-installed binaries** (or ephemeral test binaries inside `tools/tests/` harnesses) that dynamically link against EdenOS's `IOKit.framework` and `CoreFoundation.framework` unmodified.

---

## 5. Pillar 4 — `CoreMediaIO.framework`, `CMIOExtension` Virtual Cameras & Capture Cards

### 5.1 Dual-Layer Architecture: Legacy DAL + Modern `CMIOExtension`

macOS apps split across two camera discovery/streaming APIs:
- **Apps & Runtimes (`AVCaptureSession` in `AVFoundation`, `WebKit`, `Chromium`/`Electron` WebRTC, Zoom, Discord, FFmpeg `avfoundation`):** Enumerate cameras via `AVCaptureDeviceDiscoverySession` / `CMIOObjectGetPropertyData(kCMIOObjectSystemObject, kCMIOHardwarePropertyDevices)` and stream `CMSampleBufferRef` via `CMIOStreamCopyBufferQueue`.
- **Virtual Camera Providers (OBS Virtual Camera, Continuity/Phone Cam bridges, ScreenCaptureKit-to-Camera relays, HDMI/UVC capture extensions):** Implement **`CMIOExtension`** (`CMIOExtensionProvider`, `CMIOExtensionDevice`, `CMIOExtensionStream`) packaged as a `.systemextension` (activated via `sysextd`) or `.appex` (discovered via `pkd`).

```text
  [OBS Studio / ScreenCaptureKit (P8-CAP)]           [EdenUVCVideo.kext (P8-PERIPH-5)]
       │ IOSurfaceCreateMachPort() (zero-copy)                  │ UVC IOSurface ring
       ▼                                                        ▼
  [CMIOExtension Provider (.systemextension)]         [UVC Bridge inside cmio-assistantd]
   (CMIOExtensionProvider / Device / Stream)                    │
       │ Mach/XPC frame notification (IOSurfacePort + PTS)      │
       └──────────────────────────┬─────────────────────────────┘
                                  ▼
                  [Services/cmio-assistantd]  (Mach service: com.apple.cmio.registerassistantservice)
                   • Registry of active virtual & hardware CMIO devices
                   • Discovers .systemextension (via sysextd) & .appex (via pkd)
                   • Fan-out zero-copy IOSurface Mach port + timing metadata to N clients
                                  │
                                  ▼
                  [Frameworks/CoreMediaIO.framework]
                   • C DAL API: CMIOObjectGetPropertyData, CMIOStreamCopyBufferQueue,
                                CMIODeviceStartStream / StopStream, property listeners
                   • ObjC Extension API: CMIOExtensionProvider/Device/Stream/Client
                                  │
                                  ▼
     [AVFoundation AVCaptureSession (P8-PERIPH-5)] ──► [WebKit / Chromium / Zoom / OBS]
```

### 5.2 Exact API Surface (`Frameworks/CoreMediaIO/`)

1. **Legacy DAL C ABI (`CMIOHardware.h`, `CMIOHardwareObject.h`, `CMIOHardwareDevice.h`, `CMIOHardwareStream.h`):**
   - `CMIOObjectGetPropertyDataSize` / `CMIOObjectGetPropertyData` / `CMIOObjectSetPropertyData` / `CMIOObjectHasProperty` / `CMIOObjectAddPropertyListener` / `CMIOObjectRemovePropertyListener`.
   - System properties: `kCMIOHardwarePropertyDevices`, `kCMIOHardwarePropertyDefaultInputDevice`, `kCMIOHardwarePropertyAllowScreenCaptureDevices` (honored for `P8-CAP` integration).
   - Device properties: `kCMIODevicePropertyDeviceUID`, `kCMIODevicePropertyModelUID`, `kCMIOObjectPropertyName`, `kCMIOObjectPropertyManufacturer`, `kCMIODevicePropertyStreams`, `kCMIODevicePropertyTransportType` (`kIOAudioDeviceTransportTypeVirtual`, `kIOAudioDeviceTransportTypeUSB`).
   - Stream operations: `CMIOStreamCopyBufferQueue(streamID, alteredProc, alteredRefCon, &queue)` (returns `CMSimpleQueueRef`), `CMIODeviceStartStream(deviceID, streamID)`, `CMIODeviceStopStream(deviceID, streamID)`, `kCMIOStreamPropertyFormatDescription`, `kCMIOStreamPropertyFormatDescriptions`, `kCMIOStreamPropertyFrameRate`.
2. **Modern `CMIOExtension` Objective-C ABI (`CMIOExtensionProvider.h`, `CMIOExtensionDevice.h`, `CMIOExtensionStream.h`, `CMIOExtensionProperties.h`):**
   - `CMIOExtensionProvider`: `+ (void)startServiceWithProvider:(CMIOExtensionProvider *)provider;` (registers `CMIOExtensionMachServiceName` with `cmio-assistantd` and enters dispatch runloop), `- (instancetype)initWithSource:(id<CMIOExtensionProviderSource>)source clientQueue:(dispatch_queue_t)queue;`, `- (BOOL)addDevice:(CMIOExtensionDevice *)device error:(NSError **)outError;`, `- (BOOL)removeDevice:(CMIOExtensionDevice *)device error:(NSError **)outError;`.
   - `CMIOExtensionDevice`: `localizedName`, `deviceID` (`NSUUID`), `legacyDeviceID`, `streams`, `addStream:error:`.
   - `CMIOExtensionStream`: `streamDirection` (`Source` / `Sink` — `Sink` enables OBS-style app-to-extension frame injection!), `clockType` (`HostTime` / `LinkedCoreAudioDeviceUID` / `Custom`), `- (void)sendSampleBuffer:(CMSampleBufferRef)sampleBuffer discontinuity:(CMIOExtensionStreamDiscontinuityFlags)discontinuity hostTimeInNanoseconds:(uint64_t)hostTimeInNanoseconds;`, `- (void)consumeSampleBufferFromClient:(CMIOExtensionClient *)client completionHandler:(...)`.
   - Protocols: `CMIOExtensionProviderSource`, `CMIOExtensionDeviceSource`, `CMIOExtensionStreamSource` (`formats`, `authorizedToStartStreamForClient:`, `startStreamAndReturnError:`, `stopStreamAndReturnError:`).

### 5.3 Zero-Copy `CVPixelBuffer` / `IOSurface` Frame Handoff & Interop

- **Zero-Copy Path:** When a provider calls `-[CMIOExtensionStream sendSampleBuffer:discontinuity:hostTimeInNanoseconds:]`, `CoreMediaIO` extracts the underlying `IOSurfaceRef` from the `CVPixelBufferRef` (`CVPixelBufferGetIOSurface`), creates a Mach send right via `IOSurfaceCreateMachPort(surface)`, and sends a compact 96-byte Mach message (`deviceUUID`, `streamUUID`, `surfacePort`, `pts`, `duration`, `pixelFormat`, `width`, `height`, `discontinuity`) to `cmio-assistantd`.
- **Multi-Client Fan-Out:** `cmio-assistantd` forwards the `IOSurface` Mach port to every subscribed `CoreMediaIO` client (e.g., Zoom + OBS preview simultaneously). Each client calls `IOSurfaceLookupFromMachPort` → `CVPixelBufferCreateWithIOSurface` → `CMSampleBufferCreateReadyWithImageBuffer` and enqueues it into its `CMSimpleQueueRef` (`CMIOStreamCopyBufferQueue`). Zero CPU pixel copies occur across the entire producer → broker → consumer pipeline.
- **Built-in Reference Provider (`Services/EdenVirtualCamera/`):** Ships an official `CMIOExtension` `.systemextension` (`com.edenos.EdenVirtualCamera`) supporting both a built-in SMPTE color-bar / live-clock NV12 (`'420v'`) generator and a `CMIOExtensionStreamDirectionSink` input so any app (or `ScreenCaptureKit` from `P8-CAP`) can feed live frames into it.
- **Interop Summary:**
  - `P8-EXT` (`pkd`): `cmio-assistantd` listens for extension activation notifications from both `sysextd` (`.systemextension`) and `pkd` (`.appex`).
  - `P8-MEDIA-4` (`CoreVideo`/`CoreMedia`) & `P8-PERIPH-5` (`AVFoundation`/`EdenUVCVideo`): `AVCaptureDevice` queries `CoreMediaIO` for all video devices; `EdenUVCVideo.kext` publishes hardware UVC frames into `cmio-assistantd` using the same `IOSurface` Mach-port ring.
  - `P8-CAP` (`SkyLightServer`): `IOSurface` pixel formats (`'BGRA'`, `'420v'`, `'420f'`) match `SkyLightServer` capture rings directly.

---

## 6. Upstream-First License Audit, Dual-Arch Constraints & Staged Implementation Plan

### 6.1 Upstream-First SPDX License Audit

| Component | Upstream / Origin | License (SPDX) | Disposition |
| :--- | :--- | :--- | :--- |
| XNU `IOUserServer` + `DriverKit` `.iig`/`.iig.cpp` | Apple OSS (`Kernel/xnu/iokit/DriverKit/`, already in-tree) | `APSL-2.0` | **REUSE IN-TREE** (flip `gIODKDebug` for FREEDOM policy) |
| `IOKitUser` (`IOKit.framework`, `IOCFPlugIn.c`, `hid.subproj/`) | Apple OSS (`Kernel/IOKitUser/`, already in-tree) | `APSL-2.0` | **REUSE IN-TREE** (complete `usb.subproj/IOUSBLib.c`) |
| `HIDDriverKit` (42 files) | Apple OSS (`Kernel/Extensions/IOHIDFamily/HIDDriverKit/`, already in-tree) | `APSL-2.0` | **REUSE IN-TREE** (enable in build) |
| `IOUSBFamily` user clients + `IOUSBLib.plugin` | Apple OSS `IOUSBFamily` headers (`Frameworks/IOKit/usb/IOUSBLib.h`) + clean EdenOS implementation | `APSL-2.0` / `MIT` | **BUILD IN-TREE** (strictly permissive) |
| `DriverKit.framework` userspace runtime, `USBDriverKit`, `AudioDriverKit`, `IOUSBHost.framework` | Apple OSS `DriverKit` public headers (`APSL-2.0`) + clean EdenOS C++/ObjC runtime | `APSL-2.0` / `MIT` | **BUILD IN-TREE** |
| `SystemExtensions.framework`, `sysextd`, `systemextensionsctl` | Clean EdenOS implementation using existing `contrib/sqlite3` (`Public Domain`) | `MIT` / `BSD-2-Clause` | **BUILD IN-TREE** (zero duplicate sqlite vendoring) |
| `CoreMediaIO.framework`, `cmio-assistantd`, `EdenVirtualCamera` | Clean EdenOS implementation matching Apple `CoreMediaIO` / `CMIOExtension` headers | `MIT` / `BSD-2-Clause` | **BUILD IN-TREE** |
| `hidapi` (reference/test) | `libusb/hidapi` | `BSD-3-Clause` | **PERMISSIVE** (usable for external/test verification; not required in base OS) |
| `libuvc` (reference) | `libuvc/libuvc` | `BSD-3-Clause` | **PERMISSIVE** (optional userspace UVC reference; hardware UVC owned by `P8-PERIPH-5`) |
| **`libusb`** | `libusb/libusb` | **`LGPL-2.1-or-later`** | **REJECTED FOR BASE OS** — MUST NOT be vendored. External/Homebrew runtime parity target ONLY. |
| **`webcamd` / `v4l2loopback` / `dfu-util` / `openocd`** | Various | **`GPL-2.0`** | **REJECTED FOR BASE OS** — external user-installed tools / test targets ONLY. |

### 6.2 Dual-Arch (`arm64` HVF + `amd64` TCG `-mno-avx -mno-avx2`) Constraints

1. **No AVX/AVX2 in Userspace or Frameworks:** All `DriverKit`, `IOUSBLib.plugin`, `IOUSBHost`, `CoreMediaIO`, and `EdenVirtualCamera` NV12/BGRA pattern generation code MUST compile cleanly with `-mno-avx -mno-avx2` on `amd64` (SSE2/scalar fallback only) and standard NEON/scalar on `arm64`.
2. **Exact 64-bit ABI & Struct Alignment:**
   - `IORPCMessageMach` / `IORPCMessage` (`Kernel/xnu/iokit/DriverKit/IORPC.h`) and `IOAsyncReference64` (`uint64_t[8]`) have identical 8-byte alignment on `arm64` and `amd64`, but `IOUSBDevRequestTO` / `IOUSBIsocFrame` in `IOUSBLib.h` have packed/mixed fields (`UInt8`, `UInt16`, `void *`). UserClient marshaling MUST use explicit fixed-width `struct` layouts (`uint64_t` scalar arrays + struct input/output) rather than passing raw host pointers blindly.
   - `IOCFPlugInInterface` COM vtables (`IUNKNOWN_C_GUTS` + method function pointers) must match Apple's exact slot ordering in `Frameworks/IOKit/usb/IOUSBLib.h` on both architectures.
3. **QEMU Dual-Arch USB & Camera Test Topology:**
   - Both `arm64` (`-M virt` + `-device qemu-xhci`) and `amd64` (`-M q35` + `-device qemu-xhci`) support attaching virtual `-device usb-kbd`, `-device usb-mouse`, and `-device usb-storage` (or `usb-serial`) directly to `EdenXHCIPort` with zero physical host USB passthrough required, enabling 100% deterministic CI verification on both architectures.

### 6.3 Proposed Strictly File-Disjoint Work Packages (`P8-DEXT-1` .. `P8-DEXT-4`)

| WP | Title | Exclusively Owned Paths (Zero Overlap) | Dependencies | Dual-Arch Verification Gate |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-DEXT-1`** | **`SystemExtensions.framework`, `sysextd`, `systemextensionsctl` & XNU FREEDOM Policy Flag** | `Frameworks/SystemExtensions/*`, `CoreServices/sysextd/*`, `BSD/usr.sbin/systemextensionsctl/*`, `Kernel/xnu/iokit/Kernel/IOUserServer.cpp` (L73 `gIODKDebug` default only), `tools/tests/HB-P8-DEXT-1-sysext-gate.sh` | None (integrates with existing `launchd` & `contrib/sqlite3`) | **`HB-P8-DEXT-1-sysext-gate.sh`** (`arm64` HVF + `amd64` TCG): Installs & activates an unsigned `.dext` and `.systemextension` via `OSSystemExtensionManager`, verifies `/Library/SystemExtensions/<UUID>/` + `systemextensionsctl list` shows `[activated enabled]`, upgrades version (`actionForReplacingExtension:` → `Replace`), then deactivates & `reset`s cleanly. |
| **`P8-DEXT-2`** | **`DriverKit` Userspace Runtime (`.dext`), `HIDDriverKit`, `USBDriverKit` & `AudioDriverKit` HAL Bridge** | `Frameworks/DriverKit/*`, `Frameworks/HIDDriverKit/*` (wiring `Kernel/Extensions/IOHIDFamily/HIDDriverKit/*` into userspace framework), `Frameworks/USBDriverKit/*`, `Frameworks/AudioDriverKit/*`, `Libraries/AudioDriverKitHALBridge/*`, `tools/tests/HB-P8-DEXT-2-driverkit-gate.sh` | `P8-DEXT-1` | **`HB-P8-DEXT-2-driverkit-gate.sh`** (`arm64` HVF + `amd64` TCG): Launches a real unsigned test `.dext` via `sysextd` → XNU `IOUserServer` check-in; verifies bidirectional `IORPC`, `IOBufferMemoryDescriptor` zero-copy shared ring read/write, `OSAction` async callback delivery, `HIDDriverKit` virtual report injection, and `AudioDriverKit` device appearing in `coreaudiod` HAL enumeration. |
| **`P8-DEXT-3`** | **`IOUSBDeviceUserClient` / `IOUSBInterfaceUserClient`, `IOUSBLib.plugin`, `IOUSBHost.framework` & `system_profiler SPUSBDataType`** | `Kernel/Extensions/IOUSBFamily/src/IOUSBDeviceUserClient.{h,cpp}`, `Kernel/Extensions/IOUSBFamily/src/IOUSBInterfaceUserClient.{h,cpp}`, `Kernel/Extensions/IOUSBFamily/src/IOUSBDevice.cpp` (`SetProperties`/`newUserClient`/`ResetDevice`), `Kernel/Extensions/IOUSBFamily/src/IOUSBInterface.cpp` (`SetProperties`/`newUserClient`), `Kernel/Extensions/IOUSBFamily/IOUSBLib.plugin/*`, `Kernel/IOKitUser/usb.subproj/IOUSBLib.c`, `Frameworks/IOUSBHost/*`, `BSD/usr.sbin/system_profiler/*`, `tools/tests/HB-P8-DEXT-3-usb-libusb-gate.sh` | `P8-PERIPH-1` (xHCI 31-DCI rings & async pipe completion) | **`HB-P8-DEXT-3-usb-libusb-gate.sh`** (`arm64` HVF + `amd64` TCG, QEMU `qemu-xhci` + `usb-kbd` + `usb-storage`): Verifies `system_profiler SPUSBDataType -json` enumerates devices with valid `location_id`/VID/PID; verifies `IOCreatePlugInInterfaceForService` + `IOUSBDeviceInterface942` & `IOUSBInterfaceInterface942` sync/async control & bulk transfers (including short-packet `wLenDone`), `IOUSBHostDevice`/`IOUSBHostPipe` ObjC API, and a `libusb`-Darwin-backend compatibility probe (matching `os/darwin_usb.c` exact call sequence: open, get config descriptor, claim interface, control/bulk transfer, clear stall, close). |
| **`P8-DEXT-4`** | **`CoreMediaIO.framework` (`CMIOHardware` + `CMIOExtension`), `cmio-assistantd` & `EdenVirtualCamera` Provider** | `Frameworks/CoreMediaIO/*`, `Services/cmio-assistantd/*`, `Services/EdenVirtualCamera/*`, `tools/tests/HB-P8-DEXT-4-cmio-vcam-gate.sh` | `P8-DEXT-1` (`sysextd`), `P8-MEDIA-4` (`CoreVideo`/`CoreMedia`), `P8-PERIPH-5` (`CMSimpleQueue` + `AVCaptureSession` wiring) | **`HB-P8-DEXT-4-cmio-vcam-gate.sh`** (`arm64` HVF + `amd64` TCG): Activates `com.edenos.EdenVirtualCamera.systemextension` via `sysextd`, verifies `CMIOObjectGetPropertyData(kCMIOHardwarePropertyDevices)` discovers it, streams 30 zero-copy `IOSurface`-backed NV12 frames via `CMIOStreamCopyBufferQueue` AND `AVCaptureSession` (`AVCaptureVideoDataOutput`), verifies non-zero luma/chroma checksums & monotonic PTS, and tests `CMIOExtensionStreamDirectionSink` external frame injection. |

---

## 7. Open Questions & Risks for Director Review

1. **Track #18 (`P8-PERIPH-5`) Re-Scoping Confirmation:** `Docs/research/wireless-bluetooth-camera-peripherals-architecture.md` originally placed `Frameworks/CoreMediaIO`, `Services/cmio-assistantd`, and `Services/EdenVirtualCamera` inside `P8-PERIPH-5`. This spec recommends cleanly transferring those three directories to **`P8-DEXT-4`** (leaving `P8-PERIPH-5` focused on `EdenUVCVideo.kext`, `CMSimpleQueue`, `CVPixelBuffer` YUY2, and `AVCaptureSession`). Director should confirm this boundary before scheduling both stages in parallel.
2. **XNU `OSKext::requestDaemonLaunch` Delivery Without Full `kextd`:** `IOService::startCandidate` (`IOService.cpp:4350`) invokes `OSKext::requestDaemonLaunch`, which queues into `sKernelRequests` and pings `host_get_kextd_port()` (`OSKext.cpp:365-395`). If EdenOS does not currently run a full `kextd` claiming `HOST_KEXTD_PORT`, `sysextd` (`P8-DEXT-1`) should either claim `HOST_KEXTD_PORT` directly (as root) or subscribe via a lightweight `IOKit` matching notification on `IOUserServer` stub entries. Claiming `HOST_KEXTD_PORT` inside `sysextd` is the cleanest zero-kernel-churn path and should be verified during `P8-DEXT-1`.
3. **Short-Packet `wLenDone` Fix Dependency (`EdenXHCIUSBBus.cpp:106`):** `P8-PERIPH-1` owns `EdenXHCIPort/`. If `P8-DEXT-3` starts before `P8-PERIPH-1` lands, `UIMDeviceRequest`'s hardcoded `request->wLenDone = request->wLength` will break `libusb` string-descriptor reads. Recommend enforcing `P8-PERIPH-1` as a hard prerequisite for `P8-DEXT-3` (while `P8-DEXT-1` and `P8-DEXT-2` can execute immediately in parallel with `P8-PERIPH-1`).
4. **USB Exclusive Seize (`USBDeviceOpenSeize`) vs. Kernel Class Drivers:** When `adb`, `dfu-util`, or `openocd` claims a USB interface that a kernel driver (e.g., `IOHIDFamily` or `IOUSBMassStorage`) has already opened, macOS's `USBInterfaceOpenSeize` terminates or detaches the kernel driver. Under EdenOS's FREEDOM policy, `IOUSBInterfaceUserClient::openSeize` should honor seize requests for root/owner processes cleanly and re-probe on close, while logging the detach to `os_log`.
5. **`.iig` Interface Generation Long-Term Strategy:** XNU's in-tree pre-generated `iig(DriverKit-254)` headers cover all base `DriverKit` and `HIDDriverKit` classes. For `USBDriverKit` and `AudioDriverKit`, we must confirm that the `IORPC` `msgid` 64-bit hashes match Apple's published SDK `.iig` signatures so third-party macOS `.dext` binaries (not just EdenOS-compiled ones) can dispatch against `DriverKit.framework` without ABI mismatch.
