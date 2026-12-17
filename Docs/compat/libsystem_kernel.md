# libsystem_kernel - rolling compat notes (latest: C322 breadth 31, CANON Phase 1)

- Probe tools/tests/C322-probe.c (MPL-2.0): C317's set unchanged plus 15
  breadth-31 groups (rlimit, thr_policy, workq, sem, shm, mq, sendmsg,
  spawnfa, kq_timer, machvm, guarded2, clock_np, osreason, ulock2,
  kdebug_audit), 3486 lines: rlimit corners, thread policy get/set/count,
  workq entry points, named and anonymous semaphores, POSIX shm, mq
  presence, sendmsg cmsg edges (SCM_RIGHTS, truncation, bad lengths,
  EPIPE), posix_spawn file actions, kevent timer filters, mach_vm
  map/write/region/protect/msync/page-query/dealloc, guarded fd matrix,
  clock_gettime_nsec_np ids, os_reason entry points, __ulock wait/wake
  corners, kdebug timestamps and audit-token path/signal shapes. Host
  golden two identical host runs sha256 e4161e8b, --check-host
  C317-CHECK PASS n=3486.
- Guest (../fleet/test-results/C322.md): r3 PASS (warm, 4 artifacts,
  C317-CHECK PASS n=3486 diffs=90 known_outoflane=90 inlane=0). The 90
  known diffs are the C309 set; every c322 line matched the host.
- Host-pinned library fixes: proc_signal_with_audittoken (c62_kernel.c)
  now returns EINVAL for sig <= 0 or sig >= NSIG (it was kill(pid, sig),
  so sig 0 returned 0; host pins EINVAL for 0 and 99999);
  syscall-arm64.map regained _select$NOCANCEL and _pselect$NOCANCEL
  (host exports both and sysroot libsystem_c.dylib has an undefined
  _select$NOCANCEL). Rebuilt dylib 00cfa9ed, exports identical to the
  C309-PASS 1106e0b8 (1599 symbols), promoted to ../build/sysroot-arm64.
- Probe-only fixes (not OS bugs): the sendmsg case ignores SIGPIPE
  (MSG_NOSIGNAL is not honoured by the guest kernel), au.pidpath
  compares the audittoken path basename to getprogname() (host and guest
  install names differ), sem_getvalue lines print gv plus a fixed marker
  (the host can return 0 without writing the value).
- x86_64 paths untouched: the c62_kernel.c change is arch-neutral and
  the map is arm64-only.

- Probe tools/tests/C317-probe.c (MPL-2.0): C309's set unchanged plus 6
  breadth-30 groups (openx, guarded, fileport, spawnnp, kq_ext, sel_ext),
  3366 lines: __open_extended/__mkdir_extended/__mkfifo_extended/
  __fchmod_extended/__fstat_extended/__lstat_extended/__chmod_extended,
  guarded_open_np/guarded_write_np/guarded_pwrite_np/guarded_writev_np/
  change_fdguard_np/guarded_close_np/guarded_kqueue_np, fileport_makeport/
  fileport_makefd/posix_spawn_file_actions_add_fileportdup2_np,
  posix_spawnattr_getpcontrol_np/getprocesstype_np/get_qos_clamp_np/
  getcpumonitor/setcpumonitor_default/getmacpolicyinfo_np, kevent_qos/
  kevent_id/__kqueue_workloop_ctl, select$DARWIN_EXTSN/select$NOCANCEL/
  poll$NOCANCEL. Host golden two identical host runs sha256 d22c4e69,
  --check-host C317-CHECK PASS n=3366.
- Guest (../fleet/test-results/C317.md): r1 PASS twice (BULKTEST3 cold
  185s, BULKTEST2 cold 187s; 4 artifacts incl. the C309-PASS library
  1106e0b8), C317-CHECK PASS n=3366 diffs=91 known_outoflane=91
  inlane=0. Every c317 line matched the host: no new library bug and
  no new kernel handover. The 91 known diffs are the C309 set.
