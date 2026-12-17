# libsystem_info - rolling compat notes

- C326 (97 host-pinned lines, PASS) is the latest; C321 (90) came before.
- C326 probe tools/tests/C326-infoprobe.c, harness tools/tests/C326-build.sh,
  golden tools/tests/C326-infoprobe.host.txt (two identical host runs, sha
  a4069869), --check-host PASS 97. SYSROOT build/sysroot-C326.
- C326 guest: req-run warm PASS (BULKTEST 2026-12-17 10:37:36, 5s):
  C326-CHECK PASS 97, 3 artifacts (probe c5045316, golden a4069869,
  libsystem_info.dylib 141cef63 = lane build with the _mdns_init fix).
  The first run failed only S0pw-ok: host errno=1234 after a successful
  getpwnam("root"), guest errno=0; a diagnostic guest run (C326-errnodiag,
  scratch out/C326) showed only the first si_search() clears errno.
- Host-pinned fix: lookup.subproj/mdns_module.c _mdns_init opened
  /etc/.mdns_debug then set errno=0 with no restore, so the one-time
  search-module init clobbered the caller's errno. errno is now saved at
  entry and restored at exit (arch-neutral, nothing else changed).
  Promoted to sysroot-arm64.
- C326 families on top of C321: N RPC clnt_sperrno/clnt_spcreateerror text,
  authnone/authunix creation and xdr_authunix_parms; O XDR encoder corners
  (primitive widths, opaque/bytes/array/string limits, netobj, pointer and
  reference forms, unions, vectors, memory-stream bounds, record stream
  framing, stdio round trip); P _si_ module SPI (module lookup/name/version,
  item validity/retain, list iteration/reset/retain, file-module user/group/
  host lookups, netgroup miss); Q mbr SID/string and uuid string round
  trips, bad and overlong SIDs, identifier conversions; R getifaddrs deep
  invariants (sockaddr_dl index/name, ifa_data, contiguous netmasks,
  family/port pairing, lo0 v4/v6, if_nameindex cross-agreement);
  S errno/h_errno preservation on success and miss, resolver byte helpers
  (_getshort/_getlong), _gai_serv_to_port numeric/service.

- C321 (90 host-pinned lines, PASS) is the latest; C316 (82) came before.
- C321 probe tools/tests/C321-infoprobe.c, harness tools/tests/C321-build.sh,
  golden tools/tests/C321-infoprobe.host.txt (two identical host runs, sha
  7a00901c), --check-host PASS 90. SYSROOT build/sysroot-C321.
- C321 guest: req-run warm PASS (BULKTEST3 2026-12-17 09:23, 6s):
  C321-CHECK PASS 90, 3 artifacts (probe 1de8aa61, golden 7a00901c,
  libsystem_info.dylib c165fce9 = fresh build of the lane source). No
  host-pinned bug surfaced, so no source change; the sysroot-arm64 baseline
  (388bad3a) stays.
