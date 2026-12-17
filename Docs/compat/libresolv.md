# libresolv - rolling compat notes

- C319 (765 lines, 63 new) extends C312; golden ea0c11f4 (two identical host
  runs), probe tools/tests/C319-infoprobe.c, harness tools/tests/C319-build.sh,
  SYSROOT build/sysroot-C319.
- C319 new groups, all host-pinned:
  - R9 RES_OPTIONS matrix beyond R8: edns0 rotate, use-vc trust-ad,
    no-tld-query inet6 dname, nibble/nibble2/bitstring suffixes, v6revmode
    single/both, prefix matches (rotateXYZ, edns0blah, ndots:2x, inet6xyz).
  - HE3 herror output formats (h_errno 0/1/2/4/unknown, NULL/empty/text).
  - DX3 dn_comp/dn_expand compression and length edges.
  - NP3 ns_initparse/ns_parserr malformed sections.
  - EO res_nopt EDNS buffer sizes and rdata boundaries.
  - RQ res_query/res_search continuation and error mapping.
  - SW res_send split-write and truncation corners.
  - TB3 TCP fallback reassembly and truncation more.
  - MT3 resolver reentrancy and fork safety.
- Host-pinned libresolv fixes: h_errno is a process-global on macOS
  (netdb.h extern int, not TLS). __res_vinit clears it (host res_init/
  res_ninit do); res_nquery and res_nquerydomain(NULL) clear the global but
  keep res_h_errno; the search entry keeps __h_errno_set; global res_query
  uses the non-resetting res_nquery_2 core.
- xl notes (host --check-lib PASS notes=5): X01-X03, X09 as before; R904
  bitstring: in RES_OPTIONS is the same bsuffix family as X01-X03.
- Host gates: --check-host PASS 765 notes=0; --check-lib PASS 765 notes=5.
- Regressions after the lib change: C312 --check-lib PASS 702 notes=4;
  C210 --check-lib PASS 185 notes=0.
- BULKTEST: r1 PASS warm 95s, probes 1/1 (probe 3173dc99, golden
  ea0c11f4, libresolv 32d088ca); promoted into build/sysroot-arm64
  under coord/buildlock.
- C312 (702 lines, 78 new) extends C306; golden 9d83b20b (two identical host
  runs), probe tools/tests/C312-infoprobe.c, harness tools/tests/C312-build.sh,
  SYSROOT build/sysroot-C312.
- C312 new groups, all host-pinned:
  - R8 RES_OPTIONS retransmit/retry/ndots parsing and clamps (timeout and
    attempts 0 and huge, ndots 99, non-numeric timeout, attempts -1, and a
    second res_ninit re-reading the changed env).
  - N5 malformed replies: qdcount 0, a 5-byte reply, a cut question, an
    ancount that lies (res_nquery still returns the header+question size),
    anslen 12 on NXDOMAIN and on an AA-only NOERROR.
  - TB2 TCP fallback: length prefix and body split across TCP writes, a
    zero-length reply, a half body, a wrong-id TCP reply, an OPT in the TCP
    reply (type 41, class = payload), a 652-byte TXT reply with anslen 512
    and 4096 (the TCP path returns 652 both times), a TCP reply that is TC
    again.
  - DX2 name pointer loops: self pointer, two-pointer loop, pointer past the
    end, a 50-link forward chain, dn_skipname on a self pointer, a 255-byte
    name vs one 2 bytes over, comp past eom, a zero-length message.
  - NP2 ns_parse corners: ancount lies (ns_initparse -1), TXT with two
    character strings, ns_name_unpack2 on a self pointer, ns_skiprr zero and
    oversized counts, every header flag bit through ns_msg_getflag.
  - EV2 config reload: two dns_open handles stay independent, a rewritten
    file is re-read by the next open, RES_OPTIONS and LOCALDOMAIN are
    re-read by a second res_ninit.
  - MT2 per-thread state across fork: a worker's ndots never becomes the
    main thread's; a child forked from a worker inherits ndots 9 and can
    res_init.
  - AA IPv6/AA-only answers: AAAA rdata for A and AAAA queries, AA-only
    NOERROR (h=4 NO_DATA) and NXDOMAIN (h=1), AA-only TXT, res_nsearch AAAA
    (success keeps the earlier h=1).
  - HE2 hstrerror text for -1..7 and the rcode h_errno matrix for A and TXT
    (NOERROR-empty/NO_DATA, NXDOMAIN, SERVFAIL, REFUSED, NOTIMP).
  - SY5 remaining function and data symbol presence.
  - Not pinned: a host res_nquery on a fresh res_ninit state clears h_errno
    on success, while the global _res path and a copied state keep it (host
    experiment); the rule was not understood, so no line pins it and no fix
    guesses it.
