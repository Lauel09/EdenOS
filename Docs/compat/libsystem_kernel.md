# libsystem_kernel - rolling compat notes (latest: C246 breadth 21, CANON Phase 1)

- Probe tools/tests/C246-probe.c: C243's set unchanged (first 2168
  host lines byte-identical to tools/tests/C243-probe.host.txt) plus 6
  c246 groups (host golden two identical runs sha256 039547b6,
  --check-host PASS n=2227; probe-only, no libsystem_kernel source
  change).
  - c246.ps: child pgid/session, wait4 rusage, waitid WNOWAIT then
    reap, wait ECHILD, get/setpriority, rlimit lower/restore, times
    monotonic, process cputime.
  - c246.mm: mach_vm alloc/region/protect/dealloc, msync on a gone
    region, map size 0, mprotect shared read-only fd, mincore of a file
    page, MAP_SHARED|ANON across fork, mlock/munlock, host page size.
  - c246.ipc: send to a null port, receive timeout, qlimit-1 send
    timeout, MACH_RCV_TOO_LARGE then retry, port-set receive, OOL
    descriptor roundtrip, mach_thread_self refs, insert_right refs,
    drain.
  - c246.aio: unsubmitted error/return, pipe read/write, write on a
    read-only fd, read on a directory, cancel none/done, suspend
    null/done, lio bad opcode.
  - c246.ptrace: unattached read/write/continue/step/thupdate/
    attachexc/kill, traceme self.
  - c246.proc: taskallinfo, region + region path, fd vnode/socket
    flavors, rusage V0/V4/bad pid, bad pid, proc_name/proc_pidpath
    tiny buffers.
- Guest: r1 18:24 FAIL inlane=1, c246.ptrace.attachexc_child (guest
  kernel PT_ATTACHEXC on a running child returns 0, host EPERM;
  ptrace is a direct syscall, no libsystem_kernel wrapper) classified
  known_outoflane like the c218.ptrace handovers; r2 18:36 PASS
  n=2227 diffs=56 all known_outoflane (fleet/test-results/C246.md).
- Golden is a host fact, not a ravynOS claim: values that differ in
  the guest are triaged in the guest run and either fixed in-lane or
  recorded as known_outoflane with the observed reason.
- Previous: C243 breadth 20 (n=2165, 55 known, PASS) -
  fleet/reports/C243-report.md.
