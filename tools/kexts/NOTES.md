# E4 kext notes — Apple OSS kexts, unmodified, 10.15-era tags

## Sources of truth used
- Candidate tags and dates: git clone of `https://github.com/apple-oss-distributions/<repo>`
  (`git for-each-ref --sort=creatordate`), recorded in `kexts.conf` by repo URL,
  tag and resolved commit. No Apple source is committed to this repo.
- Build flags: `project.pbxproj` of the pinned tag (e.g. IONetworkingFamily
  Development config: `KERNEL_MODULE=YES`, `MODULE_IOKIT=YES`,
  `GCC_PREPROCESSOR_DEFINITIONS=(__PRIVATE_SPI__, IOASSERT=1)`,
  `WARNING_CFLAGS=(-Wmost -Wno-four-char-constants -Wno-unknown-pragmas)`;
  `kext.xcconfig` adds the `kasan` variant only). Sources are compiled with
  those definitions plus our toolchain's `-DKERNEL`, `-fapple-kext` (the same
  shape as `BSD/share/mk/rvn.kext.mk`).
- Guest class inventory: `tools/tests/E4-survey.sh` (public `IOServiceMatching`).

## Passed gate
- `IONetworkingFamily` tag `IONetworkingFamily-139.140.2` (2020-07-29,
  commit `47de9549c41`), repo `apple-oss-distributions/IONetworkingFamily`.
  Chosen because `OSBundleLibraries` lists only `com.apple.kpi.*` (no other
  kext dependency) and its `IONetworkStack` personality matches `IOResources`
  with `IOResourceMatch=IOBSD` — present in the guest. Gate `E4-load-IONetworkingFamily`
  PASS: loaded, `start()`ed, `IONetworkStack` instance in IORegistry, no panic.