- Host gates: --check-host PASS 702 notes=0; --check-lib PASS 702 notes=4
  (X01-X03, X09 as in C306) -> no libresolv source change.
- Guest: REQ-C312-r1 PASS (warm, BULKTEST3, 2026-12-17 08:28) 702 checks,
  0 FAIL, notes=5 (X01-X04, X09: image resolver config differs from host).
- C306 (624 lines, 44 new) extends C300; golden 1b3bbf32 (two identical host
  runs), probe tools/tests/C306-infoprobe.c, harness tools/tests/C306-build.sh,
  SYSROOT build/sysroot-C306.
- C306 new groups, all host-pinned:
  - R7 res_state option corners: RES_INSECURE2 accepts a wrong-question reply
    and RES_INSECURE1 a wrong-source one (both rejected otherwise, h=2);
    RES_USEVC closes the TCP socket after res_nquery, RES_STAYOPEN keeps it
    open until res_nclose.
  - QB res_nquery answer-buffer edges: anslen 12 truncates, 11 and 0 are
    EINVAL, exact reply size vs one less.
  - DX dn_comp/dn_expand malformed names: bad label length, compression
    loop, pointer past end, root/empty name, exact and short buffers.
  - NP ns_parserr/ns_name_* record corners: section/count edges, OPT and A
    records, compressed rdata, ns_name_pton/ntop/unpack/pack round trips,
    ns_name_skip cross-section.
  - DQ resolver search/domain ordering through dns_open(file): bare
    `search` line, search then domain, repeated search lines append.
  - DI automatic EDNS0 OPT interactions: OPT class follows anslen (512,
    1232 with RES_USE_DNSSEC), OPT is not counted in the answer count,
    res_nopt_rdata option length.
  - HF h_errno/errno state across fork: a child's h_errno/errno changes do
    not leak back to the parent.
  - MT _res mutex and per-thread state: eight concurrent threads get eight
    distinct zeroed states, a thread never changes the main _res, an exited
    thread's state is fresh for the next.
  - SY4 remaining symbol presence for the res_9_* helper aliases.
- Host-pinned bug fixed in Libraries/Libsystem/libresolv (new libresolv
  a1222718): dns.c _pdns_file_open passes no NULL value to _pdns_build:
  a resolv.conf key with no value (bare `search`) is skipped (the guest
  crashed, the host keeps no search entries).
- Host gates: --check-host PASS 624 notes=0; --check-lib PASS 624 notes=4
  (X01-X03, X09 as in C300).
- BULKTEST3 r1 PASS warm 27s, probes 1/1, 3 artifacts overlaid (guest
  C306-CHECK PASS 624 notes=5: the same documented image-config diffs).
  Promoted under coord/buildlock into build/sysroot-arm64: probe 81d6ca53,
  golden 1b3bbf32, libresolv a1222718.
- C300 (580 lines, 69 new) extends C293; golden c3fae498 (two identical host
  runs), probe tools/tests/C300-infoprobe.c, harness tools/tests/C300-build.sh,
  SYSROOT build/sysroot-C300.
