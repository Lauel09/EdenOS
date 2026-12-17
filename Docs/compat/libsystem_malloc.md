<!-- SPDX-License-Identifier: MPL-2.0 -->
# libsystem_malloc breadth (rolling)

## C327 breadth 35 (successor of C323)
- Probe tools/tests/C327-probe.c, goldens C327-probe{,.scribble,.guard-scribble,
  .nano-scribble,.guard-nano-scribble,.align-env-scribble-guard,
  .align-env-scribble-nano,.align-env-scribble-guard-nano,.align-env-nano0,
  .align-env-guard-all,.checkheap,.nano-v1}.host.txt: C323 corpus + 14 groups
  (zone_enum14, zone_register14, stats_fields14, goodsize14,
  realloc_matrix14, aligned_families14, nano_transitions14,
  magazine_threads14, fork_safety14, error_strings14, default_zone14,
  zone_from_ptr14, print_check_spi14, env_knobs14); 7567 pinned keys base
  and 7637 under MallocScribble=1, 129 guard-scribble, 99 nano-scribble, 142
  guard-nano-scribble, 226 align-env under each of 5 envs, 22 checkheap, 91
  nano-v1; two identical host runs each (750b5cad / b7e01d8c / 76cb2401 /
  c7b63cdf / d8426a11 / 3aa48bf2 / 78fbd057 / da0f3573 / d2a580d0 /
  40864456 / 1e18b81e / cc1c8330).
- No library change: Host --check-e against dylib f96a209e PASS 7567/7567
  base, 7637/7637 scribble, 129/129 guard-scribble, 99/99 nano-scribble,
  142/142 guard-nano-scribble, 226/226 in each of the 5 align envs, 22/22
  checkheap, 91/91 nano-v1 (logs out/C327/check-host3.log,
  out/C327/check-host-envs.log).
- New pinned facts: get_all_zones with a failing/invalid reader returns that
  exact kern_return; the default zone appears exactly once; each
  malloc_create_zone adds exactly one zone and each unregister removes one
  (absolute counts are obs: lazy zone init differs by process), and
  get_all_zones count == malloc_num_zones; register/unregister cycle keeps
  the zone enumerable and usable; per-zone statistics track blocks and bytes
  through malloc/free/realloc; good_size stays >= request, 16-aligned,
  idempotent and monotone and malloc_size(malloc(n)) == good_size(n);
  realloc/calloc/reallocf/reallocarray matrix (kept contents, zero fill,
  shrink prefix, overflow NULL+ENOMEM); aligned families across alignments;
  nano/small boundary transitions; 4-thread magazine churn with cross-thread
  free/realloc; fork safety; default-zone introspection slots and mstats
  relations; from_ptr corners (NULL/stack/text/bogus, mid/last byte, freed,
  created zone, valloc, batch, posix_memalign); print/check SPI crash flags.
- Observations, not pinned: absolute zone counts (lazy zone creation is
  process-state dependent); max_size_in_use >= size_in_use at process start
  (the host itself reports 0 there, Eden 1); the host traps on
  free(end pointer) while Eden does not (Eden error-detection gap, no small
  fix); invalid-free signals and error text length/hash; print output text.