- Probe tools/tests/C309-probe.c (MPL-2.0): C298's set unchanged plus 16
  breadth-29 groups (guard, crash, e1, thr6, proc6, clock7, mm5, sock5,
  ipc2, fd5, filex3, vec2, sp4, sel2, sys3, more2), 277 new lines:
  guard pages, crash/signal info, invalid-argument errno matrix,
  pthread/thread traps, process/wait/id corners, clock corners,
  mmap/madvise/mincore matrix, socket argument corners, mach port and
  semaphore corners, fd/fcntl corners, *at path corners, readv/writev
  corners, posix_spawn corners, select/poll corners, sysctl/misc wrap,
  file offset/truncate corners. Host golden two identical host runs
  sha256 df091127, --check-host C309-CHECK PASS n=3320.
- Two C298 probe lines made environment-independent: c202.mmap.prot_unmapped
  mprotects a hole in our own 3-page mapping (host errno varied 12/13 with
  ASLR), c298.sys.pri/setpri emit inrange= and same= instead of the
  inherited nice value.
- Guest (../fleet/test-results/C309.md): r1 FAIL inlane=29 - 16 lines from
  the baseline library lacking the C298 wrapper fixes, 13 c309 lines;
  r2 with the rebuilt library PASSED (cold, 4 artifacts, serial
  C309-CHECK PASS n=3320 diffs=91 known_outoflane=91 inlane=0, wall 206s).
- No new libsystem_kernel source change was host-pinned. The rebuilt
  dylib (sha256 1106e0b8, exports unchanged, 1599 symbols) was promoted
  into ../build/sysroot-arm64 after the PASS.
- Newly classified kernel handovers (not libsystem_kernel):
  c309.e1.send_neg (sendto validation order), c309.e1.kill_neg2 (pgrp
  permission), c309.mm.mem_entry (mach_make_memory_entry_64),
  c309.sock.bind_long (long sun_path), c309.file.linkat_nofollow
  (symlink itself), c309.vec.rv_nullbase (readv EOF vs EFAULT),
  c309.more.fchmod_modebad (errno residue on success),
  c309.more.dirent_* (16-byte buffer to getdirentries).

- Probe tools/tests/C298-probe.c (MPL-2.0): C295's set unchanged plus 16
  breadth-28 groups (vec, fifo, flink, ulock, kq5, sel, sp3, ipc, aio4,
  clock6, thr5, proc5, mm4, sock4, sys2, more) and in-lane wrappers
  (task_read_for_pid, openat_dprotected_np). Host golden two identical
  host runs sha256 87ba9ef4, --check-host C298-CHECK PASS n=3038
  (c233.thr.task_threads and c273.kq.proc are host-nondeterministic and
  listed in known_outoflane).
- Guest (../fleet/test-results/C298.md): r1 probe-only FAIL with 5
  in-lane diffs, all in c298 groups (77 known_outoflane); after the
  wrapper fixes the request with request mtime 1797468843 PASSED (cold
  boot, 3 artifacts, marker ^C298-CHECK PASS, wall 164s).
- Host-pinned wrapper fixes in c29_kernel.c (no kernel change), each
  validated by a host harness that compiles the wrapper beside the real
  host calls:
  preadv/pwritev emulation validates a negative offset like the host
  (preadv: EBADF/ESPIPE first, EISDIR reported as EINVAL; pwritev:
  EINVAL first) and zero-length iovecs still reach the read/write op
  (pipe ESPIPE, dir EISDIR); freadlink maps a vanished path to EINVAL
  (host freadlink on an unlinked O_SYMLINK fd); mkfifoat/mknodat with an
  empty path validate the dirfd (-1 EBADF, regular fd ENOTDIR, dir fd
  ENOENT) and are never joined to "<dir>/" (that was EEXIST).
- Kernel handovers classified known_outoflane, not libsystem_kernel:
  c298.aio.pipe_cancel (kern_aio.c cancel differs), c298.sys.pri
  (scheduler priority value differs).