- C300 new groups, all host-pinned:
  - NG ns_get16/get32/put16/put32 bytes and the full _ns_flagdata mask/shift
    table.
  - NU2 ns_name_unpack2 plain/compressed/bad-pointer/root/short-buffer; its
    last argument is the unpacked length, not a pointer offset.
  - MC ns_makecanon forms (already-canonical, empty, "a..b", over-long);
    SD ns_samedomain/ns_subdomain/ns_samename matrix (empty names, root).
  - LO loc_aton/loc_ntoa round trips (N/S/E/W, negative altitude, missing
    fields) and bad input; B6 b64_ntop lengths 0-5 and small buffer,
    b64_pton padding/newline/invalid/tiny-target forms.
  - SP ns_sprintrr output for A/MX/TXT/CNAME/OPT plus a short buffer, and
    ns_sprintrrf from parsed rdata.
  - PQ p_query and fp_query output on a message exactly PACKETSZ long
    (ns_initparse requires msg == eom), fp_nquery lengths 11/0.
  - PN res_protocolname/res_servicename and res_buildprotolist/
    destroyprotolist/destroyservicelist lifecycle; unknown protocol prints
    its number, unknown service falls back to getservbyport.
  - HA hostalias() and res_hostalias() against a HOSTALIASES file (hit,
    second entry, miss).
  - EV dns_open(file) precedence: LOCALDOMAIN does not apply to an explicit
    file, and the last search/domain line wins.
  - T4 thread-local _res lifecycle: a new thread starts zeroed (no ext),
    and a thread's res_ninit/res_ndestroy leaves the main _res untouched.
  - N4 res_nquery/search/querydomain return+errno+h_errno mapping, and
    res_nsend with anslen equal to / one less than the reply.
  - SY3 remaining symbol edges: p_*_syms tables, _ns_flagdata,
    _res_9_h_errno_set, __res_9_state, hostalias_1/2, ns_sign*/unpack2
    helpers; irs_* are absent from the host SDK surface (presence 0).
- Host gates: --check-host PASS 580 notes=0; --check-lib PASS 580 notes=3
  (X04, X05, X09) -> no libresolv source change. BULKTEST warm runs r1 PASS
  twice (06:11, 06:19), same notes.
- C293 (511 lines, 34 new) extends C287; golden 11fe9833 (two identical host
  runs), probe tools/tests/C293-infoprobe.c, harness tools/tests/C293-build.sh,
  SYSROOT build/sysroot-C293.
- C293 new groups, all host-pinned:
  - DV dns_* utils: dns_print_handle and dns_print_reply output shapes
    (flags masks), dns_free_reply on parsed and bad buffers, dns_class/type
    names and numbers, dns_get/set_buffer_size.
  - DB res_debug: fp_resstat and res_pquery output for a scripted reply and
    an options-rich state.
  - TS ns_find_tsig on signed/unsigned/short messages; BY _getshort/
    _getlong/_putshort/_putlong byte helpers; TH fork + h_errno across it
    and thread ids; ND res_nsend argument edges (NULL query, qlen 0/1/11/12,
    qdcount 0, anslen 12/-1/512/65536).
  - FZ res_findzonecut2 on NXDOMAIN (trace only); SY2 symbol presence for
    the dns_*/ns_find_tsig/res_9_* helper aliases (gethostbyname_r absent).
- Host gates: --check-host PASS 511 notes=0; --check-lib PASS 511 notes=4
  (X01-X03, X09 as below) -> no libresolv source change.
- BULKTEST3 r1 PASS warm 40s, probes 1/1, 3 artifacts overlaid
  (C293-CHECK PASS 511 notes=5: X01-X04 image resolver config, X09).
  Promoted under coord/buildlock into build/sysroot-arm64: probe
  def049b5, golden 11fe9833, libresolv 7a2fc33e.
- C287 (477 lines, 33 new) extends C277; golden cd89c53c (two identical host
  runs), probe tools/tests/C287-infoprobe.c, harness tools/tests/C287-build.sh,
  SYSROOT build/sysroot-C287.
