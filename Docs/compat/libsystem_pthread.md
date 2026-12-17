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
- tools/tests/C310-probe.c: what C303 left unpinned - attr matrix edges,
  mutex protocol/ownership, rwlock recursion and destroy, cond attrs/timeouts/
  broadcast, once/key guards, key exhaustion, TSD destructor iterations,
  300-deep cleanup split between pop and exit, QoS attr/override/role corners,
  semaphore names and timeouts, fork (atfork traces, TSD at exit vs _exit,
  read lock across fork, pending cancel), the cancellation state machine,
  stack edges, naming/sigmask, misc SPI and the next dlsym tranche.
- tools/tests/C315-probe.c: the breadth-14 layer - attr create-time FIFO
  effects and the QoS set/get matrix, mutex static initializers, prioceiling
  under lock and cross-thread, process-shared mutex/rwlock/cond handshakes
  across fork, cond relative-timeout matrix (sub-forked: a negative tv_sec
  blocks the host), signal-interrupted timedwait, three-waiter broadcast,
  key exhaustion and destructor chains, 1000-deep cleanup, cleanup re-entry,
  cancel during cleanup, QoS main class, role setters from a worker, override
  on main/zombie and out-of-order end, semaphore 63/255-char names, double
  close, value reuse, fork inheritance, posix_spawn/exec from threads, atfork
  lock trace (shared memory, parent and child separately), the cancellation
  point matrix (mutex/cond/sem/read/nanosleep) with join$NOCANCEL and
  join contrast, stack containment intro and frame decode, custom stack,
  getname buffer sizes, UTF-8 names, sigwait with an empty set, pthread_kill
  on a zombie, cpu_number, self_is_exiting in a cleanup handler, concurrency,
  cwd SPI, mach-thread mapping and dlsym tranche 9.

- tools/tests/C328-probe.c: the breadth-16 layer on top of C324 - attr
  sched/stack/guard corners, mutex ceiling/policy/owner-death, cond and
  rwlock wait edges, once recursion and static keys, cleanup depth and fork
  inheritance, QoS override/role corners, named-semaphore matrix,
  fork/exec inheritance of once/cancel/TSD, cancellation state machine,
  stack size/guard, naming/sigmask, misc SPI and dlsym tranche 10.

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

## Pinned facts (C310 host golden)
- attr: PTHREAD_STACK_MIN 16384, PTHREAD_KEYS_MAX 512,
  PTHREAD_DESTRUCTOR_ITERATIONS 4; defaults detach 1, inherit 2, scope 1,
  policy 1, param 31, stacksize 524288, guardsize 0. setdetachstate(42),
  setinheritsched(7), setscope(9), setschedpolicy(99), setstacksize below min
  or non-page-multiple, setguardsize(1) are all EINVAL and keep the old value;
  setscope(PROCESS) is 45 (ENOTSUP). setparam(99) is accepted.
  setstackaddr(mbuf) does not make getstack return mbuf (deprecated no-op);
  setstack(mbuf, 32K) round-trips.
- mutex: defaults type 0, protocol 0, policy 3, pshared 2, prio 0;
  setprotocol(77)/setpolicy(99)/setpshared(3) are EINVAL and keep the old
  value; prioceiling 64 accepted, set 15 returns old 64. trylock of a held
  NORMAL mutex from another thread is 16; unlock by a non-owner is 0; extra
  unlock 0; destroy twice 22; destroy while locked 16. ERRORCHECK: relock 11,
  self trylock 16, worker unlock 1 (EPERM), extra unlock 1. RECURSIVE: relock
  twice ok, 4th unlock 1.
- rwlock: pshared default 2; 3 read locks ok; tryrdlock/trywrlock while the
  same thread holds the write lock are 11 (EDEADLK); destroy twice 22;
  with a reader holding, trywrlock is 16, rdlock succeeds, destroy is 16.
- cond: pshared default 2; pthread_condattr_setclock/getclock are not
  exported; timedwait with a past timespec (mutex held) is 60, tv_nsec 1e9
  and relative 1e9 are 22; broadcast woke 2 waiters.
- once/key: once runs once across 5 threads; setspecific on key 100000 is
  22; delete twice 22; pthread_key_init_np on a dynamic key is 22.
