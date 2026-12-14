# PD2 - PureDarwin storage, VirtIO, network, Wi-Fi, audio and filesystem kext audit

Scope: every driver directory in `puredarwin-ref/src/Kernel/Extensions/` that
belongs to storage, VirtIO, NICs, Wi-Fi, audio or filesystems. Sources are the
per-file SPDX lines and license headers, plus each directory LICENSE/README.
Raw per-directory scan: `out/PD2/license-scan.txt` (regenerated 2026-12-14).

Verdict rules: SAFE = BSD-2/3, MIT, ISC or APSL-2.0, or a dual license whose
permissive option we take; BLOCKED = GPL-only (never imported). Project default
for PureDarwin files without a header is BSD-2-Clause (`PUREDARWIN_LICENSE.txt`).

## License matrix

| Category | Directory | Files | License (source: header/SPDX) | Verdict |
|---|---|---:|---|---|
| Storage | IONVMEFamily | 4 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| Storage | IOVirtIOBlock | 4 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| Storage | IOStorageFamily | 28 | APSL-2.0 | SAFE |
| Storage | IOATABlockStorage | 7 | APSL-2.0 | SAFE |
| Storage | IOATAFamily | 23 | APSL-2.0 | SAFE |
| Storage | IOBDStorageFamily | 14 | APSL-2.0 | SAFE |
| Storage | IOCDStorageFamily | 17 | APSL-2.0 | SAFE |
| Storage | IODVDStorageFamily | 14 | APSL-2.0 | SAFE |
| Storage | IOSCSIArchitectureModelFamily | 78 | APSL-2.0 | SAFE |
| Storage | PDDiskImages2 | 4 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| VirtIO | IOVirtIOFamily | 2 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| VirtIO | IOVirtIOBlock | 4 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| VirtIO | IOVirtIOGPU | 13 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| VirtIO | IOVirtIONet | 2 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| VirtIO | IOVirtIOInput | 2 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| NIC | IONetworkingFamily | 52 | APSL-2.0 | SAFE |
| NIC | PDE1000 | 2 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| NIC | IOVirtIONet | 2 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| NIC | PDFBSDawg | 18 | MIT | SAFE |
| NIC | PDFBSDem | 42 | BSD-3-Clause, BSD-2-Clause | SAFE |
| NIC | PDFBSDigc | 21 | BSD-3-Clause, BSD-2-Clause, MIT | SAFE |
| NIC | PDFBSDix | 50 | BSD-3-Clause, BSD-2-Clause, MPL-2.0 OR BSD-2-Clause | SAFE |
| NIC | PDFBSDrge | 14 | BSD-2-Clause, MIT | SAFE |
| NIC | PDFBSDiwn | 9 | MIT | SAFE |
| NIC | PDFBSDrtwn | 165 | BSD-2-Clause, MIT | SAFE |
| NIC | PDFBSDrun | 6 | MIT | SAFE |
| NIC | PDFBSDwcn36xx | 21 | ISC, MPL-2.0 OR BSD-2-Clause | SAFE (GPL word only in MODULE_LICENSE) |
| NIC | PDQwx | 8 | ISC (OpenBSD), MIT | SAFE (GPL is a comment about MHI) |
| NIC | PDUSBNCM | 4 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| NIC | PDRealtek8111 | - | absent from the reference tree | N/A |
| Wi-Fi | IO80211Family | 58 | MPL-2.0 OR BSD-2-Clause, OpenBSD ISC/BSD net80211 | SAFE |
| Wi-Fi | PDFBSDiwlwifi | 230 | GPL-2.0 OR BSD-3-Clause (dual) | SAFE (BSD-3 chosen) |
| Wi-Fi | PDFBSDrtw88 | 64 | GPL-2.0 OR BSD-3-Clause (dual) | SAFE (BSD-3 chosen) |
| Wi-Fi | PDFBSDrtw89 | 98 | GPL-2.0 OR BSD-3-Clause (dual) | SAFE (BSD-3 chosen) |
| Wi-Fi | PDFBSDrtwn | 165 | BSD-2-Clause, MIT | SAFE |
| Wi-Fi | PDFBSDiwn | 9 | MIT | SAFE |
| Wi-Fi | PDFBSDrun | 6 | MIT | SAFE |
| Wi-Fi | PDFBSDwcn36xx | 21 | ISC | SAFE |
| Wi-Fi | PDQwx | 8 | ISC | SAFE |
| Audio | IOAudioFamily | 29 | APSL-2.0 (1 MIT glue file) | SAFE |
| Audio | RavynHDAudio | 4 | no header; project default BSD-2 | SAFE (header gap noted) |
| Audio | PDUSBAudio | 4 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| Filesystem | apfs | 6 | MIT | SAFE |
| Filesystem | ApfsFileSystemDriver | 2 | MIT | SAFE |
| Filesystem | ext4 | 9 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| Filesystem | Ext4FileSystemDriver | 2 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |
| Filesystem | cd9660 | 14 | Apple APSL-2.0 | SAFE |
| Filesystem | hfs | 70 | Apple APSL-2.0 / Apple OS reference license | SAFE |
| Filesystem | HFSEncodings | 5 | Apple APSL-2.0 / Apple OS reference license | SAFE |
| Filesystem | msdosfs | 14 | Apple APSL-2.0 | SAFE |
| Filesystem | AppleFileSystemDriver | 6 | Apple APSL-2.0 | SAFE |
| Filesystem | PDLifs | 4 | MPL-2.0 OR BSD-2-Clause | SAFE (BSD-2 chosen) |