- Probe tools/tests/C295-probe.c (MPL-2.0): C284's set unchanged plus 8
  breadth-27 groups and a c295.lsk group (host golden two identical host
  runs sha256 c1efc4f2, --check-host C295-CHECK PASS n=2827, no diffs).
  - c295.fd: FD_CLOEXEC, F_DUPFD_CLOEXEC, dup2, readv/writev counts,
    EPIPE, nonblocking empty. c295.fc: F_GETPATH file/dir/bad,
    F_FULLFSYNC, F_PREALLOCATE, F_RDADVISE, F_NOCACHE, F_GETNOSIGPIPE,
    protection class, F_GETLK same/dup fd and O_RDONLY read lock.
  - c295.mm: unaligned offset, len 0, MAP_SHARED|ANON, msync async/sync/
    unaligned, MADV_FREE_REUSABLE/PAGEOUT, mincore PROT_NONE.
  - c295.aio: return twice, cancel done/all, zeroed aiocb, lio NULL
    list, write+fsync waits, bad fd. c295.sig: procmask old mask,
    pending, sigwait one/two, SA_RESETHAND, handler persistence,
    altstack, kill 0/self/pgrp, bad signo, signal() prev, EINTR sleep.
  - c295.ck: 6 clock ids get/res, bad id, monotonic, timebase,
    mach_wait_until now, tod/time, itimer real/virtual/bad.
  - c295.sem: trywait empty, getvalue ENOSYS, O_EXCL EEXIST, missing
    open/unlink, sem_init ENOSYS, shm create/truncate/two-mapping
    alias/unlink/gone, no-slash name, empty name EINVAL.
  - c295.sp: unknown flag bit, SETSIGMASK+SETSIGDEF child, SETPGROUP,
    addopen dir, addchdir missing, addopen O_CLOEXEC cleared, addopen
    fd -1, child exit status, spawnp empty PATH.
  - c295.lsk: preadv 0/NULL/-1/two-iovec offset and file offset,
    pwritev offset, freadlink symlink/small/regular/bad fd, mkfifoat
    ok/dup/regular fd/bad fd, spawnattr archpref default/set/get/
    clear/NULL/NULL attr.
- Guest (../fleet/test-results/C295.md): r1 FAIL was only
  c295.fc.protclass_get/set_bad - direct fcntl kernel/VFS handover, no
  libsystem_kernel wrapper (guest get ENOTSUP(45) vs host 3, guest
  set_bad r=0 vs host EINVAL(22)) - classified known_outoflane like the
  C228 fcntl.getprot/setprot pair. r2 PASS, r3 PASS n=2827 diffs=77
  known_outoflane=77 inlane=0. No
  libsystem_kernel source change was host-pinned.
- Probe children dying by design show in the warm console (SIGSEGV from
  the fork/exec edge cases, SIGSYS from the RWX child: W^X is FREEDOM).

- Probe tools/tests/C284-probe.c: C279's set unchanged plus 6 c284
  groups (host golden 6b5902dc, two identical host runs plus --check-host
  C284-CHECK PASS n=2677; c233.thr.task_threads and c273.kq.proc are
  host-nondeterministic and listed in known_outoflane).
  - c284.fd: dup2 same and high fd (high fd clamped to RLIMIT_NOFILE
    minus 1 and compared as eq/ge, since the guest's limit is lower
    than the host's: C284 r1 saw dup2(1000) EBADF and F_DUPFD(1000)
    EINVAL in the guest, so the raw fd number is not pinned),
    F_DUPFD min 0 and high, dup(-1),
    close twice, read/write on a closed fd, pipe end accmodes,
    read on the write end, write on the read end, nonblocking fill to
    EAGAIN, drain to EOF.
  - c284.lock3: F_SETLKW blocks until the holder unlocks (>=100ms),
    child F_SETLK conflict EAGAIN(35), child F_GETLK sees F_WRLCK with
    l_pid>0, flock LOCK_NB conflict, OFD set/get supported on host,
    pipe F_FULLFSYNC/F_GETPATH/F_PREALLOCATE EBADF(9),
    F_GET/SETNOSIGPIPE roundtrip.
  - c284.mm2: madvise SEQUENTIAL/RANDOM/NORMAL, MAP_NORESERVE, mmap
    fd -1 without MAP_ANON EBADF, mincore on PROT_NONE and length 0
    succeed, file mapping MADV_DONTNEED reloads from the file,
    msync MS_INVALIDATE.
  - c284.sigt: sigwait consumes a coalesced pending SIGUSR1 (nothing
    left pending), sigsuspend with handler EINTR, SA_NODEFER vs default
    handler-time mask, signal() previous dispositions, sigaction
    get-only, bad signo EINVAL.
  - c284.spawn: posix_spawn missing file returns ENOENT(2) without
    setting errno, spawnp missing same, addopen+adddup2, dup2 then
    close, close then dup2 (source fd >= 50), dup2 same fd,
    addchdir+addopen order (open path relative to the new cwd).
  - c284.sem: sem_init ENOSYS(78) on macOS 26 (pshared and not), named
    sem_open trywait/post/wait, sem_wait EINTR on SIGALRM,
    cross-process post; sem_timedwait is absent at runtime
    (dlsym present=0).