- C287 new groups, all host-pinned:
  - AP res_nametoclass/res_nametotype matrices (unknown names, CLASS/TYPE
    numbers, out-of-range values, empty), res_mailok classes,
    res_get_nibblesuffix/2/bitstringsuffix defaults (zero state, after
    res_ndestroy), NULL name to nametoclass/nametotype (crash pinned).
  - TH thread-local state lifetime: main thread is _res, two concurrent
    threads get distinct zero states and stay stable, a thread's res_ninit
    leaves the main _res untouched, res_ndestroy then res_ninit again works.
  - ND res_nsend edges: NULL query (crash pinned), qlen 0/11 (timeout),
    qdcount 0 (timeout), anslen 12 (EMSGSIZE) / 65536 (full reply) / -1
    (EINVAL), closed UDP port (ETIMEDOUT) and TCP port (ECONNREFUSED),
    RES_IGNTC returns the TC reply, NULL state (crash pinned).
  - CF dns_open(file) edges: ndots 99 clamps to 15, ndots -5 acts as 0, the
    last options line wins, CRLF leaves the CR in the search domain, tabs give
    one domain per search line, ten search entries, five nameservers cap at
    MAXNS, non-numeric and >65535 port values.
- Host-pinned bugs fixed in Libraries/Libsystem/libresolv (new libresolv
  9e0a6aa4):
  - res_debug.c res_nametoclass: an out-of-range CLASS<n> keeps its truncated
    numeric value (CLASS65536 -> 0, success 0); only non-numeric unknown
    strings fall back to IN.
  - res_init.c res_build: nameservers beyond MAXNS are ignored (ext holds
    MAXNS entries; five nameservers overflowed it and nscount was 5, host 3).
- Host gates: --check-host PASS 477 notes=0; --check-lib PASS 477 notes=3
  (X04, X05, X09 as below).
- BULKTEST r1 PASS warm 23s, probes 1/1, 3 artifacts overlaid (guest
  C287-CHECK PASS 477 notes=4: X01, X04, X05, X09; probe c9c901a1, golden
  cd89c53c, libresolv 9e0a6aa4); promoted into build/sysroot-arm64 under
  coord/buildlock.
- C277 (444 lines, 34 new) extends C268; golden 64ad5aad (two identical host
  runs), probe tools/tests/C277-infoprobe.c, harness tools/tests/C277-build.sh,
  SYSROOT build/sysroot-C277.
- C277 new groups, all host-pinned:
  - RN res_nameinquery/res_queriesmatch: matching name/type/class, compressed
    second question, header-only and truncated messages, zero qdcount, update
    opcode, NULL name.
  - SE rcode -> h_errno mapping (REFUSED/NOTIMP/SERVFAIL/NXDOMAIN/NOERROR with
    no answer over res_nquery and raw res_nsend), silent-server timeout,
    nscount 0 (ESRCH), anslen 0 (EINVAL), NULL answer buffer: anssiz 11 ->
    EINVAL, 12 -> 12, 2048 -> 2048, nothing sent.
  - TF EDNS0 OPT is carried into the TCP retry after a truncated UDP reply
    (also with RES_IGNTC and RES_USEVC; arcount 1, OPT present).
  - TL __res_state(): same pointer on repeated calls, distinct per thread, main
    thread is the exported _res; a thread's state starts zeroed (options 0, no
    ext, _vcsock 0) and res_init() in a thread initializes only that thread's
    state, never the global _res. TL02 self-exec --fresh pins fresh _res.
  - RS symbol-name presence (res_9_* vs unsuffixed, __res_9_state, _res).
  - IO res_nisourserver address/port match matrix.
- Host-pinned bugs fixed in Libraries/Libsystem/libresolv (new libresolv
  b731038b):
  - res_send.c dns_res_send: a NULL answer buffer with anssiz >= NS_HFIXEDSZ
    returns anssiz without sending (host behavior); anssiz < 12 stays EINVAL.
  - res_data.c: __res_state() is per-thread (pthread key, destructor frees;
    main thread uses _res, other threads a zeroed calloc state) and the
    global-API functions (res_init/query/send/search/...) use it instead of
    &_res, so a thread never initializes or shares the global resolver state.
- Host gates: --check-host PASS 444 notes=0; --check-lib PASS 444 notes=4
  (X01-X03, X09 as below) -> both fixes verified against the new libresolv.