BLOCKED: none. The three Linux-derived Wi-Fi trees are dual-licensed; we take
the BSD-3-Clause option, which the file headers explicitly allow, so no GPL
code enters the tree. PDDRM* (PD3-owned, out of scope) was not audited here.

## Integration (arm64)

- Imported `Kernel/Extensions/IONVMEFamily`, `IOVirtIOFamily`, `IOVirtIOBlock`
  verbatim from the reference (license headers untouched); added Eden bmake
  Makefiles and wired all three into the arm64 and x86_64 SUBDIR lists.
- IONVMEFamily bundle id is Apple's `com.apple.iokit.IONVMEFamily`;
  IOVirtIOBlock depends on `org.puredarwin.iokit.IOVirtIOFamily` per its
  OSBundleLibraries. Both are included in the regenerated arm64 kernelcache.
- IOVirtIOGPU is independent of PDDRM but is not in the first boot set: it
  includes `Libraries/PDSurface/include` (PDSurface.h/PDSurfaceProtocol.h),
  which is not in the Eden tree, and exposes IOGraphics user clients. It is
  deferred to the PDSurface/display owner rather than importing that library
  here.

## Proof

- Static (host-only): `tools/tests/PD2-kc-check.sh` PASS over
  `../build/sysroot-PD2` (manifest lists all three kext ids, each binary is an
  arm64 Mach-O); output `tools/tests/PD2-kc-check.host.txt`.
- arm64 build: `out/PD2/build-kexts.log` (three kexts compile and link,
  IONVMEFamily c904ebdf, IOVirtIOFamily 8de1d834, IOVirtIOBlock 4fbdc530);
  kernelcache 981bf25f regenerated with `tools/tests/B1-kc.sh`.
- Boot: `../fleet/test-requests/PD2.md` cold boot with extra QEMU
  virtio-blk-pci (0x1af4:0x1042) and nvme (0x1b36:0x0010) disks. r2 PASS
  (BULKTEST3, wall 148s, 3/3 probes): `IONVMEFamily: published nvme0
  nsid=1 blocks=32768 blockSize=512 model='QEMU NVMe Ctrl'`,
  `IOVirtIOBlock: 32768 blocks of 512 bytes (16 MB), read-only, flush`,
  `IOVirtIOTransport: 5 vendor caps, common=1 notify=1 isr=1 device=1`.
  r1 reached login and attached both drivers but its probes failed only
  because `dmesg` output is binary and `grep` printed "Binary file matches";
  r2 added `grep -a` with no artifact change.
- Promoted after the PASS under `../coord/buildlock`: kernelcache 981bf25f
  and the three kext bundles into `../build/sysroot-arm64`.


