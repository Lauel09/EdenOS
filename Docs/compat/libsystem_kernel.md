# libsystem_kernel - rolling compat notes (latest: C243 breadth 20, CANON Phase 1)

- Probe tools/tests/C243-probe.c: C233's set unchanged (first 2082
  host lines byte-identical to tools/tests/C233-probe.host.txt) plus 5
  groups prefixed c243 (host golden two identical runs sha256
  29c8e86b, --check-host PASS n=2165; probe-only lane, no
  libsystem_kernel source change).
  - c243.fd: F_DUPFD/F_DUPFD_CLOEXEC flags, dup2 self/bad/huge, shared
    offset across dup, O_NONBLOCK roundtrip, F_NOCACHE, F_RDAHEAD,
    F_PREALLOCATE, classic vs OFD (F_OFD_*) lock conflict between two
    opens and sharing through dup, F_GETNOSIGPIPE, F_FULLFSYNC on a
    pipe, F_SETOWN/F_GETOWN, O_DIRECTORY/O_NOFOLLOW/openat(-1) errnos,
    ftruncate read-only vs /dev/null, read through a dup after the
    original close.
  - c243.mmap: mprotect PROT_NONE->RW then spanning, unknown prot
    bits, unaligned mprotect/munmap, len 0, bad fd, MAP_SHARED|MAP_ANON,
    msync visible/bad flags/unaligned, mincore resident,
    MADV_DONTNEED/FREE_REUSABLE/FREE_REUSE, MAP_FIXED replacement,
    posix_madvise bad advice.
  - c243.proc: PROC_PIDTBSDINFO, TASKINFO, LISTFDS (our fd present),
    FDVNODEPATHINFO, FDPIPEINFO, LISTTHREADS + THREADINFO,
    VNODEPATHINFO (cdir; rdir empty on host), WORKQUEUEINFO (host 0),
    proc_name, proc_pidpath, forked-child bsdinfo (pid/ppid; pid 1 is
    EPERM only for non-root, so it is not a fair check), bad flavor,
    bad fd.
  - c243.sig: sigaction ignore/SA_RESTART roundtrip, SIGKILL action
    EINVAL, pending/sigwait, unblockable SIGKILL/SIGSTOP, SA_RESETHAND,
    SA_NODEFER vs deferred, altstack enable/disable, sigfillset,
    kill(0)/kill(-pgrp), WUNTRACED stop + SIGCONT, pthread_sigmask.
  - c243.sock: socketpair, SCM_RIGHTS fd passing, dgram zero-length,
    EPIPE on a closed unix peer, TCP loopback listen/connect/accept
    port/addr, SO_ACCEPTCONN, TCP_NODELAY, SO_LINGER, SO_RCVBUF clamp,
    bad optname, nonblocking accept, MSG_PEEK, shutdown unconnected.
- Golden is a host fact, not a ravynOS claim: values that differ in
  the guest are triaged in the guest run and either fixed in-lane or
  recorded as known_outoflane with the observed reason.
- Guest: PASS 2026-12-16 17:04 warm, n=2165, diffs=55 all
  known_outoflane (fleet/test-results/C243.md). c218.ptrace
  attach_stopped_poll/detach added as consequences of the documented
  c218.ptrace.attach handover.
- Previous: C233 breadth 19 (n=2079, 65 known, PASS) -
  fleet/reports/C233-report.md.
