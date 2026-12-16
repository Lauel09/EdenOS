<!-- SPDX-License-Identifier: MPL-2.0 -->
# C234 libsystem_malloc breadth 21

CANON Phase 1 (CORPUS-CLI-100 libSystem slice), successor of C229.

## Probe (tools/tests/C234-probe.c, goldens tools/tests/C234-probe{,.scribble}.host.txt)
- Fork-per-case differential probe; C229 corpus retained; 7 new
  groups: type_edges, registry_stats, purgeable_more, align4,
  threadopts4, fork_vis, msl2. 2197 pinned keys per env (base and
  MallocScribble=1), 235 of them new; goldens from two identical host
  runs each (dd53012d / e821879d).
- Pinned = host-provable facts Eden matches; obs = printed only.

## Slice fixes (host-pinned)
- None this round: --check-e PASS 2197/2197 against dcf0328e; no
  library source change.
- Guest: REQ-RUN C234 r1 PASS (warm, BULKTEST3), probes 2/2,
  C226-PASS 2197/2197 base and MallocScribble=1.

## Pinned new facts
- Typed edges: malloc/calloc SIZE_MAX and overflow NULL+ENOMEM;
  posix_memalign align 3 EINVAL; align 16 size 0 allocates;
  aligned_alloc 0/3 NULL; zone_memalign 0/3 NULL; typed realloc(NULL)
  and realloc(p,0) non-NULL; typed options align 3 NULL, align 64
  neither 64-aligned nor cleared.
- Registry/stats: created-zone blocks/size after malloc, realloc
  grow/shrink and free; default-zone block delta restored; all-zones
  enumeration follows register/unregister; from_ptr(NULL) NULL;
  NULL-zone statistics/pressure/check survive, NULL-zone claimed is
  an isolated signal.
- Purgeable: introspect slot, version >= 12, batch(0) count 0,
  valloc(0) page-aligned, large-block stats, blocks 0 after free;
  huge malloc, memalign 0/3 and make_nonpurgeable(NULL) isolated.
- Align4: posix_memalign alignments 0,1,2,3,4,8,24,2^40 rc/errno/
  NULL; size 0; NULL memptr signal; aligned_alloc 0/3 NULL;
  valloc(1) page; pvalloc 0/4096/4097/8193 page multiples;
  zone_memalign 3.
- Threadopts4: remaining single bits 3..63 and combinations 0x3,
  0x101, 0x1...1, all-ones set/get/malloc isolated; fork inherits 0
  and 0x200.
- Fork visibility: child sees the same default zone, zones[0], zone
  count, from_ptr and size of a pre-fork block, and allocates/frees
  normally.
- MSL reader invalid-argument contracts: obs only.

## Unpinned observations (printed, never pinned)
- printf %y/%q is not pinnable in-lane: malloc_printf formatting is
  done by libsystem_platform _simple_vdprintf (string_io.c:420 handles
  %y only, no %q; the host handles both), so guest text parity is a
  libsystem_platform question, not libsystem_malloc.
- Carried: zone versions, zone_type garbage, nullfmt_cap len,
  good_size diff bands, scalable garbage, fresh_zero.

## CANON gate
- Advances Phase 1 CORPUS-CLI-100 libSystem slice; gate not claimed.
