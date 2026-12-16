# libresolv - rolling compat notes

- C227 (91 lines) then C232 (186 lines, 95 new); this doc carries the latest facts.
- C232 golden sha a5ddef6b (two identical host runs); the C232 report/doc sha 74bc403d was stale.

- Successor of C227 (Docs/compat/C227.md, PASS 91 lines); does not
  redo C194-C227 slices. 186 golden lines now (95 new).
- Probe tools/tests/C232-infoprobe.c, host golden
  tools/tests/C232-infoprobe.host.txt (74bc403d, two identical host
  runs), harness tools/tests/C232-build.sh, SYSROOT
  build/sysroot-C232.
- New coverage groups, all host-pinned:
  - N ns_name_*: pton/unpack/pack/compress/skip/rollback/ntop and
    label-pointer edges, short buffers, escapes, advance counts.
  - P print helpers: ns_sprintrr/ns_sprintrrf (incl. zero-rdata RR
    format error), ns_format_ttl/ns_parse_ttl/ns_datetosecs sweeps,
    p_rcode/p_option/p_time/p_type/p_class/p_ttl, fp_query and
    fp_nquery framing.
  - R res_* helper breadth: res_nameinquery, res_getservers,
    res_queriesmatch, b64/sym/loc codecs, res_hostalias,
    p_class/p_type names, res_randomid ranges.
  - Q res_search/res_querydomain search-list paths: hit, no hit,
    empty name, trailing dot, bad class/type, h_errno/res_h_errno.
  - G gethostbyname/gethostbyname2/gethostbyaddr corners reachable
    on the host, numeric v4/v6 forms, NULL-name crash pins.
  - E res_send over TCP: TC truncation retry, use-vc, EDNS
    (res_nopt) query framing and extended-rcode reply, double TC.
- xl notes (guest PASS notes=4: X01, X04, X05, X09), measured:
  X01-X03 bitstring suffix and nscount are image resolver-config
  dependent (C224 O02/O11 family), normalized both sides;
  X04/X05 RES_RETRY* are honored only on the dnsinfo path
  (res_init.c:1204), the image uses resolv.conf; X09 the host
  libresolv binds dns_configuration_copy directly so the probe's
  interposer is visible to dlsym but never called, the image
  dlsyms it.
- INFO_NEEDED carried (never invented): res_getservername/
  res_getaddrinfo/fp_rrset absent in all installed SDKs;
  gethostbyname_r absent on host; dns_async_*/dns_server_list_*
  have no SDK header prototype (pinned only via in-repo Apple
  signatures).
- No libresolv source change this round: no new host-pinned bug;
  the probe passes against the current libresolv (4ae927c2) with
  only the documented xl notes. The baseline-good libresolv
  (7ab8a311) is stale and was overlaid in the request.
- Host gates: --check-host PASS 186 notes=0; --check-lib PASS 186
  notes=3.
- BULKTEST: r1 PASS warm 8s, probes 1/1 (C232-CHECK PASS 186
  notes=4). Artifacts probe f9e360c5, golden 74bc403d, libresolv
  4ae927c2, promoted into build/sysroot-arm64 under
  coord/buildlock.
- CANON gate: Phase 1 libSystem breadth (libresolv name/print/
  search/host/EDNS/TCP corners).