- Probes that crashed or hung on the host while writing this set and
  were dropped or reordered: posix_spawn_file_actions_addchdir(NULL)
  segfaults the host, and a second sigwait for a coalesced standard
  signal never returns.
- Guest result (../fleet/test-results/C284.md, PASS 03:41:05 for the
  refiled request; the tester numbered the rerun r1 again): PASS,
  n=2677 diffs=72 known_outoflane=72 inlane=0. The 72 are the C279
  set's already-classified kernel handovers/FREEDOM plus the two
  host-nondeterministic lines; no new in-lane diff.

- Probe tools/tests/C279-probe.c: C273's set unchanged plus 7 c279
  groups (host golden two identical runs sha256 a8c6b780, --check-host
  C279-CHECK PASS n=2601).
  - c279.spawnfa: posix_spawn_file_actions addinherit_np,
    addchdir_np/addfchdir_np, bad fd and bad dir, ENOEXEC,
    POSIX_SPAWN_CLOEXEC_DEFAULT.
  - c279.lock2: F_SETLK read lock and upgrade, F_GETLK on own lock,
    child conflict, flock, F_DUPFD_CLOEXEC, F_GETFD/F_GETFL/F_GETOWN,
    F_RDLCK on O_WRONLY, pipe bad fd.
  - c279.aio2: two outstanding reads with aio_suspend, aio_return
    twice, lio_listio WAIT/NOWAIT, aio_fsync, full and empty pipe,
    lio count 0.
  - c279.sigmask: sigwait with pending, full mask with KILL/STOP,
    sigaction flags, siginterrupt, resethand, handler count,
    pthread_sigmask, bad signal edges.
  - c279.mmapadv: madvise WILLNEED/DONTNEED/FREE/FREE_REUSABLE/REUSE,
    mprotect, msync, mincore, MAP_FIXED, bad args.
  - c279.clock: 6 clock ids getres/gettime range, bad id, monotonic
    order, timebase.
  - c279.errno: fd/path/wait/signal/sem/shm/mmap errors, sem and shm
    open edges, syscall() SYS_ matrix, mach traps.
- Host-pinned edges: posix_spawn file-action add* return the errno
  value with errno untouched; a spawn chdir to a missing dir makes
  posix_spawn itself return ENOENT; ENOEXEC is 8; F_GETLK does not
  report the caller's own lock (F_UNLCK); F_SETOWN on a regular file is
  ENOTTY; sem_getvalue is ENOSYS on macOS 26; mprotect to RWX on anon
  memory fails and prot 0x8 returns 0.
- Guest r1 FAIL inlane=2 (fleet/test-results/C279.md):
  c279.mm.prot_rwx guest r=0 host -1 (W^X: FREEDOM, kernel handover,
  classified known_outoflane like c222.mm.map_rwx) and c279.ck.set_bad
  guest r=0 errno=0 host -1 errno=1 (probe ran as root;
  libsystem_c clock_settime truncates tv_nsec to usec, so
  settimeofday succeeded and may have set the warm guest clock; the
  case is now clock_settime(CLOCK_MONOTONIC) -> EINVAL, no side
  effect). r2 (warm) FAIL inlane=5: the warm guest clock was left at the
  epoch by r1's set_bad, so c202.clock.mono_nonneg,
  c208.file.futimens_now_omit and c208/c225 sys.boottime differed
  (warm guest clock reset requested from BULKTEST). r3 cold
  (warm: no) PASS n=2601 diffs=73 known_outoflane=73 inlane=0
  (fleet/test-results/C279.md).
