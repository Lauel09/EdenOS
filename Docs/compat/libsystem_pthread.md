# libsystem_pthread

Rolling record for the libsystem_pthread breadth lanes (C161, C163, C166, C262,
C264). Per-lane detail lives in the lane reports; this file keeps the pinned
facts.

## Probes
- tools/tests/C161-probe.c, C163-probe.c, C166-probe.c: fork-per-case
  host-vs-guest differential surveys, each with its committed host golden.
- tools/tests/C262-probe.c: the families left unpinned - per-thread cwd,
  stack containment, main-thread identity, static key init, on-thread QoS,
  self hints, attr inherit/scope/policy/guard/stack/cpupercent, mutex
  policy/recursive/prioceiling/protect, rwlock unlock/trylock, cond absolute
  and relative timeouts, TSD edges, TLS destructor iterations, naming, thread
  ids, stack facts, lifecycle before/after join.
- tools/tests/C264-probe.c: once under contention, cleanup ordering and
  delivery, cancellation edges (pending while disabled, self, cond, sleep,
  read, write, join), sched params/policies, thread affinity and extended
  policy, QoS attr/on-thread/override, semaphores, fork from a thread,
  fork with a mutex held, exec, create after fork, stack size/guard/custom
  stack edges, key delete while set, mutex/rwlock/cond attr and destroy
  edges, cond signal_thread_np, naming, kill and sigmask, symbol gaps.
- tools/tests/C275-probe.c: atfork ordering (prepare reverse, parent/child
  forward, fork from a thread), mutex type matrix and attr getters, rwlock
  reader/writer edges, cond broadcast/signal/signal_thread/relative
  timeouts, once completion, key exhaustion and multi-key destructors,
  cleanup pop ordering, QoS class matrix and nested overrides, named
  semaphores, fork with a mutex held by another thread, TSD destructor at
  fork-child exit, cancellation corners (blocked rwlock reader, pending
  cancel with cleanup, joined thread), stack introspection, thread naming
  and signal masks, dlsym table.
- tools/tests/C291-probe.c: what C286 left unpinned - attr/cond/mutex/rwlock/
  once/key/cleanup edges, the QoS override matrix, semaphore edges, fork/exec,
  cancellation corners, stack guard pages, naming/sigmask, misc SPI, dlsym.
- tools/tests/C299-probe.c: what C291 left unpinned - attr sched policy/param
  and stack defaults, mutex protocol/policy attrs, rwlock pshared/held edges,
  cond clock edges, once/key guards, 64-deep cleanup on pop and pthread_exit,
  QoS override on other threads, semaphore wait/timeout matrix, fork/exec
  inheritance, cancellation state machine and cancel points, thread stack
  sizes, naming/signal masks, misc SPI, remaining dlsym surface.
- tools/tests/C303-probe.c: what C299 left unpinned - attr set/get matrices
  and create-time effects, mutex protocol corners and cross-thread ownership,
  rwlock recursion/fork/unlock edges, cond invalid timespecs and foreign-mutex
  errors, once/key guard corners, 200-deep cleanup on pop and exit, nested
  QoS overrides and role setters, semaphore O_EXCL/getvalue/EOVERFLOW/EINTR/
  fork, fork children (rwlock held, pthread_exit, new thread, atfork,
  POSIX_SPAWN_SETEXEC, pending cancel), cancellation state machine (self,
  disabled, async, suspended, exit), stack size/guard/join edges, naming and
  signal masks, misc SPI and the next dlsym tranche.

## Pinned facts (C262 host golden)
- pthread_getname_np(main) is empty; setname with a >63 char name fails and
  keeps the old name; getname with a 2-byte buffer returns 0.
- pthread_key_init_np rejects dynamically created keys (EINVAL): it is the
  static-key API only.
- TLS destructors run 4 iterations (PTHREAD_DESTRUCTOR_ITERATIONS).
- attr defaults: inherit INHERIT_SCHED, scope SYSTEM; scope PROCESS is
  ENOTSUP; setstacksize(0) is EINVAL; guardsize is returned as set.
- rwlock: trywrlock with a read lock held is EBUSY; tryrdlock/trywrlock with
  the write lock held is EDEADLK; an extra unlock returns 0.
- mutex: over-unlock of a recursive mutex is EPERM; prioceiling set/get works
  on a plain and on a PRIO_PROTECT mutex.
- cond: past absolute timeout is ETIMEDOUT, tv_nsec 1e9 is EINVAL, past
  relative timeout is ETIMEDOUT; timedwait with the mutex not held is
  undefined (kept in its own isolated case).
- attr QoS setters accept invalid class / relative priority on the host and
  report the error at create time; detachstate rejects an invalid value.