- TSD: a destructor that re-arms its key runs 4 iterations; key exhaustion
  ends with 35 (EAGAIN), not exactly PTHREAD_KEYS_MAX because keys are in use.
- cleanup: 300-deep push, pop(1) on the way out runs LIFO 300..1; a worker
  that pthread_exits after pop(0) for all but 50 runs exactly those 50.
- QoS: classes UI 33, UI_INIT 25, DEFAULT 21, UTILITY 17, BG 9,
  UNSPECIFIED 0; attr default 0/0; positive relative priority reads back 0,
  -15 reads back -15; the attr setters accept an invalid class 2 and it
  reads back as 0. Nested overrides on another thread report the base class.
  Double pthread_override_qos_class_end_np crashes (SIGTRAP, case status
  133) - a deliberate pin. Role setters all return 0. max_parallelism is
  > 0 but core-count dependent (10/4 on the host, 1 on a 1-vCPU guest).
- sem: the name limit is 30 chars (31+ is ENAMETOOLONG 63); names without a
  leading slash and with an embedded slash are accepted on macOS; trywait on
  an empty sem is EAGAIN 35; two sem_open of one name can return different
  pointers; reopen after unlink is ENOENT 2, unlink twice ENOENT.
- fork: atfork prepare handlers run in reverse registration order, child and
  parent handlers forward; a fork child resets a pending cancel (testcancel
  survives, old state 0); a read lock inherited by the child makes trywrlock
  16 and unlock 0.
- cancel: a disabled thread canceled while waiting is canceled at join with
  its cleanup run; after re-enable, testcancel does not complete the pending
  cancel (tc_done 0); sem_wait and read are cancel points with cleanup
  (1 hit); cond_wait cancel leaves the mutex held; a canceled joiner is
  PTHREAD_CANCELED and the victim still joins; pthread_exit(PTHREAD_CANCELED)
  joins as PTHREAD_CANCELED.
- stack: with a min stack, thread_stacksize_np is 28672 (16K page); custom
  stack addr+size is the top and the size; join a detached thread 22, join
  self 11.
- naming: setname 63 ok, 64 is -1, "" and NULL are 0; worker name is empty.
- sigmask: a new thread inherits the mask; SIGKILL cannot be blocked;
  pthread_kill(self, -1) is 22, 0 is 0; sigwait got SIGUSR1 30.
- misc: pthread_fchdir_np(-1) returns 0; main thread np 1 (worker 0), worker
  is not the main thread; from_mach(thread) round-trips; is_threaded_np 0 on
  main; qos_max_parallelism with an invalid class is -1/EINVAL.
- dlsym: of the 51 names in the dg8 tranche only __pthread_workqueue_setkill
  resolves on the host; guest-extra symbols are reported KNOWN.

## Export surface survey (C315)
- Host libsystem_pthread.dylib exports 208 C symbols (nm). The
  CommandLineTools SDK ships no .tbd stub for this dylib, so the host dylib
  is the reference for the export rank.
- The guest dylib exports all 208 host names and 2 more
  (pthread_joiner_wake, pthread_workqueue_has_workerfunction): guest-extra
  symbols are FREEDOM, permitted.

## Pinned facts (C315 host golden)
- attr: EXPLICIT_SCHED + FIFO + priority 47 creates a thread with policy 4
  and priority 47; setguardsize(SIZE_MAX) is EINVAL; setstackaddr(NULL) makes
  getstack return NULL with a positive size. QoS attr with relative priority 1
  reads back class 0 rp 0 for every class (valid or not); with -1 the class
  round-trips and rp is -1.
- mutex: RECURSIVE/ERRORCHECK static initializers behave like their attr
  forms (recursive extra unlock EPERM, ERRORCHECK relock EDEADLK, extra
  unlock EPERM); 50 recursive relocks/unlocks are fine; prioceiling can be
  set while the mutex is locked by self or by another thread; a
  PROCESS_SHARED mutex held by the parent is EBUSY-trylock in the child,
  unlockable there and lockable after.
- rwlock: a PROCESS_SHARED read lock held by the parent is EBUSY-trywrlock in
  the child, but the child rdlock/unlock succeed; 10-deep read recursion.
