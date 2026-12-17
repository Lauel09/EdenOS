# HB-L1-smp4-stress: ARM64 4-CPU SMP Real-Workload Stress Gate (`-smp 4 -m 4G`)

Verify EdenOS ARM64 XNU (`RELEASE_ARM64_QEMU_VIRT`) under cold `-smp 4 -m 4G` HVF boot
with a 60-second concurrent workload across all 4 CPUs:
- 16-way `posix_spawn`/`fork` + `waitpid`
- 4-thread `mmap`/`mprotect`/`munmap` + page-fault integrity verification
- 2-pair cross-thread Mach port send/receive + 2-thread `kqueue` event churn
- 4-thread HFS+ create/write/fsync/read-verify/rename/unlink + `sync` + `fsck_hfs -n -l`
- 0 kernel panics, 0 stuck `U`-state tasks, R1-R9 boot ladder green

```req
ready: yes
mode: serial
smp: 4
mem: 4G
timeout_s: 480
artifacts:
  System/Library/Kernels/kernel 6585bf9184ed5221ba71b92308db480b0f032f5accc999e07f63816565f897bb
  System/Library/Kernels/kernelcache e2fd4a562a0474902427f77c84ac4bbcc4726186cc7e645b109cc0cdd800852e
  usr/local/bin/HB-L1-smp4-stress 3a7a2fc528308c9a9ca784de4c4618f57dbe9c4f415633d6251e2c55e5716b68
probes:
  /usr/local/bin/HB-L1-smp4-stress 60 /tmp/smp4-mnt => HB-L1-SMP4-STRESS-PASS
  sync; sync; /usr/local/bin/HB-L1-smp4-stress --unmount /tmp/smp4-mnt && /sbin/fsck_hfs -n /dev/rdisk1 => appears to be OK
```
