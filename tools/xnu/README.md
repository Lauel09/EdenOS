# tools/xnu

`Kernel/xnu` is Apple's release named in base.txt with the EdenOS changes in it.
Change the kernel there, like any other source.

- `../kbuild-arm64.sh`, `../kbuild-amd64.sh`: build and install the kernel (both run `../kbuild-xnu.sh`, which installs with install-kernel.sh).
- update.sh <tag>: merge another Apple release into Kernel/xnu; `--apply` takes the result over.
- sync-sdk.sh: refresh the kernel headers in Developer/EdenOS.sdk after a kernel change that touches them.
- kexts.sh arm64|amd64: check the built kexts against the built kernel (check-kext-abi.py, check-kext-deps.py and kxld-test/).
- symalias.sh: host wrapper that feeds make_symbol_aliasing.sh an SDK containing availability.pl.

One-CPU boot, to tell SMP faults from others (XNU's `cpus=` boot-arg): clone the image directory, rewrite `/boot-args` on the ESP and boot the clone with `--reuse-img`:
`cp -cR <img-dir> <img-dir>-cpu1; printf 'serial=3 eden.autologin=1 cpus=1\n' | mcopy -o -i <img-dir>-cpu1/desktop.esp.img - ::/boot-args`