- cond: relative timedwait {0,0} and 1 ms are ETIMEDOUT, nsec 1e9 and -1 are
  EINVAL, and a negative tv_sec blocks (killed after 1 s); a SIGALRM during an
  absolute timedwait returns 0, not EINTR; broadcast woke all 3 waiters; a
  PROCESS_SHARED cond timedwait in a fork child is ETIMEDOUT;
  signal_thread_np on an exited thread is 0.
- once/key: a once function that calls another once runs both; deleted key
  ids are reused; exhaustion ends in EAGAIN; a destructor chain A->B->A runs
  the destructor 4 times for each key.
- cleanup: 1001 handlers at recursion depth 1000 run LIFO on pop(1); pop(0)
  runs none; a handler that pushes and pops another runs 2 total; pthread_exit
  runs the chain; a cancel delivered by testcancel inside a handler runs 3.
- QoS: main is class 33, a worker defaults to 21, qos_class_main() equals the
  main thread's class; an override started on main from a worker succeeds and
  ends 0; all four role setters from a worker return 0; max_parallelism is
  positive for every class; an UNSPECIFIED override on self is NULL;
  out-of-order override end returns 0; set_qos_class_np on a zombie is EPERM
  and an override on it is NULL.
- sem: 63- and 255-char names are ENAMETOOLONG; the second sem_close is -1;
  10 posts then 10 waits all succeed and the 11th trywait is EAGAIN; after
  unlink the open handle still works and a reopen is ENOENT, a fresh create
  starts at 0; O_EXCL without O_CREAT is ENOENT; mode 0 works; unlink of a
  missing name is ENOENT.
- fork: the parent sees atfork prepare then parent, the child sees prepare
  then child; the child handler finds the mutex still held (trylock EBUSY) and
  unlocks it; posix_spawn from a thread exits 7, exec from a thread exits 5;
  __is_threaded is 0 in a fork child and 1 in the parent (same as
  pthread_is_threaded_np).
- cancel: mutex_lock is not a cancel point (the victim is not canceled);
  cond_wait, sem_wait, read and nanosleep are (canceled, cleanup ran); a
  deferred cancel of a thread with no cancel point stays pending and the
  thread is not canceled; an async cancel of a thread looping in usleep is
  delivered with cleanup; pthread_join$NOCANCEL returns 0 for a joiner with a
  pending cancel (joiner not canceled, victim joined, second join ESRCH),
  while a plain join is canceled at the join point.
- stack: the main stack contains its top and whole range, not below it or
  heap memory; frame decode yields non-zero next frame and return address at
  3 depths; a custom 8-page mmap stack is used exactly; stack introspection on
  a zombie works.
- naming: getname with size 0 and 1 return 0, size 2 yields "a"; UTF-8
  names round-trip; a worker's name is empty.
- sigmask: sigwait with an empty set is EINVAL; a process-directed SIGUSR1 is
  consumed by sigwait (30); pthread_kill on a zombie is ESRCH.
- misc: cpu_number is in range; self_is_exiting is 0 normally and 1 inside a
  pthread_exit cleanup handler; concurrency defaults >= 0, set 3 reads 3, -2
  is EINVAL; chdir_np("") is -1/ENOENT, fchdir_np on a dir fd is 0; a zombie's
  mach thread port is valid and maps back to it, its threadid is > 0;
  cpu_number(NULL) is EINVAL.
- dlsym tranche 9: every listed host name resolves (48 names, from
  _pthread_atfork_prepare through __unix_conforming).

## Pinned facts (C324 host golden)
- mutex: after the owner thread dies a NORMAL mutex stays locked (child
  trylock EBUSY 16, unlock 0) and an ERRORCHECK one can only be unlocked by
  its owner (child unlock EPERM 1, trylock EBUSY, destroy EBUSY); a RECURSIVE
  mutex held by the parent is EBUSY-trylock in the child but destroyable there
  after the parent joins; setpolicy accepts (OTHER,1) and (FIFO,3) but not
  (OTHER,3), (FIFO,1), (RR,3) or 99 (EINVAL), and getpolicy always reads
  OTHER; PRIO_INHERIT reads back with ceiling 1; legacy mode: relock EDEADLK
  11, extra unlock EPERM, non-owner unlock EPERM.