- Guest proof: request ../fleet/test-requests/C327.md PASS in the warm guest
  2026-12-17 10:56 (12/12 probes matched; base and scribble full runs
  C226-PASS, the 5 align envs 226/226, checkheap 22/22, nano-v1 91/91;
  msl2's SIGSEGV is the known obs-only case). First run failed only because
  the request's C327_ONLY lists omitted env_knobs14; fixed in the request.
  No library change, nothing to promote.

## C323 breadth 34 (successor of C304)
- Probe tools/tests/C323-probe.c, goldens C323-probe{,.scribble,.guard-scribble,
  .nano-scribble,.guard-nano-scribble,.align-env-scribble-guard,
  .align-env-scribble-nano,.align-env-scribble-guard-nano,.align-env-nano0,
  .align-env-guard-all,.checkheap,.nano-v1}.host.txt: C304 corpus + 13 groups
  (zone_enum13, pressure_relief13, stats_delta_edges13, goodsize_more13,
  realloc_dealloc13, pm_align_families13, nano_transitions13,
  magazine_threads13, fork_safety13, zone_name13, error_strings13,
  default_zone13, zone_from_ptr13); 7368 pinned keys base and 7438 under
  MallocScribble=1 (none lost), 115 guard-scribble, 85 nano-scribble, 128
  guard-nano-scribble, 212 align-env under each of 5 envs, 7 checkheap, 77
  nano-v1; two identical host runs each (0e68b367 / dfe70fe9 / eed7f0eb /
  c58f00a8 / c709f243 / 7841b769 / e5dd383d / 2f052dcd / 76ab6ccd /
  3021e624 / 23aa8952 / 958343c4).
- No library change: the current dylib f96a209e already matches the host on the
  whole corpus. Host --check-e PASS 7368/7368 base, 7438/7438 scribble,
  115/115 guard-scribble, 85/85 nano-scribble, 128/128 guard-nano-scribble,
  212/212 in each of the 5 align envs, 7/7 checkheap, 77/77 nano-v1.
- New pinned facts: get_all_zones returns exactly malloc_num_zones zones, all
  v>=5 with malloc/free/size and no empty name, the reader callback is used,
  the purgeable zone is registered, and create/unregister/destroy move the
  count +1/back/back; pressure relief with goal 0/1/SIZE_MAX keeps live blocks
  and their sizes (default, created, purgeable), respects goal 0/1 (<= goal),
  a fresh created zone returns 0, and zone_check stays true; per-zone
  statistics gain exactly 1 block and >= requested bytes on malloc/calloc,
  keep 1 block across realloc grow/shrink, free restores blocks and size
  exactly (created zone too), mstats chunks/bytes grow by a 1 MiB block;
  good_size over 11 values is >= request, 16-aligned, idempotent and monotone,
  malloc_size(malloc(n)) == good_size(n) for all 11, page-1/page/page+1 hold;
  realloc(NULL,0) and realloc(p,0) are non-NULL, same-size keeps, calloc grow
  stays zero and shrink keeps the prefix, free(NULL) is fine, valloc,
  aligned_alloc and posix_memalign blocks can be freed, a valloc block can be
  realloced, zone_realloc keeps content and from_ptr; posix_memalign succeeds
  for alignments 8..4096 (aligned, sized, writable) and returns EINVAL leaving
  the pointer untouched for 0/3/24, size 0 returns a 64-aligned block; tiny
  sizes 1/16/100/256 are sized, 16-aligned and rw, realloc 16->1024->16 keeps
  the prefix; 4 threads x 32 blocks of 512..1280 all allocate and keep content
  (+ >= 128 blocks), cross-thread free and realloc work, blocks return to the
  baseline and zone_check is true; a forked child can malloc/realloc/free
  inherited blocks while the parent block stays intact, three more forks run
  zeroed calloc, zone_check is true afterwards; zone names can be set, are
  copied, shortened, cleared to NULL and set again, survive allocation, and
  the default name can be aliased and restored, get == the zone field;
  invalid frees (0x10, stack, foreign zone, bogus realloc) crash,
  malloc_size(stack) does not; the default zone is stable, v5, has
  malloc/free/size/realloc and a name, zone_check true, zone_malloc blocks and
  plain malloc blocks resolve to it from_ptr, statistics keep
  size_allocated >= size_in_use, the purgeable zone is distinct,
  num_zones_allocated >= num_zones and mstats bytes_total >= bytes_used;
  from_ptr is NULL for NULL, 0x1000, 0x10, -1, -16, stack, static and text, is
  the default zone for a live block and its last byte, NULL for a freed block,
  the created zone for its block, and the default zone for a valloc block.
- Observations, not pinned: free(pvalloc(100)) segfaults on the host; the
  interior-free signal is environment dependent (SIGTRAP base, other
  signals under MallocScribble), so signals are pinned only as "crashed" and
  their exact values recorded as obs; the malloc error text reaches fd 2 on
  ravynOS but not on the host (lost on abort even to a file), so message
  length is obs too; exact pressure-relief returns, nano engagement and
  magazine reuse are obs.
- Guest proof: request ../fleet/test-requests/C323.md PASS in the warm guest
  2026-12-17 09:43 (12/12 probes matched; msl2's SIGSEGV is the known obs-only
  case, the error text length is obs). No library change, nothing to promote.

## C304 breadth 33 (successor of C294)
- Probe tools/tests/C304-probe.c, goldens C304-probe{,.scribble,.guard-scribble,
  .nano-scribble,.guard-nano-scribble,.align-env-scribble-guard,
  .align-env-scribble-nano,.align-env-scribble-guard-nano,.align-env-nano0,
  .align-env-guard-all,.checkheap,.nano-v1}.host.txt: C294 corpus + 12 groups
  (type_handles12, pressure_masks12, error_text12, zone_spi12,
  reallocf_more12, goodsize_edges12, page_align12, claimed_corners12,
  stats_deltas12, nano_transitions12, purgeable_fsm12, guard_env_matrix12);
  7201 pinned keys base and 7271 under MallocScribble=1 (369 new, none lost),
  97 guard-scribble, 77 nano-scribble, 110 guard-nano-scribble, 212 align-env
  under each of 5 envs, 7 checkheap, 69 nano-v1; two identical host runs each
  (542ccbf3 / b03f0d53 / 1449dcdc / d5ed4cdf / 2e73c2b9 / 7841b769 /
  e5dd383d / 2f052dcd / 76ab6ccd / 3021e624 / 23aa8952 / 432b44b5).
- No library change: the C276 dylib f96a209e already matches the host on the
  whole corpus. Host --check-e PASS 7201/7201 base, 7271/7271 scribble,
  97/97 guard-scribble, 77/77 nano-scribble, 110/110 guard-nano-scribble,
  212/212 in each of the 5 align envs, 7/7 checkheap, 69/69 nano-v1.
- New pinned facts: typed handles accept ids 0/1/garbage/~0 (allocate,
  16-aligned, >= request; realloc keeps 100 bytes; calloc zero; a created
  zone's typed malloc moves blocks 1 -> 0; typed malloc_with_options honours
  align/size); 14 memory-event masks 0..~0 keep a live 64K block intact, a
  purgeable 100000-byte block survives an event with rc 0/1 and size kept,
  relief goals 0/1/SIZE_MAX are >= 0 and keep live blocks, both pressure
  masks are nonzero; an invalid free aborts with signal 6, and
  malloc_zone_print_ptr_info writes "ptr 0x@ in registered zone 0x@" for a
  live block and "not in heap" for a freed block, 0x1000 and NULL (hash
  pinned); malloc_with_options at page scale (align=size=page OK, page+16
  NULL, align 1 OK, 0/0 non-NULL), batch 1..8 returns <= n owned blocks of
  size >= 32, purgeable statistics have blocks>0 and allocated >= size and
  drop after free, NULL statistics allocated >= size, zone_check(NULL)
  true, relief(NULL) >= 0, memalign(page,100) page-aligned, align 3 NULL,
  created-zone valloc page-aligned and owned; reallocf(NULL,0/77)
  non-NULL, same-size keeps 64 bytes, calloc grow keeps zeros and shrink
  keeps them, reallocarrayf grow keeps the prefix, a failure frees a
  created-zone block; good_size over 18 values to SIZE_MAX is >= request,
  16-aligned, idempotent and monotone, malloc_size(malloc(n)) ==
  good_size(n) around the page, malloc(SIZE_MAX) and malloc(2^63) NULL;
  valloc 0..4096 and page+-1 are page-aligned with a page-multiple size >=
  request, pvalloc rounds to pages, posix_memalign(page,100) and
  aligned_alloc(page,page) are page-aligned, aligned_alloc(page,100) NULL;
  claimed is false for NULL/0x1000/stack/static, true for the zone struct,
  the first/last/middle byte of a live block and both ends of valloc and
  1 MiB blocks, false for a created-zone block; a 100000-byte malloc raises
  mstats bytes_used by >= 100000 and chunks, free lowers them, realloc
  grow raises and shrink lowers, calloc/valloc included, a created zone
  gains 1 block and >= 4096 bytes with max 0, relief keeps live bytes;
  realloc 100 -> 300 -> 4096 -> 50 keeps the prefix, 16 mixed nano/large
  blocks work, fresh content is 0xaa under MallocScribble; the purgeable
  state machine returns 0/1 for every round trip (twice made purgeable then
  two nonpurgeables included), size stays >= 65536 while volatile, after a
  memory event rc is 0/1 and size is kept, statistics do not grow after
  free, a valloc block goes through it, zone_check is true with a live
  block; 5 sizes 17..65536 under guard/scribble envs are 16-aligned, >=
  request and readable/writable at both ends, fresh blocks are 0xaa at
  both ends under MallocScribble, calloc is zero, realloc keeps the
  prefix, and a 1 MiB block under MallocGuardEdges is writable on every
  page.
- Observations, not pinned: invalid-free stderr text length is
  environment dependent (0 normally, 200 under lldb); exact valloc, pvalloc
  and good_size values are page-size dependent (arm64 host, 16K);
  malloc_zone_statistics(NULL).max_size_in_use is >= size_in_use on the host
  but Eden's szone statistics report max 0.
- Guest proof (BULKTEST3, warm, req ../fleet/test-requests/C304.md): PASS
  2026-12-17, 12/12 probes matched, libsystem_malloc f96a209e overlaid on the
  baseline-good (which still carries b92fc1c0; the first run against it failed
  15 C294-corpus keys). msl2 SIGSEGV is the known obs-only case, host and guest
  alike.

## C294 breadth 32 (successor of C288)
- Probe tools/tests/C294-probe.c, goldens C294-probe{,.scribble,.guard-scribble,
  .nano-scribble,.guard-nano-scribble,.align-env-scribble-guard,
  .align-env-scribble-nano,.align-env-scribble-guard-nano,.align-env-nano0,
  .align-env-guard-all,.checkheap,.nano-v1}.host.txt: C288 corpus + 10 groups
  (symbol_edges11, zone_api11, zone_enum_stats11, size_matrix11,
  realloc_corners11, vm_large11, purgeable_edges8, thread_fork11,
  env_checkheap11, nano_modes11); 6832 pinned keys base and 6896 under
  MallocScribble=1 (1099 new, none lost), 64 guard-scribble, 64
  nano-scribble, 64 guard-nano-scribble, 212 align-env under 5 envs, 7
  checkheap, 57 nano-v1; two identical host runs each (14c695bc / 1becced3 /
  ddc33229 / 8c658199 / 6a7c8ee8 / 7841b769 / e5dd383d / 2f052dcd /
  76ab6ccd / 3021e624 / 23aa8952 / 64513c67).
- No library change: the C276 dylib f96a209e already matches the host on the
  whole corpus. Host --check-e PASS 6832/6832 base, 6896/6896 scribble, 64/64
  in each of the 3 guard/nano envs, 212/212 align-env in each of the 5 envs,
  7/7 checkheap, 57/57 nano-v1.
- New pinned facts: all 63 probed public malloc entry points resolve on both
  sides (reallocarray/reallocarrayf via the $DARWIN_EXTSN fallback); zone
  realloc(NULL,0) and realloc(p,0) are non-NULL, same-size realloc keeps 64
  bytes, free_definite_size on the created and the default zone restores
  blocks/size, created-zone pressure_relief is >= 0, claimed_address(live) is
  true, malloc_with_options(CLEAR) is zeroed, default version >= 10.
- Enumeration/statistics: masks 8, 0x101, 0x108, 0x200 and 0xffffffff complete
  without signal and record no empty ranges; in-use bytes cover the sum of
  malloc_size for 3 then 2 live blocks, and no in-use ranges remain after all
  frees; num_zones is +1 on create and back after unregister,
  num_zones_allocated >= num_zones; mstats bytes/chunks grow by a 4 MiB block
  and bytes_total >= bytes_used after free.
- Size matrix: dense 0..256 malloc_size >= n, 16-aligned, == good_size; 24
  mixed sizes have calloc size == malloc size and realloc size >= request.
- Realloc grid: 64 from/to pairs (0..100000) keep min(from,to) bytes with
  size >= to; realloc to SIZE_MAX is NULL+ENOMEM and keeps the 32 original
  bytes; realloc to the same malloc_size keeps 64 bytes; created-zone grow
  keeps 100 bytes and zone_realloc(z,p,0) is non-NULL.
- VM large: 1/4/16 MiB blocks are owned, claimed, 16-aligned, size >= request,
  first/middle/last byte read back; 8 -> 16 MiB grow keeps both ends,
  16 -> 1 MiB shrink keeps the prefix; 4 MiB valloc is page-aligned with a
  page-multiple size; purgeable 4 MiB keeps 4 KiB at both ends through
  make_purgeable/nonpurgeable; mstats grows by 16 MiB.
- Purgeable: 8 x 64 KiB blocks raise size_in_use by >= 512 KiB with
  size_allocated >= size_in_use, nonpurgeable returns 0/1 keeping contents,
  realloc 64 KiB -> 200 KiB keeps 64 KiB, size drops after free, zone_check
  true. The block count delta is obs only.
- Threads/fork: thread options 0x400/0x800/2^62 are per thread and the main
  thread keeps its value; 3 threads x 100 created-zone blocks give exactly
  +300 blocks, back to 0 after frees; a forked child allocates/frees in the
  inherited zone and the parent statistics stay unchanged.
- Checkheap: with MallocCheckHeapStart=2/Each=3, each is 3, start >= 2,
  start % each == 2, counter >= 0, contents survive realloc, calloc is zero,
  szone modulo <= 1; without the env start is 0 and each 1000.
- Nano modes: under MallocNanoZone=V1, 11 request sizes are non-NULL,
  >= request, 16-aligned, owned by the default zone and read/write at both
  ends; a 256 B block is <= 256 while 257 B is > 256. Engaged nano stays obs.
- Guest proof (BULKTEST, warm, req ../fleet/test-requests/C294.md): PASS
  2026-12-17, 12/12 probes matched, repeated runs, the last with the hardened
  probe 90aa19a6 (--check also fails when a golden key goes unverified, so a
  guest-only crash cannot shrink the denominator). msl2 crashes with signal
  11 on host and guest alike (all its keys are obs, none pinned).

## C288 breadth 31 (successor of C283)
- Probe tools/tests/C288-probe.c, goldens C288-probe{,.scribble,.guard-scribble,
  .nano-scribble,.guard-nano-scribble,.align-env-scribble-guard,
  .align-env-scribble-nano,.align-env-scribble-guard-nano,.align-env-nano0,
  .align-env-guard-all}.host.txt: C283 corpus + 9 groups (zone_enum10,
  zone_api10, size_bound10, align_env10, purgeable_edges7, printf6,
  guard_scribble10, find_zone10, goodsize_table10); 5733 pinned keys base and
  5797 under MallocScribble=1 (1006/1064 new, none lost), 64 guard-scribble,
  64 nano-scribble, 64 guard-nano-scribble, 212 align-env under 5 envs; two
  identical host runs each (5d2f820b / 8d7a16d4 / ddc33229 / 8c658199 /
  6a7c8ee8 / 7841b769 / e5dd383d / 2f052dcd / 76ab6ccd / 3021e624).
- No library change: the C276 dylib f96a209e already matches the host on the
  whole corpus. Host --check-e PASS 5733/5733 base, 5797/5797 scribble, 64/64
  in each of the 3 guard/nano envs, 212/212 align-env in each of the 5 envs.
- New pinned facts: the default zone's introspection has an enumerator but no
  task_statistics/print_task slot; enumeration succeeds for masks
  1,2,3,4,5,6,7,0x100, a created zone's in-use ranges cover its 3 live blocks
  (>=1116 bytes) and its admin ranges are only recorded with entries (none
  after free); default-zone statistics track a 1 MiB block and drop after
  free, max never shrinks, purgeable statistics track a 100 KB block;
  num_zones_allocated >= num_zones.
- malloc_zone_* edges: zone_malloc(z,0), zone_calloc(z,0,100)/(100,0) zero,
  zone_valloc owned and page-sized, zone_memalign(16,0), batch(size 0, 4
  requested) returns 4, batch(1) owned, batch 64x1024 <=64 all non-NULL,
  zone_check true for created and default, from_ptr(zone) NULL,
  malloc_with_options(align 32,size 64) NULL, (align 0,size 0) non-NULL,
  (align 1,size 17) NULL.
- 66 boundary triples (15/16/17 .. 1023/1024/1025) and 7 large sizes
  1M-1..16M: malloc_size >= request, 16-aligned, equal to good_size, realloc
  grow/shrink keep the prefix; 1M+ blocks shrink to 100 and regrow keeping 32
  bytes.
- align_env10 (10 alignments x 4 sizes): posix_memalign rc/aligned/size,
  aligned_alloc 7 pairs, valloc 0/1/4097 page and page-multiple size; pvalloc
  is absent on the host and in Eden; zone_memalign(4096,100) owned.
- Purgeable zone: 64-block batch all claimed, memalign 4096, double
  make_purgeable/make_nonpurgeable returns 0/1 with contents kept, zone_check
  true with a live block, statistics rise and fall, realloc 100000 -> 50
  keeps contents, pressure relief with SIZE_MAX on an empty zone is 0.
- printf6: 6 more format families still print nothing (len 0, empty hash);
  malloc_status and malloc_report symbols are absent, malloc_error is
  present.
- guard_scribble10 (guard/nano/scribble goldens): 17..262144 blocks are
  owned, claimed, 16-aligned, size >= request, first/last 0xaa, read/write
  ends; calloc 4096 zero; realloc grow keeps the prefix; double free is a
  signal in every env (obs).
- find_zone10 over 1..1M: from_ptr(first byte) and claimed at first/last are
  true, while from_ptr(last byte) is NULL; a 100-byte block's middle is
  claimed but from_ptr NULL; valloc last byte claimed; batch blocks owned and
  claimed; zone struct and stack from_ptr NULL, claimed(NULL) and
  claimed(0x1000) false, from_ptr(0x7ffffffff000) NULL.
- goodsize_table10: 129 pinned entries for the table up to 1 MiB: g(n) >= n,
  16-aligned, idempotent and malloc_size(malloc(n)) == g(n); a mixed list up
  to 16 MiB is monotone. The exact 0..256 table is obs only.
- Guest proof (BULKTEST2 then BULKTEST, warm, req ../fleet/test-requests/C288.md):
  r1 PASS 10/10 probes, 22s each, same goldens overlaid on baseline-good.
- Observations, not pinned: exact good_size 0..256 values; purgeable
  from_ptr/claimed under the default zone; admin range counts; the host
  posix_memalign(65536,0), free, posix_memalign(65536,17) SIGBUS; double-free
  signal value.

## C283 breadth 30 (successor of C276)
- Probe tools/tests/C283-probe.c, goldens C283-probe{,.scribble,.guard-scribble,.nano-scribble,.align-env-scribble,.align-env-guard,.align-env-nano-guard}.host.txt:
  C276 corpus + 9 groups (zone_stats9, zone_api9, size_bound9, align_env9,
  purgeable_edges6, printf5, guard_scribble9, find_zone9, goodsize_agg9); 4727
  pinned keys base and MallocScribble=1 (558 new, none lost), 54 guard-scribble,
  54 nano-scribble, 156 align-env under scribble/guard/nano+guard; two identical
  host runs each (23e44aea / 33bdc179 / 70469239 / 910c460d / d9de4bab /
  08744782 / d94095b0).
- No library change: the C276 dylib already matches the host on the whole
  corpus. Host --check-e against f96a209e PASS 4727/4727 base and scribble,
  54/54 guard-scribble, 54/54 nano-scribble, 156/156 align-env (3 envs).
- Guest proof (BULKTEST3 warm, req ../fleet/test-requests/C283.md): r1 base
  4713/4727 and scribble 4715/4727 against sysroot-arm64-good's pre-C276
  libsystem_malloc (b92fc1c0); r2 with f96a209e overlaid PASS 7/7 probes.
- New pinned facts: default-zone task_statistics tracks a 100000-byte block
  (blocks+1, size+100000, allocated and max >= size) and drops after free;
  introspect good_size and statistics equal the public malloc_good_size /
  zone_statistics; claimed_address agrees with malloc_zone_claimed_address and
  malloc_claimed_address on the default zone and is false for a created zone;
  zone_free NULL, batch count 0, empty-zone relief 0, valloc(0) page-aligned,
  double unregister+destroy survives.
- 43 size-class boundaries 16..1M: malloc_size >= request, 16-aligned, equal
  to good_size; realloc grow keeps the prefix, shrink keeps prefix and size.
- posix_memalign 8/16/64/256/4096 x sizes 0..8192 succeeds under every
  scribble/guard/nano combination, aligned, 16-aligned size, read/write ends;
  valloc size is a page multiple; zone_memalign is owned by the created zone.
- Purgeable zone: batch allocations all claimed, memalign 64, realloc grow
  100 -> 100000 and shrink keep contents, statistics rise and fall around one
  block, make_purgeable/nonpurgeable returns 0/1 (contents kept on 0), relief 0.
- malloc_printf pins length and hash for integer, width/string, float, 1 KiB
  string, empty and %% formats.
- MallocScribble with guard or nano: blocks 1..65536 are 0xaa before write at
  both ends, claimed, read/write; freed blocks <= 4096 read 0x55; calloc zero;
  realloc grow keeps the prefix.
- from_ptr: NULL for NULL/stack/static/0x1000; default zone for malloc, valloc
  and 1 MiB blocks (first and last byte); created-zone block maps to that zone.
- malloc_good_size is >= n, 16-aligned, idempotent and monotone on 0..4096 and
  on the 4097..1G list; SIZE_MAX returns nonzero.
- Observations, not pinned: engaged_nano value; purgeable zone claimed/from_ptr
  under the default zone; good_size SIZE_MAX value.

## C276 breadth 29 (successor of C270)
- Probe tools/tests/C276-probe.c, goldens C276-probe{,.scribble,.guard,.nano,.checkheap,.nano1,.guard-all,.nano-guard,.checkheap-abort}.host.txt:
  C270 corpus + 9 groups (zone_vm_range, try_free, size_class2, realloc_align2,
  pm_errors2, pressure_handler2, stats_fields5, nano_guard, checkheap_abort); 4169
  pinned keys base and MallocScribble=1 (329 new, none lost), 28 guard, 6 nano,
  11 checkheap, 54 nano1, 17 guard-all, 41 nano-guard, 12 checkheap-abort; two
  identical host runs each (0a374455 / e56813db / 9a3831a3 / 6d02263c / 07697c42 /
  e452eb24 / ec59b157 / a74798c8 / e31091d9).
- Host-pinned fix (magazine_large.c): large_in_use_enumerator recorded an admin
  range of size 0 (and address 0) when the zone had no large entries; the host
  never records an empty admin range. It records it only when num_entries > 0.
  Library f96a209e; host --check-e PASS 4169/4169 base and scribble.
- New pinned facts: the default-zone in-use enumerator returns KERN_SUCCESS with
  nonzero ranges only, including a live 100-byte block; region and admin masks
  succeed and mask 7 covers both; a created zone's in-use ranges contain its 3
  live blocks and >= 300 bytes; task_statistics fields are consistent.
- malloc_size over 36 sizes 1..100000: >= request, 16-aligned, equal to
  malloc_good_size, good_size >= request, idempotent and monotone, calloc size
  equal to malloc size.
- realloc of aligned_alloc/valloc/posix_memalign/zone_memalign blocks keeps the
  prefix with size >= request (created-zone blocks stays 1); shrink to 17 keeps
  17 bytes; realloc to the same malloc_size keeps contents.
- posix_memalign: alignments 0/3/5/6/7/12/24/48 return EINVAL with the out
  pointer untouched and errno unchanged; 2^40 succeeds, 2^48 returns ENOMEM and
  SIZE_MAX EINVAL; size SIZE_MAX with align 16 returns ENOMEM, pointer untouched;
  success keeps errno.
- memory_event_handler for 0..255 keeps a live 64K block's contents and the
  pressure masks, mstats stays consistent; make_nonpurgeable after a VM pressure
  event returns 0 or 1 and a later malloc works; default-zone relief keeps
  mstats relations.
- statistics: a fresh created zone is 0/0/0; 16+1000+100000 live blocks give
  blocks 3, size >= 101016, allocated >= size (max stays 0, host value); one
  free gives blocks 2 with size less and max not less; realloc 100000 -> 200000
  gives blocks 2 and size >= 201000; all freed gives blocks 0, size 0 and max
  kept. mstats grows by >= the 1M request.
- nano+guard together (MallocNanoZone=1 MallocGuardEdges=1): 1..65536 blocks are
  non-NULL, size >= request, 16-aligned, owned by the default zone, first/last
  byte read back, calloc zero; realloc grow/shrink keep the prefix.
- MallocCheckHeapAbort=1 with Start=2 Each=3 and MallocScribble=1: check_each 3,
  check_start >= 2 and start % 3 == 2, szone values unchanged; fresh and reused
  64-byte blocks start 0xaa; zone_check true.
- Observations, not pinned: the ravyn SDK malloc.h is older than the host SDK
  (the zone struct ends at claimed_address), so slots from version 13 on
  (try_free_default, malloc_with_options, typed entry points) cannot be
  addressed on Eden's version-12 zones; the host created zone emits no admin
  ranges while Eden's szone does; realloc of a 4096-aligned block keeps the
  alignment only sometimes.

## C270 breadth 28 (successor of C266)
- Probe tools/tests/C270-probe.c, goldens C270-probe{,.scribble,.guard,.nano,.checkheap,.nano1,.guard-all}.host.txt:
  C266 corpus + 8 groups (zone_enum8, zone_api8, realloc_zero6, align_sizes8,
  pressure_fields4, env_checkheap, nano_v1, guard_all); 3840 pinned keys base and
  MallocScribble=1 (282 new, none lost), 28 guard, 6 nano, 11 checkheap, 54 nano1,
  17 guard-all; two identical host runs each (4acff025 / 3e9b3b3e / 9a3831a3 /
  6d02263c / 07697c42 / e452eb24 / ec59b157).
- No library change: host --check-e PASS 3840/3840 base and scribble, 28/28 guard,
  6/6 nano, 11/11 checkheap, 54/54 nano1, 17/17 guard-all against 3e9b249d.
- New pinned facts: malloc_get_all_zones returns KERN_SUCCESS with a non-NULL
  unique array whose count is num_zones; a created zone appears in it and is gone
  after unregister (count back); a reader that fails on its second call returns
  KERN_FAILURE and leaves count untouched. zone_memalign align 16/64/4096 with
  size 0/16/100/4096 returns aligned blocks of size >= request; align 0/3/24 are
  isolated signals; batch_malloc(0) returns 0 and batch(1) one block;
  from_ptr(zone struct) and from_ptr(stack) are NULL, from_ptr(live) is the
  default zone; claimed_address is true for the first and last byte of a live
  block; set/get zone name round-trips.
- realloc_zero6: reallocf and reallocarrayf failure free the block (created-zone
  blocks 1 -> 0) while reallocarray failure keeps it (blocks 1); calloc blocks
  shrunk or grown by realloc keep a zero prefix; realloc to the same size keeps
  all 64 bytes; reallocarray(NULL, 4, 0) and (NULL, 0, 8) are non-NULL;
  realloc(p, 0) is non-NULL.
- align_sizes8: posix_memalign 16/64/4096 x 0/16/100/4096/8192 all rc 0,
  non-NULL, aligned, size >= request and 16-aligned; aligned_alloc NULL/non-NULL
  matrix; valloc malloc_size is a page multiple; zone_memalign(page, 100) is
  page-aligned.
- pressure_fields4: relief with goal SIZE_MAX keeps live blocks and bytes_used,
  never grows size_in_use, and keeps the statistics relations; relief of an
  empty created zone leaves blocks/size 0; zone_print of a created zone and of
  the purgeable zone with a 100KB live block both write captured text; the
  default memory-pressure mask stays nonzero.
- env_checkheap: default check_start 0, check_each 1000, szone start/modulo 0/1;
  with MallocCheckHeapStart=2 and Each=3, check_each is 3, check_start >= 2 and
  start % 3 == 2 after forced initialization, szone values unchanged.
- nano_v1: malloc 1..512 is non-NULL, >= request, 16-aligned, owned by the
  default zone, and first/last byte writes read back; realloc 200 -> 4096 -> 32
  keeps the prefix.
- guard_all: with MallocGuardEdges=all, 4K/64K/1M blocks are non-NULL, size >=
  request, 16-aligned, claimed, and first/last byte writes read back; a 64K
  calloc is zero at every page.
- Observations, not pinned: engaged nano is 2 on the host and 0 in Eden; the
  host check_start grows by check_each on every heap check; malloc_default_zone()
  is not in the malloc_get_all_zones array on either side.
- Guest: req fleet/test-requests/C270.md PASS twice in the warm baseline
  (fleet/test-results/C270.md, 7/7 probes matched, 2026-12-17 01:09).

## C266 breadth 27 (successor of C252)
- Probe tools/tests/C266-probe.c, goldens C266-probe{,.scribble,.guard,.nano}.host.txt:
  C252 corpus + 8 groups (realloc_zero5, zone_remaining7, purgeable_edges5,
  align7, size_matrix6, pressure_relief3, print_zone4, env_more3); 3558 pinned
  keys base and MallocScribble=1, 28 guard, 6 nano; two identical host runs
  each (2007010e / 5784ca08 / 9a3831a3 / 6d02263c).
- Host-pinned fix (purgeable_malloc.c): purgeable_claimed_address only checked
  the helper zone, so a live large block allocated by the purgeable zone was a
  false negative; malloc.h says false negatives are not allowed. It now falls
  back to szone_claimed_address(szone). A freed pointer stays obs: the header
  allows false positives there, and the host claims the whole mapped range
  while Eden claims live large entries.
- New pinned facts: reallocarrayf grow keeps contents, overflow NULL+ENOMEM
  and frees the block (created-zone blocks 0 after, reallocarray keeps it);
  calloc grown by realloc has a zero tail; realloc(NULL,0) non-NULL errno 0;
  free_definite_size on a created zone (blocks 1 -> 0);
  malloc_variant_is_debug_4test and malloc_allows_internal_security_4test are
  0; purgeable valloc page and page-multiple size, make_nonpurgeable returns 0
  for a never-purgeable block and on first and second call, contents kept,
  pressure-relief goal bound, claimed live; aligned_alloc size%align matrix
  (16/17 and 4096/100 NULL), posix_memalign 1/2/4 EINVAL and 8..4096 OK,
  valloc size is a page multiple, pvalloc exact page rounds, zone_valloc page
  and owned; malloc_size for malloc(0)/calloc(0,0) 16-aligned,
  realloc(NULL,n)==good_size(n), aligned/posix/zone_memalign/batch sizes;
  created-zone pressure relief goal 0/1 (live blocks kept, contents intact,
  size_allocated not grown), mstats relations around a 64K alloc, default-zone
  relief keeps the block; created-zone statistics exact (one 4096 block:
  blocks 1 and max>=size; after free blocks/size/max 0; max rises again),
  purgeable zone print captured, zone_log/print_ptr_info NULL signals;
  env/global facts (base env check_start 0 counter 0 each 1000 szone modulo 1,
  MallocNanoZone value, memory-pressure masks nonzero,
  zero_on_free_disable does not stop reuse zeroing).
- Observations, not pinned: Eden created/purgeable zones are version 12 (host
  16), so malloc_with_options (v13+) and the typed vtable slots are absent
  there and only host values are recorded; the msl uniquing reader rc is obs.
  Size-class geometry: realloc(17)->16 keeps 32 on the host but shrinks to 16
  in Eden; posix_memalign(32,100)/zone_memalign(128,100) give malloc_size 112
  in Eden (host rounds to the alignment, 128).
- Staged in ../build/sysroot-C266: library 3e9b249d, probe 1b310084, four
  goldens. Host --check-e PASS 3558/3558 base and scribble, 28/28 guard,
  6/6 nano against 3e9b249d.
- Guest: req fleet/test-requests/C266.md PASS twice in the warm baseline
  (fleet/test-results/C266.md, probes 4/4 matched); promoted 3e9b249d into
  ../build/sysroot-arm64 under the build lock (the live lib was the pre-fix
  C252 build 00ec0e71, which fails only purgeable_edges5.big.claimed).

## C252 breadth 26 (successor of C248)
- Probe tools/tests/C252-probe.c, goldens C252-probe{,.scribble,.guard,.nano}.host.txt:
  C248 corpus + 9 groups (tiny_count, purgeable_edges4, zone_apis6,
  realloc_zero4, align6, size_matrix5, pressure_relief2, print_zone3,
  env_nano2); 3429 pinned keys base and MallocScribble=1 (132 new, none
  lost), 28 guard (MallocGuardEdges=1), 6 nano (MallocNanoZone=0); two
  identical host runs each (97a1fc9e / 5429c92e / 9a3831a3 / 6d02263c).
- Host-pinned fix (magazine_tiny.c): tiny_memalign and
  tiny_try_shrink_in_place bumped mag_num_objects for split headers that are
  freed with partial_free=TRUE, which does not decrement, so a created
  zone's blocks_in_use never returned to 0; it now does after memalign and
  after in-place shrink (tiny_count; host 0 before and after).
- Host-pinned fix (magazine_tiny.c): tiny_malloc_from_free_list returns
  zeroed storage for a block served from a free list, matching the host
  (macOS zeroes on free, then writes the free-list linkage).
- New pinned facts: purgeable zone malloc/valloc/calloc/owned size, pressure
  relief, claimed and check; zone_realloc(NULL,0) and zone_calloc(0,0)
  non-NULL, zone_calloc overflow NULL+ENOMEM, from_ptr(NULL) NULL, claimed
  inside/outside, NULL-zone statistics/check/pressure/name calls isolated;
  realloc grow/shrink keeps a zeroed prefix, reallocf and reallocarray max
  NULL+ENOMEM keep the original, grow keeps contents; valloc 0..4097
  page-aligned and owned, pvalloc page multiples, posix_memalign keeps
  errno, aligned_alloc(16,0) non-NULL, aligned_alloc(0,x) isolated; the
  malloc_size matrix (tiny, large, calloc, realloc, memalign, valloc);
  memory_pressure_relief on live, free and default zone; print_zone
  verbose/brief/pointer/log and statistics fields.
- Observations, not pinned: scalable_zone_statistics on a created zone traps
  on the host for every subzone probed (isolated; zone_apis6), the MSL
  reader family crashes in a dlopened-library context, nano engagement is a
  process opt-in so only the 0..2 range is pinned (nano_malloc_common.c
  nano_common_init), and reused 256B blocks differ by nano engagement.
- Staged in ../build/sysroot-C252: library 00ec0e71, probe e7140b6d, 4
  goldens. Host --check-e PASS 3429/3429 base and scribble, 28/28 guard,
  6/6 nano against 00ec0e71.
- Guest: REQ-RUN C252 r1 PASS warm (BULKTEST2, 6 artifacts, 4/4 probes);
  promoted to ../build/sysroot-arm64.

## C248 breadth 25 (successor of C245)
- Probe tools/tests/C248-probe.c, goldens C248-probe{,.scribble,.guard}.host.txt:
  C245 corpus + 8 groups (zone_api5, size_class4, realloc_calloc3,
  stats_fields4, nano_tiny4, mwo_matrix4, guard_env, zone_introspect5);
  3297 pinned keys per env, 344 new, none lost; two identical host runs
  each (e77e90a3 / 2561438c, guard 28 keys 9a3831a3 with
  MallocGuardEdges=1). Host --check-e PASS 3297/3297 base and
  MallocScribble=1, 28/28 guard, against b92fc1c0; no library change.
- New pinned facts: exact tiny classes for 16..128B (size==good_size,
  16-aligned, equal request -> equal bucket, 256/257 boundary, good_size
  idempotent); realloc shrink keeps the prefix and size>=request, same-size
  keeps data, grow to 100000 keeps the prefix, realloc(NULL,0/77) non-NULL,
  calloc(0,x)/(x,0)/1 byte all non-NULL with positive size and zeroed
  products, a 200B calloc leaves a 0xaa neighbor intact; created-zone
  statistics: one 4096B block adds one block and >=4096 bytes, realloc to
  64K keeps the block count, all freed returns blocks/size/max to 0 while
  size_allocated stays positive, default-zone tiny adds one block, a 2MB
  large adds its bytes and both frees only lower the counters; nano/tiny
  relations: engaged in 0..2, sizes 1..256 are 16-aligned and <=256,
  257B is >256 and 16-aligned; malloc_with_options option-bit matrix and
  zone variants; guard/scribble env leaves the contract intact;
  introspect vtable slots callable directly, like the host.
- Observed, not pinned: created-zone blocks_in_use never returns to 0 after
  memalign or in-place shrink. tiny_memalign and tiny_try_shrink_in_place
  create split block headers (mag_num_objects++) and free them with
  partial_free=TRUE, which skips the decrement (magazine_tiny.c), so phantom
  counts accumulate (2 per memalign, 1 per shrink); the host returns 0 and
  size_in_use is 0 on both. The rest of the 237 host/Eden key differences
  are already-recorded observations: size-class geometry
  (good_size/tiny/nano classes), nano engagement, region footprint
  (size_allocated), guard-page signals, purgeable-zone vtable version 12 vs
  16, MSL reader family, scalable default-zone fields, stale freed linkage.


## C245 breadth 24 (successor of C242)
- Probe tools/tests/C245-probe.c, goldens C245-probe{,.scribble}.host.txt:
  C242 corpus + 8 groups (goodsize_props3, size_eq_good3, calloc_reuse2,
  mstats_edges3, thread_stress2, zone_apis4, nano_geom3, mwo_matrix3);
  2953 pinned keys per env, 401 new; two identical host runs each
  (3a4aa174 / 93850032). Host --check-e PASS 2953/2953 against b92fc1c0,
  base and MallocScribble=1.
- Slice fix (host-pinned): c29_align_valid exempted align==sizeof(void*)
  from the size%align check, so malloc_zone_malloc_with_options(zone, 8,
  size%8!=0) returned storage; the host returns NULL. Every nonzero pow2
  align now requires size%align==0 (align 0 accepts any size), as the
  host does for the whole align/size matrix.
- New pinned facts: good_size is monotonic, >= the request, idempotent
  and 16-aligned over 0..65536; dense malloc_size == good_size(request),
  from_ptr returns the default zone and the first/last byte are claimed;
  calloc zeroes reused dirty blocks (16B..2MB) and a created zone;
  mstats bytes_total >= bytes_used, chunk/byte deltas per allocation,
  NULL-zone statistics equal the sum of zone statistics; a 4-thread
  malloc/realloc/free stress keeps contents intact; created-zone
  zero-size, batch(0), memalign and from_ptr edges; tiny classes are
  16-aligned and <= 256 with equal size for equal requests.
  malloc_with_options: align 0/1 accept any size, nonzero pow2 align
  requires size%align==0, align 3 NULL, NULL zone validates first.
- Guest: REQ-RUN C245 r1 PASS warm (BULKTEST2), probes 2/2, C226-PASS
  2953/2953 base and MallocScribble=1; promoted to sysroot-arm64.

## C242 breadth 23 (successor of C238)
- Probe tools/tests/C242-probe.c, goldens C242-probe{,.scribble}.host.txt:
  C238 corpus + 6 groups (zone_apis3, printf4, nano_stats2, type_realloc2,
  fork_topt2, purgeable_vtab3); 2552 pinned keys per env, 196 new; two
  identical host runs each (f7f131fc / fe85722a). Host --check-e PASS
  2552/2552 against dcf0328e; no library change.
- New pinned facts: malloc_zone_malloc_with_options_np(zone,align,size,opts)
  needs size a multiple of align (16/96, 64/128 zeroed OK; align 3 NULL,
  errno 0); zone_realloc(z,NULL,0) and zone_calloc(z,0,0) non-NULL; 14 sizes
  each add one zone block and one mstats chunk, malloc_size==good_size,
  batch blocks/size_in within [n*req,n*good]; typed realloc grow keeps
  contents, max size NULL+ENOMEM, type_posix_memalign align 1 EINVAL;
  fork inherits thread options 0x400/0x800/2^62 (parent kept, nested fork,
  child change isolated, new thread starts at 0).
- Purgeable zone: version >= 12 and every vtable slot up to introspect
  non-NULL; calloc zeroed, valloc page-aligned, claimed_address crosses
  zones, statistics include it; pinned size(64B block)=0 and
  blocks_in_use not positive.
- printf4: 12 more malloc_printf formats (widths/flags/length modifiers,
  %y bounds and huge, NULL %s, 1KB %s, %llu max, %%) print empty text on
  the host; Eden matches.

## C238 breadth 22 (successor of C234)
- Probe tools/tests/C238-probe.c, goldens C238-probe{,.scribble}.host.txt:
  C234 corpus + 9 groups (type_ops2, registry_stats2, purgeable_vtab2,
  align5, threadopts5, fork_vis2, printf3, mstats2, msl3); 2356 pinned
  keys per env, 162 new; two identical host runs each (e72a28c5 /
  009aaa03). Host --check-e PASS 2356/2356 against dcf0328e; no library
  change.
- New pinned facts: posix_memalign 2^20/2^32 OK, 2^48/2^63 ENOMEM,
  non-pow2 12/48/4096+8 EINVAL; aligned_alloc 64/128 OK, 64/100 and
  16/15 NULL; zone_memalign 2^20/2^32 OK, 2^48 NULL+ENOMEM; a new
  pthread starts at thread options 0 and fork inherits 0x400/0x800/2^62;
  created-zone blocks/size visible in the child and child alloc/free
  leaves parent statistics intact; batch statistics delta/restore;
  from_ptr of small/large interior, valloc end and batch blocks; typed
  realloc grow keeps contents, realloc(p,0) non-NULL; typed
  malloc_with_options align 0/1/2/4096 and clear at size 0; mstats
  relations after malloc/calloc/free; 8 more malloc_printf formats.
- Unpinned observations: purgeable-zone version (Eden 12, host 16) and
  the vtable slots newer than 12 (malloc_with_options, typed); host
  zone_locked traps (SIGTRAP); MSL reader family (obs only).
- Guest: r1 FAIL 2355/2356 (only ts0.zeroed, an out-of-bounds read of a
  size-0 block); fixed the probe and r2 PASS warm (BULKTEST3, probes
  2/2, C226-PASS 2356/2356 base and MallocScribble=1); promoted to
  sysroot-arm64.

## C234 breadth 21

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