- C321 families on top of C316: getpwnam_r/getpwuid_r bufsize 0/1/min/below
  ERANGE and miss shapes (unknown/empty/600-char/NULL name/NULL buf);
  getaddrinfo AI_V4MAPPED+ALL cross-family, AI_PASSIVE, AI_CANONNAME,
  AI_NUMERICSERV, bad family, AF_UNIX and bad-family getnameinfo; the netdb
  _r presence matrix; getservbyport proto case and edge ports; getifaddrs
  flag/ioctl/family/link invariants and repeat stability; netgroup
  empty/long/post-end/restart; mDNS and dns_configuration symbol presence;
  DirectoryService edges via files (root cache pointer, unknown/empty/uid
  -1, by-name/by-gid group, nobody's group); fork safety of pwent/servent/
  ifaddrs/membership and threaded lookups; getusershell/setusershell
  rewind/dup/exhaustion; getlogin/getlogin_r error and buffer consistency;
  ttyslot no-tty/pipe/stdin-redirect; mbr id/name/uuid round trips.
- C321 build note: the worktree sparse checkout needed BSD/usr.sbin/
  mDNSResponder (dns_sd.h), BSD/usr.sbin/configd and BSD/sbin/launchd for the
  libsystem_info build; the lib build then passed with the existing shim
  os/log.h and atomic shim.

- C316 (82 host-pinned lines, PASS) came before; C311 (187) before it.
- C316 probe tools/tests/C316-infoprobe.c, harness tools/tests/C316-build.sh,
  golden tools/tests/C316-infoprobe.host.txt (two identical host runs, sha
  f04e68e0), --check-host PASS. SYSROOT build/sysroot-C316.
- C316 guest: req-run warm PASS (BULKTEST2 2026-12-17 08:34):
  C316-CHECK PASS 82, 3 artifacts (probe db40c711, golden f04e68e0,
  libsystem_info.dylib 388bad3a). The earlier r1 (BULKTEST3 08:23, probe
  built before the B21 normalization) failed B21unknown: host n_eq1=1 vs
  guest 2. No library change.
- C316 families on top of C311: passwd/group setpassent/setgroupent and
  iterator/lookup interleave; getgrouplist exact/short buffers,
  getgrouplist_2 and getgroupcount; netdb family/case/malformed corners;
  servent/protoent set*ent(0) rewind; getaddrinfo/getnameinfo service and
  flag corners; getipnodeby* matrix; netgroup miss/long/post-end; dnsinfo
  key; ifaddrs lengths and ifmaddrs; fork safety of grent/protoent; threaded
  _r lookups; uuid/ether malformed forms; in6addr constants; XDR round
  trips; kvbuf round trips.
- B21unknown accepts both host-observed DirectoryService shapes for an
  unknown user: [basegid,-1] when DS answers, [basegid] when DS is
  unreachable (probe shells in the agent sandbox have no DS; dscl returns
  eServerError and getpwuid(getuid()) fails there). The guest's file module
  returns the -1 sentinel, matching the DS-answering host.

- C311 (187 host-pinned lines, PASS) came before; C305 (204) before that.
- C311 probe tools/tests/C311-infoprobe.c, harness tools/tests/C311-build.sh,
  golden tools/tests/C311-infoprobe.host.txt (two identical host runs, sha
  de1f27e6), --check-host PASS 187. SYSROOT build/sysroot-C311.
- C311 guest: req-run warm PASS (BULKTEST3 2026-12-17 07:45):
  C311-CHECK PASS 187, 3 artifacts (probe 5123d9fe, golden de1f27e6,
  libsystem_info.dylib 388bad3a). No library change: no host-pinned bug
  surfaced.
- C311 families on top of C305: passwd/group enumeration and rewind,
  getpwent after endpwent, gr_mem termination; getgrouplist buffer edges and
  membership uuid round trips; netdb named lookups and pwd/grp _r buffer
  matrix; servent/protoent stayopen continuation, named lookup keeps the
  iterator position, setservent rewind and after-end restart; getaddrinfo flag
  corners (AI_NUMERICHOST/AI_NUMERICSERV name forms, AI_V4MAPPED/AI_ALL alone,
  AF_UNIX, NULL node, 65536/-1 services, raw icmp, family mismatch);
  gethostbyname2 family matrix and hostent alias/addr termination;
  gethostbyaddr short/mixed lengths; netgroup long names and post-end state;
  dnsinfo/mdns presence; ifaddrs/if_nameindex churn; fork safety of the
  pwent/servent iterators; concurrent getpwnam/getaddrinfo/getservbyname vs
  serial; uuid/ether_addr; symbol presence matrix (incl. the absent netdb _r
  family).
- Not host-pinnable unprivileged: initgroups (EPERM on the host), interface
  up/down churn, dnsinfo config parsing (the guest's provider is
  libsystem_configuration, not libsystem_info): presence only.

- C305 (204 host-pinned lines, PASS) is the latest; C296 (480) came before.
- C305 probe tools/tests/C305-infoprobe.c, harness tools/tests/C305-build.sh,
  golden tools/tests/C305-infoprobe.host.txt (two identical host runs, sha
  aad2d546), --check-host PASS 204. SYSROOT build/sysroot-C305.
- C305 guest: req-run warm PASS (BULKTEST3 2026-12-17 07:02):
  C305-CHECK PASS 204, 3 artifacts (probe, golden, libsystem_info.dylib
  388bad3a). r1 FAIL (BULKTEST) had 3 diffs: A10pw-root-ptr same=0,
  A14pw-name-id same=0 again=0, A54ufu-vs-pw same=0 (golden all 1).
- C305 families on top of C296: A lookup module caches and file-first paths
  (uid/gid below and above 500, pointer stability, interleaved lookups, _r
  buffer matrix); B netdb _r iteration and errno; C getaddrinfo hints matrix
  (AI_ADDRCONFIG/V4MAPPED/AI_NUMERICSERV); D getnameinfo salen and short
  buffers; E netgroup parsing; F dnsinfo/mdns presence; G ifaddrs/
  if_nameindex edges; H ns_* and res_nopt corners; I uuid/rhosts leftovers.
- Host-pinned fix (arch-neutral, x86_64 paths untouched): libinfo.c
  getpwuid's file-first path (uid<500) now consults and fills the search
  "cache" module item cache, so a repeated lookup by id or name returns the
  same item like the host; user_from_uid returns pw->pw_name (host A54;
  replaces C296's static copy, which would hide the sharing), unknown ids
  keep the shared numeric buffer. Promoted to sysroot-arm64.
- Host-pinned facts worth keeping: getpwuid(0), getpwnam("root") and
  user_from_uid(0) share one cached item; getpwuid(0) and getpwuid(-2) are
  distinct items and both stay valid (cache holds 20 per category).

- C296 (480 host-pinned lines, PASS) is the latest; C289 (298) came before.
- C296 probe tools/tests/C296-infoprobe.c, harness tools/tests/C296-build.sh,
  golden tools/tests/C296-infoprobe.host.txt (two identical host runs, sha
  977cbb31), --check-host PASS 480. SYSROOT build/sysroot-C296.
- C296 guest: req-run warm PASS (BULKTEST 2026-12-17 06:08):
  C296-CHECK PASS 480, 3 artifacts (probe, golden, libsystem_info.dylib
  82b64fb1). r1 FAIL had one diff, T30ufu-ptr-known same=0 nou-same=0.
- C296 families on top of C289: N _r buffer/errno matrix; O gai/gni service
  and flag corners; P netdb aliases and malformed names; Q ifaddrs/
  if_nameindex round trips; R remaining inet_* conversions; S ns_* parser
  corners; T hosts_access presence, netgroup miss, uuid, id-pointer caches;
  U malformed pwent/grent.
- Host-pinned fixes (arch-neutral, x86_64 paths untouched):
  file_module.c user/group name match is case-insensitive (host U2upper,
  U9mixed-case, U10gr-upper find entries; services/protocols stay
  case-sensitive per P9/P15/P16); libinfo.c user_from_uid returns the same
  pointer for a repeated known id (T30; the name is copied, so it cannot
  dangle when getpwuid releases its item). Promoted to sysroot-arm64.
- Host-pinned facts worth keeping: getpwuid for uid<500 goes straight to the
  file module and bypasses the search-module item cache, which is why the
  user pointer was unstable while group_from_gid was already stable.

- C289 (298 host-pinned lines, PASS) came before.
- C289 probe tools/tests/C289-infoprobe.c, harness tools/tests/C289-build.sh,
  golden tools/tests/C289-infoprobe.host.txt (two identical host runs, sha
  3d985dd4), --check-host PASS 298. SYSROOT build/sysroot-C289.
- C289 guest: req-run warm PASS (BULKTEST3 2026-12-17 04:22/04:23):
  C289-CHECK PASS 298, probe overlaid, no library change
  (libsystem_info.dylib baseline 29cb8225). r1 had 4 environment diffs
  (self uid/gid, host nogroup -1, /etc/services order), fixed in the probe.
- C289 families on top of C281: A EAI_* matrix, B _r export presence +
  grgid_r/pwnam_r edges, C pwent/grent iteration, D getgrouplist, E
  user_from_uid/group_from_gid + cache stability, F if_nameindex, G inet_*
  edges, H hstrerror/herror, I dn_expand malformed, J res_mkquery/res_nopt/
  ns_initparse, K hosts/services/protocols, L ether_* errors, M uuid edges.
- Host-pinned facts worth keeping: user_from_uid/group_from_gid cache known
  ids (same pointer; survives other lookups) and use one shared numeric
  buffer for unknown ids, NULL when nouser/nogroup is non-zero; getpwnam_r/
  getgrgid_r return ERANGE for bufsize 0 and 1; getgrouplist with ngroups 0
  returns 0; getservbyname(name, NULL) returns the first /etc/services match
  so its proto depends on file order; inet_pton(AF_INET) accepts leading
  zeros and (AF_INET6) a %scope suffix; inet_neta(0x7f000001) is "127.1";
  inet_net_pton(AF_INET6, "2001:db8::/32") fails ENOENT while "::1" is 128;
  dn_expand rejects forward pointers and 256-byte names (EMSGSIZE); res_nopt
  needs 11 bytes; uuid_parse needs exact hyphenated length (no braces).
- initgroups cannot be host-pinned unprivileged (always EPERM on the host,
  succeeds in the root guest), so it is not in the probe; gethostent_r and
  the other netdb _r variants are not exported by host libsystem_info (the
  probe pins that presence bit instead).

- C281 (189 host-pinned lines, PASS) came before; C272 (327) came before
  it, C267 (191), C263 (223), C258 (248), C254 (222), C250 (199), C143 (115).
- C281 probe tools/tests/C281-infoprobe.c, harness tools/tests/C281-build.sh,
  golden tools/tests/C281-infoprobe.host.txt (two identical host runs, sha
  ddd92cfe), --check-host PASS 189. SYSROOT build/sysroot-C281.
- C281 guest: req-run warm PASS twice (BULKTEST2/BULKTEST3, 2026-12-17):
  probe 1/1 matched, 189 checks, libsystem_info.dylib 29cb8225 overlaid.
- C281 groups on top of C272: G getaddrinfo AI_* corners (AF_UNSPEC,
  socktype/protocol pairings, V4MAPPED/ALL, ADDRCONFIG, service clashes);
  B gethostbyname2 family matrix, gethostbyaddr edges; P netdb _r buffer
  edges (0/1/64/1024) + errno, iterator ends; M pwnam/grnam edges, mbr uuid
  conversions and membership; I ifaddrs invariants (lo0, AF_LINK lengths,
  netmask family, freeifaddrs(NULL)); R res_nsearch search walk against a
  local UDP listener (order, ndots, trailing dot, RES_DNSRCH, overlong);
  D dn_comp/dn_skipname boundaries; H herror remaining codes; S servent/
  protoent iteration; E ethers.
- C281 r1 FAIL (8 diffs, read in 5 BULKTEST results): P15 grgid-neg was the
  host's nogroup gid -1 (environment, dropped from the probe); M12-M14
  mbr_uuid_to_id of a non-compat UUID returned EIO instead of ENOENT;
  M15-M17 mbr_check_membership_ext returned EIO instead of the files-based
  answer; M19 an unknown gid encoded the group compat prefix instead of
  aaaabbbbccccddddeeeeffff. Fixes all in membership.subproj/membership.c
  (arch-neutral, x86_64 paths untouched, !DS_AVAILABLE paths kept); r2 PASS.

- C272 (327 host-pinned lines, PASS); C267 (191) came before
  it, C263 (223), C258 (248), C254 (222), C250 (199), C143 (115).
- C272 probe tools/tests/C272-infoprobe.c, harness tools/tests/C272-build.sh,
  golden tools/tests/C272-infoprobe.host.txt (two identical host runs, sha
  af17672b), --check-host PASS 327. SYSROOT build/sysroot-C272.
- C272 guest: req-run warm PASS (BULKTEST3, 2026-12-17): probe 1/1 matched,
  327 checks, libsystem_info.dylib be2041d3 overlaid.
- C272 groups on top of C267: A gethostbyname/getaddrinfo AI_* matrix;
  S service/protocol edges; N if_nameindex ordering invariants;
  H herror/hstrerror remaining codes; P netdb _r ERANGE, getpwuuid/getgruuid,
  mbr uuid mapping; U ethers edges + uuid_t helpers; R resolver wire encoders
  (res_nmkquery/res_nopt/dn_expand, no network).
- C272 r1 FAIL (6 diffs, warm): A21mapped-all guest 2 vs host 4 addresses
  (_gai_simple skipped AF_INET for AF_INET6+AI_V4MAPPED); N1 interface count
  is environment, probe now drops n; P13/P14/P16/P17 getpwuuid/getgruuid of
  the root compat uuid returned NULL (file_module had no byuuid; now maps
  via mbr_uuid_to_id). Fixes in lookup.subproj/si_getaddrinfo.c and
  lookup.subproj/file_module.c; r2 PASS.
- Build note: the SDK os/log.h (libsystem_trace/log.h) lacks os/base.h and
  the os_log_t/os_log_type_t/OS_LOG macros, so libsystem_info did not
  compile; C272-build.sh generates a shim os/log.h (-isystem) and keeps the
  baseline's atomic-shim exports. Export set verified equal to the baseline.

- C267 probe tools/tests/C267-infoprobe.c, harness tools/tests/C267-build.sh,
  golden tools/tests/C267-infoprobe.host.txt (two identical host runs, sha
  0a3f694d). SYSROOT build/sysroot-C267.
- C267 guest: req-run warm PASS (BULKTEST3, 2026-12-17): probe 1/1 matched,
  191 checks, no library change (libsystem_info.dylib baseline 0119b6af).
- C267 groups: E ethers; T IPv6 extension headers (inet6_opt_* builder and
  error returns, inet6_rth_* space/init/add/segments/getaddr/reverse, the
  inet6_rthdr_* cmsg aliases, legacy inet6_option_*); X herror edges; B BIND
  name API (ns_name_* pton/ntop/unpack/pack/compress/skip/rollback, dn_comp,
  res_hnok/ownok/mailok/dnok, ns_makecanon/samename, ns_format_ttl/parse_ttl);
  O hostent iterator invariants and servent/protoent stayopen vs default;
  F fsent invariants; V rpcent invariants; M getnameinfo NI_NAMEREQD on
  loopback v4/v6, AF_UNIX EAI_FAMILY, AI_CANONNAME numeric node, service
  socktype matrix; I getifaddrs cross-entry invariants.
- Host SDK 26 no longer exports getfsbyname, h_errlist or h_nerr, so those
  cannot be host-pinned and are not in the probe.
- C267 notes: setservent stayopen does not change the iterator position
  after a getservbyname scan; inet6_rthdr_getaddr is 1-based (index 0 is
  NULL); inet6_opt_append with a NULL databufp crashes on macOS, so that
  edge is not pinned.
- C263 (223 host-pinned lines) was the latest before C267; C258 (248) came
  before it, C254 (222) before that, C250 (199), C143 (115).
- C263 probe tools/tests/C263-infoprobe.c, harness tools/tests/C263-build.sh,
  golden tools/tests/C263-infoprobe.host.txt (two identical host runs, sha
  aeedf580). SYSROOT build/sysroot-C263.
- C263 groups: R resolver wire via res_nquery/res_nsend against a local
  UDP+TCP listener (EDNS0 OPT size/version/DO, TC truncation fallback to
  TCP, retry after a dropped datagram, SERVFAIL retry, NXDOMAIN, RES_USEVC,
  RD bit, FORMERR+EDNS0 retry, res_nsend); N legacy netdb iterators; P
  getpwent/getgrent + getpw*_r/getgr*_r ERANGE (min buffer, one short); H
  HOSTALIASES edges (host reference ignores it); A getaddrinfo NULL
  node/service, odd hints, fd-exhaustion path, async SPI EAI_SYSTEM entry;
  S full gai_strerror sweep [-70000,70000]; I if_indextoname bounds,
  if_nametoindex edges, freeifaddrs(NULL); G setnetgrent/getnetgrent/
  innetgr.
- Known environment gap: the guest image has no /etc/networks (macOS ships
  loopback 127), so N22netbyname/N24netent differ in the guest; the checker
  reports them as a NOTE, never a silent pass. No libsystem_info bug.
- C263 r1 (warm, BULKTEST): FAIL line 72/74/189 because the staged probe and
  golden were stale relative to the source (checker note for N22/N24 not in
  the binary; A29 golden had errno from an older emit). Rebuilt golden from
  two identical host runs, restaged, r2 PASS twice (warm, BULKTEST2/3):
  PASS 223 notes=2, only N22netbyname/N24netent. No lib bug, no code change.
- C258 probe tools/tests/C258-infoprobe.c, harness tools/tests/C258-build.sh,
  golden tools/tests/C258-infoprobe.host.txt (two identical host runs, sha
  951f6177). SYSROOT build/sysroot-C258.
- C258 groups, all host-pinned and all matching in the guest (PASS 248
  notes=0, r1 warm, BULKTEST2):
  - A getaddrinfo flags: AI_NUMERICHOST/AI_NUMERICSERV, AI_V4MAPPED/AI_ALL,
    AI_ADDRCONFIG, AI_CANONNAME, bad flag, socktype/protocol matrix.
  - B getnameinfo numeric matrix, NI_NUMERICHOST|NI_NUMERICSERV, MAC/link
    formatting, EAI_OVERFLOW at exact and one-short buffer sizes.
  - C getipnodebyname/getipnodebyaddr/freehostent: v4/v6, AI_V4MAPPED,
    AI_ALL, AI_ADDRCONFIG, numeric and hosts names, bad family, free(NULL).
  - D _r forms via dlsym: getservbyport_r/getprotobynumber_r/
    gethostbyaddr_r/getproto*_r are not Darwin exports; exported ones
    plus getpwnam_r/getgrnam_r ERANGE.
  - E getifmaddrs invariants: AF_LINK entries, ifma_name/addr pairing,
    IFF_UP|IFF_MULTICAST|IFF_LOOPBACK, identical second enumeration.
  - F if_nameindex ordering: ascending unique indexes, lo0 first,
    termination, if_indextoname round trip, if_freenameindex.
  - G res_search ndots/search-order/domain via res_nsearch against a local
    UDP listener (12 cases: dot vs ndots, RES_DNSRCH on/off, empty/root/
    none search lists, query names logged).
  - H herror/hstrerror text for -2..6 and 42, herror stderr text and
    h_errno updates.
  - Q mDNS module path for .local/.invalid names, whitelisted in the
    checker for the guest's missing mDNSResponder (no note hit this run).
  - T concurrent getaddrinfo/getnameinfo across threads, results equal
    to the serial reference.
- C258 guest result: REQ-RUN C258 r1 PASS (warm, BULKTEST2). No host-pinned
  bug surfaced, so no code change: libsystem_info.dylib stays the baseline
  0119b6af.
- C258 hybrid aid (--hybrid: host probe over our staged dylib via
  DYLD_LIBRARY_PATH): E/F/G/H match the golden; A/B/C/D/Q/T differ or crash
  there because that mix is host libSystem + our lib, not a real
  environment. Not a gate.
- C254 probe tools/tests/C254-infoprobe.c, harness tools/tests/C254-build.sh,
  golden tools/tests/C254-infoprobe.host.txt (two identical host runs, sha
  1f98d990). Guest probe compiled against the ravynOS SDK headers, so the K
  layout lines really compare our headers. SYSROOT build/sysroot-C254.
- C254 groups, all host-pinned and all matching in the guest (PASS 222
  notes=0, r1 warm, BULKTEST2 and BULKTEST3):
  - I getifaddrs/freeifaddrs invariants: name/addr/sa_len/AF_LINK checks,
    consistent flags, lo0 127.0.0.1/255.0.0.0, ::1, IFF_UP|IFF_LOOPBACK,
    second enumeration identical, free(NULL) safe.
  - J if_nametoindex/if_indextoname/if_nameindex: lo0 round trip, ENXIO for
    missing/empty/16- and 17-char names, index 0 and 1000000, nameindex
    round trip and termination, if_freenameindex.
  - K netdb struct sizes/offsets (hostent, servent, protoent, netent,
    addrinfo, ifaddrs, sockaddr*, sockaddr_dl, if_nameindex) and EAI_/AI_/
    NI_/IFF_/RES_/h_errno constants.
  - R resolver state via the public BIND9 API (libresolv): res_init sets
    RES_INIT, res_mkquery header and question bytes (rd on/off, A/PTR),
    encoded-name limit exact 255 succeeds, 256 and a 64-byte label fail.
  - F freeaddrinfo edges: after a normal result the next lookup is
    identical, NULL is a no-op, AI_CANONNAME result, and an error path
    leaves *res untouched (rc is the only mDNS-dependent part).
  - G gai_strerror text for every EAI class plus 0, -1, 9999.
  - S files: well-known service/protocol lookups, by-port/number forms,
    iterator invariants, stayopen, hostent iteration, localhost.
  - P gethostbyname2: localhost v4/v6, numeric v4/v6, empty, .invalid,
    AF_UNIX, AF_LINK, family 0, broadcasthost, 250-char name.
- No host-pinned parity bug surfaced (hybrid host+our-lib run matched for
  I/J/G/K/R; the name paths cannot run in that mix), so no code change was
  needed: libsystem_info.dylib is the good baseline 0119b6af.
- C250 probe tools/tests/C250-infoprobe.c, harness tools/tests/C250-build.sh,
  golden tools/tests/C250-infoprobe.host.txt (two identical host runs, sha
  5cab41f5). SYSROOT build/sysroot-C250.
- C250 groups, all host-pinned:
  - A getaddrinfo edges: hosts-file names with AI_CANONNAME, NULL/empty node
    with AI_PASSIVE, service strings (+80, " 80", 080, 0x50, -1, empty,
    65535/65536), socktype/protocol matrix, family mismatch (AF_LINK, v4 node
    with AF_INET6), bad flags, scope ids.
  - N getnameinfo edges: hosts-file reverse names, NI_DGRAM service pairs,
    exact/one-short buffers (EAI_OVERFLOW), bad family/salen, AF_LINK
    `link#N` and MAC formatting plus EAI_MEMORY on a short host buffer.
  - D dn_expand on libsystem_info's own copy: pointer chains, loops, forward
    and out-of-range pointers, bad labels, truncation, exact buffer sizes,
    255/256-byte names, embedded bytes.
  - H hstrerror/herror text for -2..6, 42, 1000.
  - Q res_query/res_search through the mDNS module for .invalid names.
  - B gethostbyname/gethostbyaddr against the hosts file.
- Environment note (xl, not a library bug): in the guest the mDNS module path
  has no host mDNSResponder, so .invalid lookups can report a different
  h_errno than the host's HOST_NOT_FOUND.
- DarwinDirectory: the guest has no opendirectoryd; identity lookups fall back
  to files. C143 pinned the data-independent parts only.
- Host-only aid: --check-lib (DYLD_LIBRARY_PATH override of the built dylib)
  matches the golden for every non-crashing case; the getaddrinfo name path
  crashes in that hybrid environment (host libSystem + our lib), so it is not
  a gate.