## Pinned facts (C264 host golden)
- fork from a worker thread: the child's pthread_main_np() is 0 and
  pthread_self() != pthread_main_thread_np(); fork from the main thread keeps
  main_np 1 (C166). A mutex held by the forking thread is still held in the
  child (trylock EBUSY).
- pending cancel while disabled is delivered at the next cancellation point
  after re-enable (testcancel), not by setcancelstate(ENABLE).
- cancel at cond_wait: the handler runs with the mutex held (trylock EBUSY),
  and the mutex stays locked after join (destroy EBUSY). read, write, sleep
  and join are cancel points whose handlers run; a canceled joiner leaves the
  victim joinable by main.
- QoS override start returns a token and end returns 0, but
  pthread_get_qos_class_np reports the base class during the override and the
  attr class after it.
- thread affinity policy set/get returns 46 (KERN_NOT_SUPPORTED here) with
  tag 0; the extended policy round-trips timeshare.
- sem_init is ENOSYS on the host (macOS has no unnamed POSIX semaphores);
  sem_trywait on an uninitialized sem is EINVAL.
- pthread_setconcurrency(2) then get returns 2.
- setstacksize(65537) is EINVAL (keeps the old size); guardsize 1 is EINVAL;
  guardsize 4096 reads back as 16384; guard larger than the stack is accepted
  at create; a 128K stack with a 4K guard reports 143360 from
  get_stacksize_np. A misaligned attr stack is EINVAL; a custom stack is used
  as given (stackaddr == base + size).
- pthread_setname_np(NULL) returns 0; pthread_getname_np(NULL buffer) crashes
  (kept in its own isolated case).
- pthread_kill with an invalid signal is EINVAL; a blocked SIGUSR1 sent with
  pthread_kill stays pending and sigwait consumes it.
- key delete while another thread holds a value: the destructor does not run
  at that thread's exit; a second key delete is EINVAL.
- mutex: ERRORCHECK double lock is EDEADLK, non-owner unlock EPERM, destroy
  locked EBUSY, second destroy EINVAL; attr prioceiling 99 and pshared 2 are
  accepted (no attr-level range check). PROCESS_SHARED mutex is EBUSY in a
  fork child while the parent holds it.
- rwlock: destroy while read/write locked is EBUSY; attr pshared 2 is
  accepted; pshared round-trips 1.

## Pinned facts (C275 host golden)
- atfork: prepare handlers run in reverse registration order, parent and
  child handlers in registration order; atfork(NULL,NULL,NULL) is accepted;
  a fork from a worker thread runs the prepare handlers on that thread.
- mutex: NORMAL self-trylock EBUSY; RECURSIVE owner trylock succeeds;
  ERRORCHECK self-trylock EBUSY; non-owner unlock of an ERRORCHECK mutex is
  EINVAL; an invalid attr type is EINVAL and keeps the old type.
- mutexattr defaults: type NORMAL, protocol PRIO_NONE, pshared 2 (Darwin's
  PROCESS_PRIVATE), prioceiling 0, policy FIRSTFIT_NP; PRIO_INHERIT/PROTECT
  round-trip, setprioceiling(-1) is accepted, pshared 42 and policy 99 are
  EINVAL.
- rwlock: two rdlock from one thread succeed, tryrdlock while read-held
  succeeds, trywrlock while read-held is EBUSY, a third unlock of an
  unlocked rwlock is 0, a second destroy is EINVAL.
- cond: attr pshared default 2; broadcast wakes both waiters, signal wakes
  exactly one, signal_thread_np wakes the named thread; a relative wait with
  a past timeout is ETIMEDOUT.
- once: a second pthread_once with a different function does not call it.
- keys: deleting a key with a value set does not run its destructor; a
  destructor that sets another key gets that destructor run in the same exit
  sequence; key exhaustion ends in EAGAIN.
- cleanup: pop(1) runs the handler, nested handlers run LIFO; a pending
  cancel is not delivered by pop(1) or by re-enabling, only at the next
  cancel point; main-thread pthread_exit runs its handlers while other
  threads continue.
- QoS: attr round-trips every class with its relative priority; an invalid
  class in the attr setter returns 0 and the previous class no longer reads
  back; set_qos_class on the main thread is EPERM, invalid class/relative
  priority EINVAL; nested overrides are allowed and get_qos_class reports
  the base class during one.
- named semaphores: open/create, post, trywait (EAGAIN when empty),
  close/unlink, reopen ENOENT; sem_getvalue returns -1 here.
- fork: a mutex held by another thread stays locked in the child (trylock
  EBUSY); TSD destructors do not run at _exit in a fork child.
