# libsystem_kernel - rolling compat notes (latest: C233 breadth 19, CANON Phase 1)

- Probe tools/tests/C233-probe.c: C228's set unchanged (C225+C228
  golden prefix byte-identical to tools/tests/C228-probe.host.txt,
  diff-verified) plus 12 groups prefixed c233 (65 lines; host golden
  two identical runs sha256 cb65f167, --check-host PASS n=2079;
  probe-only lane, no libsystem_kernel source change).
  - c233.clock: mach_approximate_time and
    mach_continuous_approximate_time are positive and not ahead of
    the exact clocks.
  - c233.ports: mach_port_set_seqno 42 read back through
    MACH_PORT_RECEIVE_STATUS (full count); get_srights after
    MAKE_SEND insert (1) and after mod_refs SEND +1 (still 1, host
    pins it); request_notification DEAD_NAME with MAKE_SEND from a
    receive-only port returns host MIG_TYPE_ERROR(-300) while
    MAKE_SEND_ONCE works; dnrequest_info totals.
  - c233.vm: VM_REGION_EXTENDED_INFO and VM_REGION_TOP_INFO full
    counts, share_mode, resident pages; minherit NONE visible in
    submap inheritance; mach_vm_behavior_set RANDOM; vm_copy equal;
    read_overwrite size 0 leaves the buffer; a read crossing from a
    live page into a deallocated neighbour returns kr1 with the size
    unchanged.
  - c233.mm: SEEK_DATA/SEEK_HOLE on a sparse file; mincore and msync
    on unmapped memory (host mincore returns 0, msync ENOMEM);
    unaligned mmap offset EINVAL; posix_madvise WILLNEED/DONTNEED;
    RLIMIT_MEMLOCK lowered to one page then mlock of two fails EAGAIN.
  - c233.msem: semaphore_signal_thread wakes a waiter blocked in
    semaphore_wait (waiter state polled through THREAD_BASIC_INFO
    before signalling); destroy.
  - c233.thr: THREAD_EXTENDED_POLICY set/get roundtrip (count, def
    flag); two suspends show suspend_count 2; task_threads after the
    join lists at least one non-null port (the exact count is racy).
  - c233.host: host_processor_info PROCESSOR_BASIC_INFO (cpu_type
    ARM64) and PROCESSOR_CPU_LOAD_INFO (ticks sum), counts agree
    with sysconf; thread_get_assignment (host MIG_BAD_ID -303);
    HOST_LOAD_INFO.
  - c233.proc: pid_for_task; proc_regionfilename suffix;
    proc_listchildpids/proc_listpgrppids (host returns a pid count,
    self/child found); PROC_PIDTASKALLINFO, PROC_PIDT_SHORTBSDINFO,
    PROC_PIDLISTFDS, PROC_PIDLISTTHREADS, PROC_PIDFDVNODEPATHINFO,
    proc_pid_rusage V4; getdtablesize with RLIMIT_NOFILE lowered to
    256; issetugid; getpriority/nice relation (after == min(before+5,
    20), nice returns it).
  - c233.sys: vm.loadavg (fscale), kern.osrelease, hw.ncpu and
    kern.argmax against sysconf, hw.optional.arm64,
    hw.byteorder, hw.cachelinesize (size query is 8 bytes on this
    host, value 128), KERN_PROC_PID kp_proc/kp_eproc.
  - c233.file: mkfifoat + fstatat, pathconf NAME_MAX, pipe
    PIPE_BUF (512), fsgetpath, futimes, fchflags UF_NODUMP set/
    clear, fchownat (-1,-1), fchmodat, renameat. The fhandle test
    is its own case c233_filefh (getfh/fhopen/F_GETPATH; host
    returns EPERM for getfh on regular files, in the repo dir and
    /tmp alike) so a guest crash costs one line.
  - c233.kq: EVFILT_VNODE NOTE_WRITE then NOTE_DELETE, EV_RECEIPT
    error with data 0, kevent64 EVFILT_USER trigger on ident 7.
  - c233.sock: unix dgram source path on recvfrom, send without
    destination EDESTADDRREQ(39).
- Golden is a host fact, not a ravynOS claim: values that differ in
  the guest (cpu counts, getfh, host assignment, VM flavors, ...)
  are triaged in the guest run and either fixed in-lane or recorded
  as known_outoflane with the observed reason.
- Guest: warm REQ-RUN PASS 2026-12-16 11:45 (C233-CHECK PASS n=2079 diffs=65 known_outoflane=65 inlane=0); r1 FAIL documented (2048-line probe cap) and fixed.
