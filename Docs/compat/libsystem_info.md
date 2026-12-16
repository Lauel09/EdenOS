# libsystem_info - rolling compat notes

- C250 (199 host-pinned lines) is the latest; C143 (115 lines) came before it.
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