- Probe-only: no libsystem_kernel source change in this survey.

- Probe tools/tests/C273-probe.c: C257's set unchanged (first 2372 host
  lines byte-identical to tools/tests/C257-probe.host.txt) plus 6 c273
  groups (host golden two identical runs sha256 2c9bc601,
  --check-host C273-CHECK PASS n=2451).
  - c273.thrpol: THREAD_TIME_CONSTRAINT_POLICY get default/set/get/
    restore, THREAD_AFFINITY_POLICY get/set (host KERN_NOT_SUPPORTED 46
    on Apple silicon), THREAD_EXTENDED_POLICY get/set, bad flavor,
    count 0, task TASK_CATEGORY_POLICY get/set/bad flavor.
  - c273.sockopt: SO_TYPE/ACCEPTCONN/ERROR, RCVLOWAT/SNDLOWAT defaults
    and set, SNDBUF, RCVTIMEO, NOSIGPIPE, REUSEPORT (host get 512),
    TCP_KEEPALIVE, SO_NREAD after MSG_PEEK, SO_NWRITE, short
    getsockopt/setsockopt, bad fd, IP_TOS, IPV6_V6ONLY.
  - c273.spawnattr: getters on a fresh attr (flags 0, pgroup 0, empty
    masks, binpref count 0), setflags all-bits roundtrip,
    pgroup/mask/sigdefault/binpref set+get.
  - c273.kq: EVFILT_USER trigger/clear/delete, EV_ONESHOT,
    EVFILT_TIMER oneshot, EVFILT_SIGNAL, EVFILT_PROC NOTE_EXIT (host
    data 0), EVFILT_READ pipe, EV_RECEIPT, negative nchanges (host
    r=0), closed kqueue EBADF.
  - c273.procinfo: PROC_PIDTASKINFO/TASKALLINFO fields, short buffer
    (host r=0 ENOMEM), bad flavor, bad pid, PROC_PIDLISTFDS with pipe
    and kqueue, PROC_PIDFDPIPEINFO, PROC_PIDFDKQUEUEINFO,
    proc_pid_rusage V4.
  - c273.shm: shm_open/ftruncate/fstat/mmap MAP_SHARED second mapping,
    mach_make_memory_entry_64 + mach_vm_map alias,
    mach_vm_page_info BASIC (present, refs), name edges (empty EINVAL,
    long ENAMETOOLONG, missing ENOENT), shm_unlink twice.
- Guest r1 01:31 PASS n=2451 diffs=72 known_outoflane=72 inlane=0
  (fleet/test-results/C273.md): every diff is a pre-existing C257
  kernel-policy handover, no c273 line differs from the host.
- Probe-only: no libsystem_kernel source change in this survey.
- c233.thr.task_threads (C257 set) is host-nondeterministic (all_nz
  observed 1 and 0 on identical host runs); listed in known_outoflane
  instead of changing the C257 check.

- Probe tools/tests/C257-probe.c: C251's set unchanged plus 6 c257
  groups (host golden two identical runs sha256 f94ac052,
  --check-host C257-CHECK PASS n=2369).
  - c257.exc: task/thread exception port default/set/get/swap/clear,
    invalid behavior, EXC_BAD_ACCESS delivery (msg id 2401, exception,
    code count, thread+task port descriptors) and reply through the
    MOVE_SEND reply right.
  - c257.special: task kernel/host/bootstrap/access/debug port gets,
    bad flavor, host-port set, bootstrap clear/restore, access/debug
    set, thread kernel port get/set, thread bad flavor.
  - c257.tstate: suspended helper thread ARM_THREAD_STATE64 get, x0
    set/get roundtrip, restore, count 0/short, bad flavor,
    NEON/EXCEPTION/DEBUG state gets.
  - c257.portattr: receive status get, qlimit set, limits get/set,
    dnrequests size, context get/set, mscount, send rights,
    mach_port_peek (needs a trailer buffer: NULL/count 0 is
    KERN_INVALID_VALUE), allocate_qos plain/prealloc, allocate_full,
    bad flavor.
  - c257.timer: ITIMER_REAL arm/get/expiry, VIRTUAL/PROF arm, bad
    which, getitimer NULL, nanosleep bad nsec/negative.
  - c257.vfs: O_DIRECTORY on a file, O_NOFOLLOW/O_SYMLINK, chdir and
    fchdir on file/dir, stat NULL, lstat trailing slash, mkdir EEXIST,
    rmdir file, unlink dir, readlinkat file, readlink loop, futimens
    NOW/OMIT and bad nsec, fsync pipe, FIONREAD pipe/bad fd, revoke
    file/missing, truncate dir, access bad mode, fstatfs, open missing
    dir.
