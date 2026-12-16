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

## Results
- C166: 1012 checks, 0 diffs, no library change.
- C262: 246 checks, 0 diffs, no library change (r1 195 checks and r2 246
  checks both PASS warm in fleet/test-results/C262.md).
- C264: r1 352 checks PASS warm with 1 address-alignment diff (fixed in the
  probe); r2 368 checks PASS warm, 0 diffs, no library change. Facts above
  are from the C264 host golden.
