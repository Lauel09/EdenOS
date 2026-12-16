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
- tools/tests/C280-probe.c: breadth 8 over what C275 left unpinned - pthread
  layout offsets, attr edges, cond/mutex/rwlock/once/key/cleanup edges,
  pthread_self_is_exiting_np, QoS override matrix, max parallelism, named
  semaphore edges, fork+exec and posix_spawn atfork, fork state, cancel
  corners, stack/guard bounds, naming/sigmask, dlsym surface, misc SPI.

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

## Pinned facts (C280 host golden)
- pthread_layout_offsets: version 1, tsd_base_offset 224,
  tsd_base_addr_offset 0, tsd_entry_size 8.
- pthread_self_is_exiting_np: 0 outside exit; 1 in exit cleanup, in cancel
  cleanup and in TSD destructors (guest was a 0 stub; fixed).
- attr: an invalid detach/inherit/policy value is EINVAL and keeps the old
  value; scope PROCESS is ENOTSUP(45) and keeps SYSTEM; guard 0 reads 0 and
  a page reads 16384; stacksize 0 is EINVAL; QoS setter UNSPECIFIED/UTILITY
  is EINVAL (the non-attr QoS setter accepts UNSPECIFIED, BACKGROUND
  round-trips class 9 rel -5).
- cond: timedwait nsec < 0 or >= 1e9 is EINVAL; a 0 relative wait is
  ETIMEDOUT; condattr setpshared(PROCESS_PRIVATE) is EINVAL.
- mutex: attr settype 5/-1 and protocol 99 are EINVAL and keep the old
  value; PRIO_INHERIT round-trips; setprioceiling works on a plain mutex
  and is EINVAL on a static one.
- rwlock: with the write lock held by self, trywrlock and tryrdlock are
  EDEADLK; relocking a destroyed rwlock is EINVAL.
- once: the function ran exactly once across threads.
- key: get returns the set value; set after delete is EINVAL, get after
  delete is NULL.
- QoS override: start returns a token for every class and get_qos_class
  reports the base class during it; set_qos_class on another thread returns
  1 and leaves it at UTILITY.
- fork: pthread_is_threaded_np is 1 after creating a thread, 0 in the fork
  child, whose pthread_main_np is 1; posix_spawn does not run atfork
  handlers while fork+exec do.
- cancel: sem_wait and cond_wait handlers run and the threads report
  canceled; a blocked rwlock writer is not canceled (cleanup 0) and
  completes normally.
- stack: for a created thread current_stack_contains_np is true at bottom
  and bottom+1, false at top, top+1, below the bottom and for the whole
  range; for the main thread true for self, false above the top.
- naming/mask: getname and kill on a joined thread are ESRCH; sigmask with
  a NULL set returns 0 and leaves errno 0.
- misc: setconcurrency(-1) is EINVAL; pthread_cpu_number_np(NULL) is EINVAL;
  a create_suspended_np thread does not run before resume.
- dlsym: not visible on the host, so not pinned: pthread_gettid_np,
  pthread_timedjoin_np, pthread_condattr_setclock, pthread_mutex_timedlock,
  pthread_mutex_reltimedlock_np, pthread_rwlock_timedrdlock/timedwrlock,
  pthread_rwlock_reltimed*_np, pthread_cond_timedwait_monotonic_np,
  pthread_getschedprio, pthread_setschedprio.
  pthread_jit_write_with_callback_np is exported by the dylib but dlsym
  does not find it on the host, so it is kept out of the table.

## Results
- C166: 1012 checks, 0 diffs, no library change.
- C262: 246 checks, 0 diffs, no library change (r1 195 checks and r2 246
  checks both PASS warm in fleet/test-results/C262.md).
- C264: r1 352 checks PASS warm with 1 address-alignment diff (fixed in the
  probe); r2 368 checks PASS warm, 0 diffs, no library change. Facts above
  are from the C264 host golden.
- C275: 401 checks, 0 diffs, no library change (r1 PASS warm in
  fleet/test-results/C275.md). Facts above are from the C275 host golden.
- C280: 420 checks, 0 diffs, 1 library change: pthread_self_is_exiting_np
  returns _PTHREAD_CANCEL_EXITING instead of 0 (r2 PASS warm in
  fleet/test-results/C280.md; r1 had only the known dlsym quirk diff).
  Facts above are from the C280 host golden.
