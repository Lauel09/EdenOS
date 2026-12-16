# libsystem_info - rolling compat notes

- C254 (222 host-pinned lines) is the latest; C250 (199 lines) came before it,
  C143 (115 lines) before that.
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
