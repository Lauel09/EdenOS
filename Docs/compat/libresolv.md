# libresolv - rolling compat notes

- C247 (273 lines, 36 new) is the latest; C235 (237 lines) PASSed before it.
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