- cond: pshared accepts 1/2 only (99 and -1 EINVAL, get keeps the old);
  destroy with a waiter is 0, then signal and a second destroy are EINVAL;
  relative timedwait with a NULL timeout is EINVAL; signal_thread_np on
  another cond's waiter leaves it waiting until broadcast; an ERRORCHECK
  mutex wait works and destroys cleanly.
- rwlock: same pshared matrix; destroy with a blocked writer is 0; 100 nested
  read locks and unlocks.
- $NOCANCEL: cond wait and timedwait ignore a pending cancel and return 0
  with no cleanup (the plain wait is canceled), while sigwait$NOCANCEL IS
  canceled.
- QoS: an attr QoS USER_INTERACTIVE thread runs as 25; on a worker
  set_qos_class_self_np sets UTILITY 17 then BACKGROUND 9 (rp -5), an invalid
  class 99 is EINVAL and keeps the old; all four role setters on main return
  0.
- stack: the main stack contains itself, is <= rlimit and not heap; a min
  stack size thread works; a custom 8-page stack with guard is used exactly
  (131072); zombie introspection works.
- naming/sigmask: a zombie's name is empty and settable; names truncate to
  size-1; pthread_sigmask with a bad how returns 0/errno 0; a blocked
  SIGUSR1 is reported; pending signals are consumed in numeric order (30 then
  31); sigwait with SIGKILL in the set still returns the pending SIGUSR1.
- spawn/exec: posix_spawn inherits the mask by default and SETSIGMASK sets
  it; an ignored SIGUSR1 stays ignored and SETSIGDEF restores the default
  (killed 158); fork+exec inherits a blocked mask.
- cancel: a cancel pending at pthread_exit is not acted on (exit value
  returned), self-cancel at return neither, async self-cancel is not
  delivered immediately (reached=1, no cleanup), sigwait is a cancel point,
  a cancel during a once function is acted on by the next testcancel,
  setcancelstate returns the old state.
- cleanup: at exit cleanup handlers run before TSD destructors (3 then 7);
  pop(0) runs no handler and the pending cancel is delivered by testcancel;
  pthread_exit inside a cleanup handler crashes (pinned).
- detach: detaching twice is EINVAL 22, detach self is 0, joining a detached
  thread is EINVAL, detach after join is ESRCH 3.
- misc: main_threaded is 0 before any thread, main_np is 1, the mach thread
  port equals mach_thread_self(); schedparam get/set round-trips (main prio
  31 then 20, policy 1).

## Pinned facts (C328 host golden)
- attr: defaults inherit 1, scope 1, policy 1, param 31, QoS 0/0;
  setstacksize(PTHREAD_STACK_MIN 16384) ok, min-1 is EINVAL (old kept);
  guardsize 16385 is EINVAL (reads back 16384), 16384 round-trips;
  setstack(NULL, 32768) reads back NULL/32768; join of a detached-created
  thread is EINVAL 22; a SCHED_OTHER attr with priority 47 creates policy 1
  prio 47; an RR attr reads back 2.
- mutex: attr prioceiling accepts 0/20/63/64/99/-1; a PRIO_PROTECT mutex
  reads 20, set while locked returns old 20 and reads 30; a PRIO_INHERIT
  mutex reads 0, set returns old 0 and reads 30. policy_np accepts (1,2) and
  (3,1) only of the probed pairs; getpolicy reads the last accepted value.
  A RECURSIVE mutex held by a dead owner: trylock EBUSY, unlock EPERM,
  destroy EBUSY. Legacy mode: init/lock/unlock/destroy ok, a NORMAL relock
  deadlocks (case killed by alarm, status 142).
- cond: relative timedwait 1 ms is ETIMEDOUT; signal_thread_np on self is
  0; signal on another cond leaves its waiter blocked, its own wakes it; a
  canceled cond waiter is PTHREAD_CANCELED and its mutex stays locked
  (destroy EBUSY); a RECURSIVE mutex timedwait is ETIMEDOUT and trylock then
  succeeds; cond_wait with a NULL mutex crashes (status 139, pinned).
- rwlock: trywrlock on a fresh rwlock succeeds then unlock/destroy 0;
  a second destroy is EINVAL; tryrdlock and trywrlock while another thread
  holds the write lock are both EBUSY; a fork child with the parent's read
  lock held gets trywrlock EBUSY and unlock 0.
