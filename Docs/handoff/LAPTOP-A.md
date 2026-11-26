# Laptop profile (milestone A): handoff, 2026-11-26

Branch `laptop-profile` (from `fork/darwin-dev` 049230ca4b). **Nothing committed.**

## Done (tested)
- `tools/bootloader/uefi_stub.c`: loads `\ravyn\root.img` from the boot volume
  into a staging buffer above 960 MiB, places it in the booter region
  `[kaddr, kaddr+ksize)` after the kexts, copies it after ExitBootServices,
  and publishes `/chosen/memory-map/RAMDisk` {base, size}
  (IOKitBSDInit.cpp:489-499).  The ramdisk must be inside the booter region:
  `ml_static_ptovirt()` is `paddr | VM_MIN_KERNEL_ADDRESS` and is only mapped
  there (first try panicked in mdevstrategy with CR2 = VM_MIN_KERNEL_ADDRESS +
  phys).  Region ceiling is `XNU_BOOT_DATA_MAX_END` 960 MiB (NKPT).
- `tools/image/usbdisk.py` (new): GPT + FAT32 ESP stick image (mtools,
  sparse), extracts the bare HFS volume for md0, `verify` subcommand.
- `tools/xnu-boot.sh`: `--laptop` (usb.img on qemu-xhci usb-storage, no SATA
  disk, 8 GiB, -smp 4, Skylake-Client, rd=md0, root image with 256 MiB free
  instead of 1229 so it fits under 960 MiB; stamp keyed `-free256`) and
  `--no-serial`.
- Result: `out/laptop-b`: firmware -> loader -> ramdisk -> `BSD root: md0` ->
  launchd -> `login:` in 24 s.  L1 gate step 2 passes: root st_dev 1,0 ==
  /dev/md0, memsize 8583294976.
- `tools/tests/L1-laptop-gate.sh` + `L1-laptop-serial.txt` (new).
- Unrelated, also uncommitted: `AGENTS.md`, `Kernel/AGENTS.md`,
  `Libraries/Libsystem/CommonCrypto/AGENTS.md`, `../coord/s10-COMMON-template.md`
  (drafts for review).

## Open (priority order)
1. **No UART => boot stalls** (blocks real laptops, they have no COM1).
   `--no-serial` (`-serial none`) stalls ~1 s after power-on; `-serial null`
   boots.  OVMF alone without the ESP runs fine with `-serial none`
   (fw-none ints=1961), so the stall is on the loader path: guest stops
   taking timer interrupts with RIP in firmware (0x7fe82e8c, out/ns-trace).
   Suspect `find_console()`/ConOut or a firmware SerialIo call made by the
   loader when no 16550 exists.  Next: bisect with loader logging to screen
   only; check XNU `serial=3` boot-arg behaviour with no UART too.
2. SMP: ACPI lists 4 CPUs (4x `ACPICPU::start`) but hw.ncpu=1.
3. Laptop-only log noise: first `vfs_mountroot` errno 19 (md0 is present
   before hfs.kext registers; XNU's own retry succeeds), `mount(2) failed` x2,
   swapfile ENOSPC x2 (256 MiB free).
4. QEMU runs x86-on-ARM TCG single-threaded by default; -smp 4 shares one host
   thread (try `-accel tcg,thread=multi` for speed).
5. Then milestone "black box": USB log written by the loader on next boot.

## Rerun
`tools/tests/L1-laptop-gate.sh` (fails at step 3 until item 1 is fixed).
