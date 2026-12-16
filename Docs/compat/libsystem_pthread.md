# libsystem_pthread

Rolling record for the libsystem_pthread breadth lanes (C161, C163, C166, C262).
Per-lane detail lives in the lane reports; this file keeps the pinned facts.

## Probes
- tools/tests/C161-probe.c, C163-probe.c, C166-probe.c: fork-per-case
  host-vs-guest differential surveys, each with its committed host golden.
- tools/tests/C262-probe.c: the families left unpinned - per-thread cwd,
  stack containment, main-thread identity, static key init, on-thread QoS,
  self hints, attr inherit/scope/policy/guard/stack/cpupercent, mutex
  policy/recursive/prioceiling/protect, rwlock unlock/trylock, cond absolute
  and relative timeouts, TSD edges, TLS destructor iterations, naming, thread
  ids, stack facts, lifecycle before/after join.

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

## Results
- C166: 1012 checks, 0 diffs, no library change.
- C262: 246 checks, 0 diffs, no library change (r1 195 checks and r2 246
  checks both PASS warm in fleet/test-results/C262.md).