- cancel: pthread_cancel on a joined thread is ESRCH; a thread blocked in
  rwlock_rdlock is not canceled (the cancel stays pending, it completes
  normally).
- stack: default guard is a page multiple, a PTHREAD_STACK_MIN thread runs,
  current_stack_contains_np is true for a local and false for heap memory.
- naming/mask: a 63-char name is accepted and 64 chars rejected; another
  thread's name is readable; sigmask block/pending/sigwait round-trip, an
  invalid how is EINVAL; pthread_threadid_np(NULL) equals the self id and
  from_mach_thread_np(mach_thread_np(self)) is self.

## Pinned facts (C291 host golden)
- attr: detachstate round-trips only 0/1, 2 is accepted and -1 is EINVAL
  (the old value stays); inherit_set of an explicit value and 7 are EINVAL;
  scope 0 is EINVAL; QoS relative priority >0 for UTILITY/BACKGROUND/DEFAULT
  reads back as class 0 rel 0 (only <=0 round-trips).
- setstackaddr then getstack returns a different address (8 pages above the
  set one) and the same size; setstacksize(0) is EINVAL; setstack(NULL)
  resets the stack size to 65536.
- rwlock: pthread_rwlock_timedrdlock/timedwrlock are not exported (dlsym
  NULL); tryrdlock while another thread holds the write lock is EBUSY, but
  EDEADLK when the same thread holds it.
- pthread_set_qos_class_np(self) is EPERM on the main thread; the main
  thread's class is 33 (USER_INTERACTIVE).
- sem_open accepts a name without a leading slash.
- fork: in the child, tryrdlock succeeds while the parent holds a read lock.
- sched_get_priority_min/max accept policy 99 and return 15/47.
- dlsym: pthread_jit_write_with_callback_np resolves in the guest but not on
  the host, although the host dylib exports it (nm) and the SDK .tbd lists it;
  a guest-extra symbol is permitted (FREEDOM), a host-has/guest-lacks one is
  still a probe failure.

## Pinned facts (C299 host golden)
- arm64-host (16K page) pins: attr guard default 16384, set 32768 reads back
  32768, guard 1 and SIZE_MAX are EINVAL; a fresh attr getstack is NULL/524288;
  default thread stack 536576; 128K stack + 2p guard reports 143360; a
  PTHREAD_STACK_MIN thread's stack top is not page aligned.
- attr: default sched policy 1 (SCHED_OTHER) priority 31, inherit 1; FIFO
  reads back 4, RR 2; policy 99 is EINVAL (old kept); priority 47 and -5
  round-trip; explicit inherit reads 2; setstacksize 1 and SIZE_MAX are EINVAL.
- mutex: PRIO_PROTECT init works unprivileged, getprioceiling 20,
  setprioceiling while locked returns old 20 and reads 30; PRIO_INHERIT locks;
  protocol 99 EINVAL (old kept); attr policy default 3 (FAIRSHARE), 1
  round-trips, 99 EINVAL.
- rwlock: pshared 99 and -1 are EINVAL (stays 2); timed/rel-timed lock are not
  exported; trywrlock while another thread holds a read lock is EBUSY,
  tryrdlock succeeds.
- cond: pshared 99 EINVAL; condattr_setclock and monotonic timedwait are not
  exported; signal_thread_np on a live thread that is not waiting is 0.
- once/key: a fork child runs a once the parent has not run, parent state is
  untouched; deleting an unset key runs no destructor; setspecific(NULL) at
  thread exit runs no destructor.
- cleanup: 64 handlers run LIFO in the same order on pop(1) and on
  pthread_exit from a worker.
- QoS: attr class 99 is accepted and reads back 0,0; set_qos_class_np on
  another thread is EPERM (1), get on it is 0; override on another thread
  returns a token and end 0; override self with UNSPECIFIED returns NULL.
- sem: sem_timedwait not exported; reopening an existing name (no O_CREAT)
  shares the value; a 64-char name is ENAMETOOLONG; unlink twice is ENOENT.
  Host quirk not reproduced by the guest and outside this library: sem_open("")
  and sem_open("/") return a live default handle on macOS (errno 0), the guest
  returns ENOENT.
- fork: the child inherits the signal mask; a mutex held by a worker is EBUSY
  in the child and unlock there is 0; exec after fork works; posix_spawnp does
  PATH lookup; atfork handlers registered in a fork child run in the
  grandchild (prepare A, child C, parent B); pthread_is_threaded_np() in a fork
  child is 0.
- cancel: sem_wait and cond_timedwait are cancel points (canceled, handler
  ran; the cond mutex stays held); rwlock_wrlock is not (not canceled, the
  write lock stays held, destroy EBUSY); type/state exchanges deferred/async
  and enabled/disabled.