- BULKTEST: r1 PASS warm 35s, probes 1/1, 3 artifacts overlaid (probe
  02508d7c, golden 64ad5aad); an earlier r1 with the pre-hardening golden
  failed once then passed twice.
- C268 (410 lines, 18 new) is the previous one; C259 (392 lines) PASSed before it.
- C268 golden 4afc572b (two identical host runs), probe
  tools/tests/C268-infoprobe.c, harness tools/tests/C268-build.sh, SYSROOT
  build/sysroot-C268. The 392 C259 lines keep their order.
- C268 new groups, all host-pinned:
  - QE automatic EDNS0 in res_nquery: OPT appended (class = min(anslen,
    65535), DO with RES_USE_DNSSEC), FORMERR retry without EDNS sets
    RES_F_EDNS0ERR, a pre-set RES_F_EDNS0ERR suppresses OPT, OPT stays out
    of the answer count, anslen 65536 clamps to 65535.
  - MQ res_nmkquery matrix: qtype/qclass/opcode rows (status/update
    rejected, notify built like query), data forms for query/mx/txt,
    wire lengths 1/3/65/255/256.
  - RO RES_ROTATE: two servers alternate per query and stop rotating once
    the option is cleared; without it the first server is used.
- Probe environment: main() unsets launchd's XPC_FLAGS and re-execs (its
  value breaks host mDNS lookups and is cached at process start);
  start_srv2 retries its ephemeral TCP/UDP bind pair.
- Host gates: --check-host PASS 410 notes=0; --check-lib PASS 410 notes=4
  (X01-X03, X09 as below) -> no libresolv source change.
- BULKTEST PASS twice (BULKTEST2 16s, BULKTEST3 28s; warm, probes 1/1, 3
  artifacts overlaid; C268-CHECK PASS 410). Promoted under coord/buildlock
  into build/sysroot-arm64: probe 8a2f9304, golden 4afc572b, libresolv
  8bb8bc54 verified.
- C259 (392 lines, 76 new) PASSed before C268; C255 (316 lines) before it.
- C259 golden f987ef0f (two identical host runs), probe
  tools/tests/C259-infoprobe.c, harness tools/tests/C259-build.sh, SYSROOT
  build/sysroot-C259. The 316 C255 lines keep their order.
- C259 new groups, all host-pinned:
  - HC res_hnok/res_dnok/res_ownok character classes.
  - PO p_option bits 0..63.
  - NU ns_name_uncompress/ns_name_skip exact buffers.
  - DC dn_comp pointer boundaries 0x3ffe/0x3fff/0x4000, case-insensitive
    suffix reuse, dnptrs full/shifted.
  - RA res_nsearch ndots 0/15/2, root search entry, name==domain,
    RES_DEFNAMES/RES_NOTLDQUERY off, res_nquery root, res_nquerydomain
    "."/"".
  - TB res_send TCP fallback: TC reply over TCP, zero frame, wrong id,
    half frame, split length prefix, IGNTC with answer, no TCP listener,
    RES_USEVC, small anslen.
  - HE h_errno mapping and hstrerror strings.
  - GA getaddrinfo/getnameinfo, mDNS module for .invalid names.
- Host gates: --check-host PASS 392 notes=0; --check-lib PASS 392 notes=3
  (X04, X05, X09 as below) -> no libresolv source change.
- BULKTEST r1 PASS warm 20s, probes 1/1, 3 artifacts overlaid
  (C259-CHECK PASS 392 notes=4; the 4th is X01 bitstring suffix/nscount,
  the guest resolver config). Promoted under coord/buildlock into
  build/sysroot-arm64: probe 42df9b0d, golden f987ef0f, libresolv
  8bb8bc54 verified.
- C255 (316 lines, 43 new) PASSed before it; C247 (273 lines) before that.
- C255 golden 04eca241 (two identical host runs), probe
  tools/tests/C255-infoprobe.c, harness tools/tests/C255-build.sh, SYSROOT
  build/sysroot-C255. The 273 C247 lines keep their order.