- Host-pinned edges: task_get_special_port(TASK_KERNEL_PORT) and
  thread_get_special_port(THREAD_KERNEL_PORT) return KERN_DENIED(53)
  on the host; setting the host/access/kernel ports is
  KERN_NO_ACCESS(8), the debug control port set is allowed;
  mach_port_set_attributes RECEIVE_STATUS qlimit is
  KERN_INVALID_ARGUMENT(4) for a receive right.
- Guest r1 (00:37, 00:41) FAIL 0/1: probe SIGSEGV at
  task_get_special_port(TASK_KERNEL_PORT, NULL) (guest port get
  succeeds where host is denied, MIG wrote through NULL). The kernel
  policy handovers (kernel port readable, access/debug ports null in
  the guest) are classified known_outoflane. Probe fixed (dropped the
  NULL call, real struct statfs) and refiled.
- Guest r2 00:51/00:52 PASS n=2369 diffs=71/72 all known_outoflane
  (fleet/test-results/C257.md): only the c257.special kernel-policy
  handovers above differ; c257.exc/tstate/portattr/timer/vfs match the
  host.
- Probe-only: no libsystem_kernel source change in this survey.

- Probe tools/tests/C251-probe.c: C246's set unchanged plus 6 c251
  groups (host golden two identical runs sha256 c1da6e43,
  --check-host PASS n=2287).
  - c251.msg: mach_msg_overwrite combined send+receive, receive status
    attributes, MACH_RCV_INTERRUPT by timer, reply port MAKE_SEND_ONCE
    (received right type + mach_msg_destroy), MOVE_RECEIVE in a complex
    message, destroy receive right with a queued message.
  - c251.port: send-right mod_refs +1/over-decrement, extract MOVE_SEND,
    guard/reguard-same/unguard (wrong guard raises EXC_GUARD in the
    kernel: fatal, so not probed), rename onto a dead name and a free
    name, port-set member/status/extract/remove, get_set_status on a
    non-set, destruct with send urefs.
  - c251.vfs: pread/pwrite/ftruncate/lseek negatives, readv/writev 0 and
    negative iov, pipe lseek/fsync/fdatasync/pwrite, fcntl and flock
    cross-process conflicts, rename file<->dir, link EEXIST, symlink
    loop, F_PREALLOCATE/F_NOCACHE/F_RDADVISE.
  - c251.sig: sigaction KILL/STOP, sigsuspend with pending and timer
    signals, child SIGSTOP/SIGCONT/SIGKILL wait statuses,
    sigaltstack default/set/disable.
  - c251.spawn: unknown attr flag, SETSIGMASK/SETSIGDEF/SETSID child
    state, NULL argv, exec directory/missing, posix_spawnp with a slash
    path, file actions dup2 same fd and close twice.
  - c251.thr: helper thread suspend x2 counts/resume, extended policy
    set/get, thread_switch, mach semaphore timedwait timeout/signal/
    destroy.
- Probe-only: no libsystem_kernel source change in this survey
  (swtch_pri dropped from the golden: its boolean return depends on
  runnable higher-priority threads, host-observed 1 and 0 on two runs).
- Guest r1 19:43 FAIL inlane=4: c251.port.rename_busy/rename_free only;
  guest mach_port_rename returns KERN_NAME_EXISTS(46), host MIG_BAD_ID
  (-303). Stub is a MIG pass-through, kernel handover, same class as
  c185.port.rename_busy; classified known_outoflane. r2 19:47 PASS
  n=2287 diffs=60 all known_outoflane (fleet/test-results/C251.md).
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