- naming: 63 chars round-trip, 64 is rejected (-1); getname truncates to
  size-1; pthread_kill on a joined thread is ESRCH (3).
- misc: setconcurrency(4) then get 4, -1 is EINVAL; create_suspended_np +
  thread_resume + join works; _pthread_mutex_enable_legacy_mode exists and
  locks; __pthread_self is not exported; __is_threaded and __unix_conforming
  are.

## Pinned facts (C303 host golden)
- attr: setdetachstate(2) is accepted and reads back 2; setscope(PROCESS) is
  45 (ENOTSUP, scope stays 1); guardsize 0 round-trips; setcpupercent_np(10,0)
  and (-1,0) are EINVAL; workinterval on a send right returns 0,
  MACH_PORT_NULL is EINVAL. QoS attr class + positive relative priority reads
  back 0/0, a negative one keeps class 17 with rp -3.
- mutex: getprioceiling on a plain mutex is 0, on PRIO_PROTECT 20;
  setprioceiling on a plain mutex returns old 0; worker trylock of a held
  NORMAL and of an ERRORCHECK mutex is 16 (EBUSY); setpshared(0) is EINVAL
  (stays 2); recursive mutex relocks and destroys fine.
- rwlock: pshared 1 round-trips and locks read/write; after fork with the
  parent holding the write lock the child's tryrdlock is EBUSY and its unlock
  is 0; unlock by a non-owner thread is 22 (EINVAL).
- cond: timedwait with a zero timespec and the mutex not held returns 60
  (ETIMEDOUT); tv_nsec -1 and relative 1e9 are EINVAL; signal/broadcast with
  no waiters are 0.
- once/key: once under three threads runs once; key_create with a NULL
  destructor is accepted (get returns NULL); setspecific on an invalid key is
  EINVAL; key delete twice is EINVAL.
- cleanup: 200 handlers run LIFO on pop(1) and on worker pthread_exit; a
  cancel arriving during that cleanup runs 2 more (202 total).
- sem: O_EXCL on an existing name is EEXIST; sem_getvalue is -1 here; a wait
  interrupted by alarm is -1/EINTR; a fork child can post and wait on an
  inherited semaphore; reopen after unlink is ENOENT.
- fork: a write lock held by the parent is EBUSY-tryrdlock in the child and
  unlockable there; a fork child can create and join a thread; atfork(NULL,
  NULL, NULL) in a fork child is 0; posix_spawn with POSIX_SPAWN_SETEXEC
  replaces the child.
- cancel: async cancel while waiting on a semaphore runs the cleanup handler
  and reports canceled; a suspended thread's cancel completes after resume
  and is not reported canceled; a disabled thread's pending cancel is not
  delivered by re-enable; settype(99)/setstate(99) are EINVAL and leave the
  old value as -1.
- stack: setstacksize(20000) is EINVAL yet create still succeeds and
  get_stacksize_np reports 536576; a 2-page guard with a 2-page stack is
  accepted; a custom stack is used with addr+size as its top.
- QoS: nested overrides on self report the base class while active; the role
  setters (fixedpriority, timeshare, alternate cluster/amx) return 0;
  pthread_override_qos_class_end_np(NULL) crashes (pinned as
  case.qos_endnull6.status=139).
- dlsym: 39 names resolve on the host, 2 do not.

## Results
- C166: 1012 checks, 0 diffs, no library change.
- C262: 246 checks, 0 diffs, no library change (r1 195 checks and r2 246
  checks both PASS warm in fleet/test-results/C262.md).
- C264: r1 352 checks PASS warm with 1 address-alignment diff (fixed in the
  probe); r2 368 checks PASS warm, 0 diffs, no library change. Facts above
  are from the C264 host golden.
- C275: 401 checks, 0 diffs, no library change (r1 PASS warm in
  fleet/test-results/C275.md). Facts above are from the C275 host golden.
- C291: 427 checks, 0 diffs after classifying guest-extra dlsym symbols as
  KNOWN (probe change only), no library change (r1 PASS warm in
  fleet/test-results/C291.md). Facts above are from the C291 host golden.
- C299: 362 checks, 0 diffs, no library change (r2 and r3 PASS warm in
  fleet/test-results/C299.md; r1 had one sem_open("") diff outside this
  library, probe changed). Facts above are from the C299 host golden
  7e049fc14e0d.
- C303: 511 checks, 0 diffs, no library change (two warm PASS runs by
  BULKTEST2 and BULKTEST in fleet/test-results/C303.md; r1's 7 diffs were
  probe flaws - a qo6 worker print race and an ms6 cwd assumption). Facts
  above are from the C303 host golden dbb51c41.