- once/key: once runs once. Recursive once is UB and crashes on both sides
  (host SIGKILL, guest SIGTRAP; pinned as crashed=1, not the signal).
  pthread_key_init_np on key 0 is EINVAL and setspecific(0) is EINVAL;
  two-key destructors at thread exit run kb (created first) then ka.
- cleanup: pop(2) runs 2 handlers LIFO; 1500-deep push/pop recursion runs
  1501; a fork child's pthread_exit and _exit both exit 0 and do not run
  the parent thread's handler.
- QoS: a plain worker is class 21; nested overrides on a blocked worker
  return tokens and end 0, and get during them reports the base 21; an
  UNSPECIFIED override on self is NULL; set_qos_class_self_np(DEFAULT, -7)
  reads back 21/-7, UNSPECIFIED is EINVAL; max_parallelism is > 0; an
  override on an exited thread is NULL; get_qos_class on a zombie crashes
  (status 139, pinned).
- sem: a 30-char name works, 31 is ENAMETOOLONG 63; reopen shares the value;
  a fork child can post and the parent wait; after unlink the open handle
  still posts/takes; sem_wait with an SA_RESTART alarm handler is interrupted
  (-1, one alarm).
- fork: once state is inherited (the child does not rerun it); the child's
  cancel type/state read back as the defaults 0/0, not the parent's
  async/disabled; TSD values are inherited and their destructors run at the
  child's exit() and pthread_exit.
- cancel: a canceled rwlock reader is not canceled; an async self-cancel in
  a usleep loop is not delivered before the alarm kills it (142); a canceled
  sem waiter is PTHREAD_CANCELED with cleanup run; type/state exchanges
  return the old values.
- stack: guardsize 16385 EINVAL; a 32K stack with the default guard reports
  45056; a min stack thread works; a custom 64K mmap stack is used exactly;
  a misaligned stack and a zero size are EINVAL; contains_np is true for a
  local, false for NULL; the main stack has a positive size and a page-aligned
  non-NULL top.
- naming/sigmask: pthread_kill(self, 0) is 0; a sigwait thread receives a
  blocked signal; mask block/query/unblock round-trip; a worker name is
  inherited by a fork child; set/get of self and main names work.
- misc: __is_threaded is 0 before any thread and equals the variable after
  create; __unix_conforming is 1; cthread_yield resolves; posix_spawnattr
  QoS set 17 then get 17 with the relative priority left at -99;
  pthread_equal(self, self) and (main, main) are 1.
- dlsym tranche 10: all 29 listed host names resolve (_pthread_start,
  workqueue override/addthreads/init variants, posix_spawnattr QoS, ...).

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
- C310: 635 checks, 0 diffs, no library change (warm PASS run by BULKTEST2
  in fleet/test-results/C310.md; r1's 3 diffs were CPU-count-dependent
  parallelism counts, now pinned as > 0). Facts above are from the C310 host
  golden 40025d42.
- C315: 438 checks, 0 diffs, no library change (warm PASS run by BULKTEST3
  in fleet/test-results/C315.md; r1's single diff ms9.exiting_in_handler
  was the stale baseline dylib with the pthread_self_is_exiting_np stub, not
  a source bug - the request overlays the current dylib bbb2f2e0). Facts
  above are from the C315 host golden 7f3d78ac.
- C324: 233 checks, 0 diffs (warm PASS run by BULKTEST3 in
  fleet/test-results/C324.md). r1 had 3 diffs: nx10.1/nx10.2 showed
  $NOCANCEL cond wait/timedwait being canceled; fixed in pthread_cond.c by
  testing for cancellation after cvwait only when the conformance is
  PTHREAD_CONFORM_UNIX03_CANCELABLE (NOCANCEL is 1, not CANCELABLE), and
  cl10 pinned the crash signal of pthread_exit in a cleanup handler, now
  pinned as a crash (forked subcase) instead of an exact signal. Dylib
  323551d3 promoted to sysroot-arm64. Facts above are from the C324 host
  golden 12ae1b63.
- C328: 340 checks, 0 diffs, no library change (warm PASS run by
  BULKTEST3 in fleet/test-results/C328.md; host golden aa5576a3, guest
  probe d4166d44). Recursive pthread_once is pinned as a crash, not as an
  exact signal (host SIGKILL vs guest SIGTRAP). Facts above are from the
  C328 host golden.