- BULKTEST r2 PASS warm 15s, probes 1/1, 3 artifacts overlaid, two
  testers (r1 FAILed on L13 nscount: image resolver config; L13 now pins
  ndots+RES_INIT). Promoted into build/sysroot-arm64: probe cf54a19c,
  golden 04eca241, libresolv 8bb8bc54.
- C255 new groups, all host-pinned:
  - Z2 dns_open(file) search order: two search lines append; search beats
    domain whichever comes first; eight search lines are not truncated
    (dns_search_list_count n=8); root entry; domain with a trailing dot
    gives n=0; options ndots equal to the dot count puts the as-is name
    first (ndots:1/1 dot, ndots:2/2 dots).
  - O2 dn_expand/dn_skipname end-of-message: 14-bit pointer target
    0x3fff; a target label crossing eom makes dn_expand return the
    pointer length 2 with errno unchanged; name on the last byte / at eom
    / past it; eom==name and eom before name; exact and short buffer;
    dn_skipname full=5 cross=4 root=1 empty=0 at=0; pointer at eom-1.
  - V2 res_nopt: room exactly 11 works, 10 and 0 fail; arcount 0xffff
    wraps to 0; bytes before n0 untouched; RDLEN accumulation wraps past
    65535 (66008 -> 472).
  - J2 retry: NOERROR with no answer is not retried (one query, reply
    returned); always-wrong-id gets one query; retrans=0 retry=2 sends
    twice; retry counts attempts (retry=3 -> 3 queries, an answer on the
    4th is never seen; retry=1 -> 1 query).
  - H2 hostent: LOCALHOST case, localhost., inet_aton forms 127.1 /
    0x7f.1 / 0177.0.0.1, gethostbyaddr len 0/3 read the address anyway,
    NULL addr -> NO_RECOVERY(3), AF_UNSPEC / family 0 / 999 / family
    mismatch -> HOST_NOT_FOUND(1), trailing-space name.
  - L2 state: double res_nclose, res_nclose+res_ndestroy, a second
    res_ninit (pins ndots and the RES_INIT flag; nscount is image
    resolver config, not libresolv), res_ninit on 0xff garbage, and
    both calls on a zeroed state all survive.
- xl notes (host --check-lib PASS 316 notes=3: X04, X05, X09):
  RES_RETRY*/RES_RETRY_TIMEOUT are honored only on the dnsinfo path
  (res_init.c:1204); X09 the host binds dns_configuration_copy directly,
  the image dlsyms it. RES_OPTIONS/LOCALDOMAIN also apply only on the
  file path (res_init.c:1005/615), so they are not pinned as lines.
- C247 (273 lines, 36 new); C235 (237 lines) PASSed before it.
- C247 golden 31f611d3 (two identical host runs), probe
  tools/tests/C247-infoprobe.c, harness tools/tests/C247-build.sh, SYSROOT
  build/sysroot-C247. The 237 C235 lines keep their order.
- C247 new groups, all host-pinned:
  - Z dns_open(file) resolver-config parsing: domain vs search, six search
    entries, multi-word search line, comments/blank/leading blanks, port
    before/after nameserver, MAXNS servers (v4+v6), malformed and
    addr:port nameserver forms, ndots order, trailing-dot search entry.
  - B p_option names not covered by C235, RES_NOALIASES (HOSTALIASES),
    RES_DEFNAMES off (no search), RES_NOTLDQUERY (no final as-is try).
  - O dn_comp 14-bit pointer boundary (suffix at 0x3ff0 vs 0x4000),
    exact-size buffer, root/empty name, dn_expand pointer chain and
    end-of-message pointer, over-255-byte expanded name.
  - U res_nsearch ndots=1/2 order, trailing dot, root search entry,
    six-entry search list, global res_search.
  - V res_nopt payload 0/512/65535/65536/-1, minimal buffer, two OPT RRs,
    pre-set arcount, RES_USE_DNSSEC DO flag, res_nopt_rdata boundaries.
  - J1 no retry on SERVFAIL or NXDOMAIN.
