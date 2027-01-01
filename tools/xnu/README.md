# tools/xnu

Auto-update pipeline for the XNU base. Design: Docs/kernel/K1.md.

- update.sh <tag>: shallow-fetch the Apple OSS tag, apply the patch stack, build arm64 out of tree; --arch=x86_64 builds amd64; --headers=DIR installs the headers into an SDK; --file-req appends an R-ladder request, --rebase stops at a conflicting patch, --no-build stops after patching.
- kexts.sh <tag> [--arch=x86_64]: after update.sh, build the kexts against that kernel under <build>/<tag>/kexts[-x86_64]; both compare the shared type layouts (check-kext-abi.py), arm64 also links a kernelcache, x86_64 checks the kext imports and dependencies and links them with KXLD on the host (kxld-test/).
- base.txt: pinned tag and commit sha.
- patches/series: ordered patch-dir names; each dir holds NN-*.patch git-format diffs, one feature per dir.
- symalias.sh: host wrapper that feeds make_symbol_aliasing.sh an SDK containing availability.pl.

One-CPU boot, to tell SMP faults from others (XNU's `cpus=` boot-arg): run `EDEN_BOOT_ARGS=cpus=1 sh tools/qemu/eden-desktop.sh ...` without `--reuse-img`, with its own `--img-dir`.

One-CPU boot, to tell SMP faults from others (XNU's `cpus=` boot-arg): clone the image directory, rewrite `/boot-args` on the ESP and boot the clone with `--reuse-img`:
`cp -cR <img-dir> <img-dir>-cpu1; printf 'serial=3 eden.autologin=1 cpus=1\n' | mcopy -o -i <img-dir>-cpu1/desktop.esp.img - ::/boot-args`