## SDK / KPI gaps worked around in ravyn-owned paths (no Apple source edited)
1. `IOKit/network/*.h` (IONetworkingFamily's `InstallHeaders` target output)
   and `IOKit/hidsystem/*.h` (IOHIDFamily) are absent from our SDK. `build.sh`
   exposes the exact headers from the same fetched Apple source through a
   build-time symlink shim. Permanent fix belongs to the SDK owner.
2. `net/if.h` private constants (`IFNET_LQM_THRESH_*`) are compiled out of our
   SDK headers; Apple's kext SDK is `unifdef`'d with private sections kept.
   `build.sh` adds `-DPRIVATE` so Apple's own XNU definitions are used.
3. `san/memintrinsics.h` and the Kernel.framework `PrivateHeaders` are not on
   the default kext include path; added explicitly in `build.sh`.
4. **KPI bug (cross-lane request):** `Kernel/xnu/libkern/kmod/c_start.c`
   (ravyn-added, March 2026) declares `__cxa_atexit` as
   `void __cxa_atexit(void)` and returns nothing. `libkmod.a`'s `c_start.o`
   has the same no-op. A clang-built C++ kext calls the standard ABI and tests
   the return, so garbage in `%eax` triggers `ud2` (panic trap 6 in
   `__GLOBAL__D_a` during `OSRuntimeInitializeCPP`). Observed:
   `last loaded kext ... IONetworking!F 3.4`, RIP in `__GLOBAL__D_a+0x5c`.
   Fixed locally in `tools/kexts/kmod_glue.c` (correct ABI, returns 0) instead
   of `-lkmod`. **Request:** fix the kernel/libkmod stub signature and return
   so the local glue can be dropped.
5. `-Wno-error=c++11-narrowing` matches the older Apple clang used for these
   sources (no source edit).

## Blocked candidates (recorded, not guessed)
- `IOHIDTestDriver` (IOHIDFamily-1090.270.6): personality matches `IOResources`/
  `IOBSD` and would start, but 63 undefined C++ symbols from `IOHIDDevice`
  are absent from the in-tree IOHIDFamily kext (it is built from a different,
  older subset with no `IOHIDDevice.cpp`). Needs the full Apple IOHIDFamily
  built/staged as a dependency (cross-lane request to the IOHIDFamily owner).
  Later tags (1446.x) additionally require `HIDDriverKit/IOHIDDevice.h`, a
  generated DriverKit header our SDK lacks.
- `AppleSamplePCI` (IOPCIFamily-370.0.2): needs `IOKitUser/IOPCIDevice.h`,
  a generated private header absent from our SDK; and its `IONameMatch`
  (`ATY*`, `NVDA*`) does not match the guest's virtio/Intel PCI names.
- `AppleSCSIHBAEmulator` (IOSCSIParallelFamily-314.40.4): matches `IOResources`,
  but needs `IOSCSIParallelFamily` + `IOSCSIArchitectureModelFamily`, neither
  of which has a 10.15-era tag with a matching personality.
- `IONDRVSupport` (`IOGraphics-576.1`) has a personality matching the guest's
  `IOPCIDevice` named `display`, but its build hits SDK gaps all the way down:
  `IOKit/pci/IOAGPDevice.h`, `IOKitUser/IOPCIDevice.h`, `IOGraphicsKTrace.h`,
  `GTrace.hpp` and `<osmemory>`. Exposed the first four from fetched Apple
  source; `<osmemory>` is a libsyscall header our SDK lacks. Blocked.
- `AppleRAID-18` matches `IOMedia`, but requires `Content Hint=Apple_RAID`,
  which the guest's `IOMedia` does not publish.
- `IOCDStorageFamily-59`/`IODVDStorageFamily-43`/`IOBDStorageFamily-20.40.1`
  need `IOCDMedia`/`IODVDMedia`/`IOBDMedia` providers (absent in guest).
- `IOAudioFamily-300.2` has empty personalities; `IOFireWireFamily-475`
  uses pre-10.0 `com.apple.kernel.*` libraries and matches `IOFireWireNub`.
- `IOUSBMassStorageClass-408` matches `IOUSBInterface` (IOUSBFamily not in tree).
- `NFS-136.100.3` ships a codeless `nfs.fs`, not a kext.

## Guest class inventory (E4-survey, out/E4-survey)
YES: IOResources, IOService, IOPlatformExpertDevice, IOPlatformDevice, IOCPU,
IOPCIBridge, IOPCIDevice, IOMedia, IOStorage, IOFramebuffer, IONetworkStack.
NO: IOBSD (a resource, not a service), IOCDMedia, IODVDMedia, IOBDMedia,
IOUSBInterface, IOFireWireNub, IOHIDInterface, IOSMBusController,
AppleSMBIOS, IOEthernetController, IOSerialStreamSync.

Registry names (`E4-survey` with `tools/tests/E4-names.c`, public
`IORegistryEntryGetName`):
- IOPlatformDevice: chosen, efi, io-apic@0, pci, rtc, nvram, ps2controller
- IOPCIDevice: pci8086,29c0; pci8086,2918; pci8086,2922; display; ethernet;
  pci1af4,1005; pci8086,2930
- IOMedia: "ATA QEMU HARDDISK Media", "Untitled 1"
- IOFramebuffer: IOGOPFramebuffer
No Apple OSS kext at a 10.15-era tag has a personality matching these names
(AppleSamplePCI wants ATY*/NVDA*, AppleSMBIOS wants "bios", AppleRAID wants
Content Hint=Apple_RAID). This is why IONetworkingFamily (IOResources/IOBSD)
is the only unmodified kext that starts in this guest today.

## Regression floor (leg 1)
`tools/tests/Y4-regfloor.sh`: drawshot PASS (out/Y4-drawshot), wsdrawshot PASS
(out/Y4-wsdrawshot), multi-user login PASS (out/Y4-mulogin). Its phase gate
failed the unloaded baseline by 2 s (KERNEL-ROOT 30s vs 28s ceiling;
LOGIN-PROMPT 36s vs 34s) with host loadavg 23.40; re-running
`B4-phase-gate.sh out/Y4-mulogin` with `B4_PHASE_LOAD_BASELINE=1` PASS 2/2
(30s<=39s, 36s<=48s). Timing flake under load, not caused by E4 (no runtime
code changed).