- Host-pinned bug fixed: res_nopt (res_mkquery.c) used `anslen & 0xffff`
  (65536 -> 0); the host clamps to 65535 (65536/65537/70000 -> ffff,
  -1 -> ffff, -2 -> fffe). Now `putshort(MIN(anslen, 0xffff), cp)`.
  V01 pins it. New libresolv 8bb8bc54.
- xl notes (host --check-lib PASS notes=4: X01-X03, X09), measured:
  X01-X03 bitstring suffix: host dnsinfo config leaves it empty, the file
  path (image) uses the ip6.arpa default (res_init.c:604); X09 the host
  libresolv binds dns_configuration_copy directly so the probe interposer
  is visible to dlsym but never called, the image dlsyms it. X04/X05
  RES_RETRY* are honored only on the dnsinfo path (res_init.c:1204).
- Host gates: --check-host PASS 273 notes=0; --check-lib PASS 273 notes=4.
- BULKTEST r1 PASS warm 13s, probes 1/1, 3 artifacts overlaid
  (C247-CHECK PASS 273 notes=5; the 5th is X04 bnsc/nsc, the guest
  resolver config, same xl family as X01-X03).
- Promoted under coord/buildlock into build/sysroot-arm64: probe
  2267376c, golden 31f611d3, libresolv 8bb8bc54 verified.

## C235 history

- C235 (237 lines, 51 new); C232 (186 lines) PASSed before it.
- C235 golden 0806f63a (two identical host runs), probe
  tools/tests/C235-infoprobe.c, harness tools/tests/C235-build.sh, SYSROOT
  build/sysroot-C235. The 186 C232 lines are byte-identical.
- C235 new groups, all host-pinned:
  - A dn_comp/dn_expand/dn_skipname edges (compression loops, truncation,
    exact-size buffers, over-long labels/names) and res_hnok/res_ownok
    name classes (wildcards, escapes, dots, @ forms).
  - C ns_initparse/ns_skiprr/ns_parserr/ns_parserr2: section and count
    edges, short and over-big records, compressed rdata.
  - D ns_format_ttl/ns_parse_ttl/ns_datetosecs: unit overflow, invalid
    units, leap years, 14-digit date edges.
  - F res_setservers/res_getservers: zero/null/one/many, IPv6 with scope.
  - I res_nopt_rdata EDNS option data: append, duplicate, short buffer.
  - J UDP retry/timeout matrix against the scripted server (answer on
    n-th query, never answer, retry=0, retrans=0, RES_USEVC without a
    listener, wrong-id replies); the server encodes its query count in
    the reply address.
  - L res_hostalias alias-file edges: first match, novalue, other name,
    leading blanks/tabs, long line.
  - M res_nquerydomain name/domain combinations: hit, bad domain,
    trailing dot, empty domain, search-list.
- xl notes (host --check-lib PASS notes=3: X04, X05, X09), measured:
  X04/X05 RES_RETRY*/retry are honored only on the dnsinfo path
  (res_init.c:1204), the image uses resolv.conf; X09 the host libresolv
  binds dns_configuration_copy directly so the probe's interposer is
  visible to dlsym but never called, the image dlsyms it. The guest also
  notes X01 (bitstring suffix / nscount, image resolver config).
- INFO_NEEDED carried (never invented): irs_* and res_update are absent
  from this libresolv's SDK tbd export list; res_getservername/
  res_getaddrinfo/fp_rrset absent in all installed SDKs;
  gethostbyname_r absent on host; dns_async_*/dns_server_list_* have no
  SDK header prototype.
- No libresolv source change (no new host-pinned bug): the probe passes
  against the current libresolv (4ae927c2) with only the xl notes. The
  baseline-good libresolv (7ab8a311) is stale and is overlaid in the
  request.
- Host gates: --check-host PASS 237 notes=0; --check-lib PASS 237 notes=3.
- BULKTEST: r1 PASS warm 11s, probes 1/1 (probe e1257000, golden
  0806f63a, libresolv 4ae927c2); promoted into build/sysroot-arm64
  under coord/buildlock.
- CANON gate: Phase 1 libSystem breadth (libresolv dn_* / ns_msg / TTL /
  server-list / EDNS-option / retry / alias / querydomain corners).
