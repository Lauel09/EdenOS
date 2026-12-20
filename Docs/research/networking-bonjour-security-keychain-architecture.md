<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS Networking, Bonjour & Security/Keychain Architecture Specification (`arm64` + `amd64`)

**Track:** Research Track #7 (Slot #6 — Read-Only Architecture Specification)  
**Scope:** `Network.framework`, `CFNetwork`, `Foundation` URL Loading (`NSURLSession`), `SystemConfiguration` (`configd`/`ipconfigd`), Bonjour (`mDNSResponder`/`CFNetServices`/`NSNetService`), and `Security.framework` (`SecItem`/`securityd`, `SecTrust`, `SecKey`, TLS 1.3, `SecCode`)  
**Target Architectures:** Dual-arch parity — `arm64` (QEMU HVF + bare metal) and `amd64` (QEMU TCG/KVM + bare metal) via isolated `../build/sysroot-{arm64,amd64}`  
**Policy Compliance:** Upstream-First, Strictly Permissive Licenses (0 GPL/AGPL), Zero Duplicate Vendoring, EdenOS FREEDOM Policy (no Gatekeeper/AMFI/TCC/notarization lockdown)

---

## Executive Summary

A line-by-line audit of EdenOS's networking, service discovery, and security stack reveals that while the system already possesses impressive foundations — including a clean-room Mach MIG `configd`, Apple OSS `mDNSResponder-1096.100.3`, a `PF_ROUTE` dispatch source in `nw_path.c`, rich `SecItem` query matching in `SecEdenKeychain.c`, and a FREEDOM-aligned `SecCode` Mach-O signature parser — the stack suffers from **five systemic architectural splits** that break real macOS apps (Git/SSH, SwiftPM, Homebrew, Electron, WebKit, AppKit):

1. **Three-Way TLS Engine Fragmentation:** `Frameworks/Security/eden/SecEdenTLS.c` implements a hand-rolled C TLS 1.2/1.3 client (non-constant-time software GHASH, no X25519 key share, no ChaCha20-Poly1305, no HelloRetryRequest, no server TLS, no mTLS), `Libraries/Libsystem/libsystem_network/nw_tls_bridge.c` `dlopen`s `/usr/local/lib/libssl.3.dylib` (mismatching the static OpenSSL 3.0.18 built by `tools/build-sysroot-pcre-curl.sh`), and `libcurl.4.dylib` statically links OpenSSL 3.0.18 with HTTP/2, HTTP/3, and IDNA explicitly disabled.
2. **Broken `NSURLSession` / `CFNetwork` Transport:** `EdenHTTPSURLProtocol.m:117` and `CFNetworkEden.c:355` pass `extra_headers = NULL`, silently dropping `Authorization`, `Cookie`, `Accept`, and `User-Agent` headers on every HTTPS request. `NSURLCredentialStorage.m` and `NSHTTPCookieStorage.m` are 100% `NSUnimplementedMethod()` stubs.
3. **Split-Brain `SystemConfiguration` & Broken Reachability:** `SysApps/configd/configd.c` implements a real Mach MIG `configd`, yet `Frameworks/SystemConfiguration/EdenSC.c` ignores it completely and polls a separate `/var/run/eden_sc_store.plist` via a 20 ms `usleep` thread. Meanwhile, `nw_path.c:76-119` counts `lo0` (`IFF_LOOPBACK`) as a live interface and never checks the default route, reporting `nw_path_status_satisfied` even when offline.
4. **Disconnected Bonjour & `.local` Resolution:** `Frameworks/Foundation/NSNetService/bonjour.m:39-44` returns `NULL` for every `DNSService*` symbol on non-Windows, `Frameworks/CFNetwork/Makefile:20` omits the in-tree Apple OSS `CFNetServices.c`, `mDNSResponder` runs as root with `-debug`, and `libsystem_info/lookup.subproj/search_module.c:950-968` places `edenresolv` ahead of `mdns`, forcing `.local` lookups to time out on unicast DNS first.
5. **Plaintext Keychain & Ignored User Trust Settings:** `SecEdenKeychain.c:124-230` writes `~/Library/Keychains/login.keychain-db` in complete plaintext (`EDENKC01`) with no file locking or atomic rename, stores an unsalted SHA-256 hex digest in `<path>.pw` (`1476-1499`), and `SecEdenTrust.c:798-839` never consults user/admin `SecTrustSettings` during chain evaluation.

This specification defines a unified, upstream-first architecture anchored on **one shared OpenSSL 3.5 LTS (`Apache-2.0`) crypto/TLS engine** paired with `nghttp2` + `ngtcp2` + `nghttp3` + `c-ares` (`MIT`), in-tree `SQLite3` (`Public Domain`) for an encrypted `securityd` Keychain, in-tree `mDNSResponder` (`Apache-2.0`/`BSD-3-Clause`), and a `PF_ROUTE`-driven `configd`, decomposed into **four strictly disjoint work packages (`P8-NET-1..4`)** ready for parallel `arm64` + `amd64` execution.

---

## 1. Concrete EdenOS Codebase Audit

### 1.1 `Network.framework` (`Frameworks/Network/` & `Libraries/Libsystem/libsystem_network/`)

- **Build & Symbol Surface (`Frameworks/Network/Makefile:9-10`, `Frameworks/Network/Network.h`):**
  - Compiles `nw_core.c`, `nw_tls_bridge.c`, `nw_path.c`, `nw_connection.c`, and `EdenHTTPSURLProtocol.m`, symlinking `/usr/lib/libnetwork.dylib`.
  - `Network.h` declares `nw_endpoint_*`, `nw_error_*`, `nw_protocol_{tcp,udp,tls,ip}`, `nw_parameters_*`, `nw_content_context_*`, `nw_interface_*`, `nw_path_*`, `nw_path_monitor_*`, `nw_connection_*`, and `nw_listener_*`.
  - **Missing APIs:** No `nw_endpoint_create_bonjour_service`, `nw_browser_*`, `nw_browse_descriptor_*`, `nw_browse_result_*`, `nw_advertise_descriptor_*`, `nw_ws_*` (WebSockets), `nw_quic_*` (QUIC), `nw_framer_*`, or `nw_connection_group_*`.
- **TLS Bridge (`Libraries/Libsystem/libsystem_network/nw_tls_bridge.c`):**
  - `103-108`: Dynamically `dlopen`s `/usr/local/lib/libcrypto.3.dylib` and `/usr/local/lib/libssl.3.dylib` with host fallback `/opt/homebrew/opt/openssl@3/lib/...`. This mismatches `tools/build-sysroot-pcre-curl.sh`, which builds OpenSSL as static-only (`no-shared`) into `../build/openssl-{arm64,amd64}/prefix`.
  - `280-325`: `_nw_tls_client_create` sets `SSL_VERIFY_NONE` on OpenSSL and delegates peer verification to `SecTrustEvaluateWithError`, supporting TLS 1.2/1.3 min/max versions and SNI. However, it lacks ALPN (`SSL_CTX_set_alpn_protos` / `sec_protocol_options_add_tls_application_protocol`), OCSP stapling, TLS 1.3 session resumption/tickets, client mTLS (`sec_protocol_options_set_local_identity`), and DTLS.
  - `395-597`: `_eden_https_perform` is a blocking HTTP/1.1 client hardcoding `Connection: close` (`489-491`), with no connection pooling, no HTTP/2, no redirect following, no cookie handling, and no `Content-Encoding` (`gzip`/`deflate`) decompression.
- **Connection & Listener (`Libraries/Libsystem/libsystem_network/nw_connection.c`):**
  - `398-445`: Performs a blocking `getaddrinfo()` on the dispatch queue and iterates up to 8 resolved addresses strictly sequentially — no async DNS and no RFC 8305 Happy Eyeballs v2 dual-stack racing.
  - `607-611`: `nw_listener_start` hardcodes `AF_INET` + `INADDR_LOOPBACK` (`127.0.0.1`) when no local endpoint is specified; lacks dual-stack IPv6 (`AF_INET6` with `IPV6_V6ONLY=0`) and Bonjour service advertisement (`nw_listener_set_advertise_descriptor`).
- **Path Monitor (`Libraries/Libsystem/libsystem_network/nw_path.c`):**
  - `204-230`: Uses a real `PF_ROUTE` routing socket wired to `dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, ...)`.
  - **Critical Logic Bug (`76-119`):** `_nw_path_snapshot_create` iterates `getifaddrs()` looking for `IFF_UP` **without skipping `IFF_LOOPBACK` (`lo0`)** and without verifying a default route in the routing table. Consequently, `path->status` is **always** `nw_path_status_satisfied` even when all NICs are down or disconnected. `is_expensive` and `is_constrained` are hardcoded `false`.
- **HTTPS URL Protocol (`Frameworks/Network/EdenHTTPSURLProtocol.m`):**
  - `71-175`: Invokes `_eden_https_perform` with `extra_headers = NULL` at line `117`, silently stripping all caller HTTP headers (`Authorization`, `Accept`, `User-Agent`, `Cookie`, `If-None-Match`). Hardcodes `"HTTP/1.1"` (`148`) and `NSURLCacheStorageNotAllowed` (`160`). Performs no redirect handling, no `NSURLAuthenticationChallenge` server-trust delegate callbacks, and `stopLoading` (`177`) is an empty no-op.

### 1.2 `CFNetwork`, `Foundation` URL Loading & `libcurl`

- **CFNetwork (`Frameworks/CFNetwork/Makefile:20`, `Frameworks/CFNetwork/eden/CFNetworkEden.c`):**
  - `Makefile:20` compiles **only** `eden/CFNetworkEden.c`. In-tree Apple OSS files (`NetServices/CFNetServices.c`, `CFNetServiceBrowser.c`, `CFNetServiceMonitor.c`, `Host/CFHost.c`, `Stream/CFSocketStream.c`) are completely excluded from the build.
  - `CFNetworkEden.c`: Implements basic `CFHTTPMessage` (`35-253`), a synchronous `CFReadStreamCreateForHTTPRequest` (`257-429`) that also passes `extra_headers = NULL` at line `355` and ignores `auto_redirect` and `kCFStreamPropertySSLSettings`, synchronous `CFHost` (`431-480`), and blocking `CFStreamCreatePairWithSocketToHost` (`482-507`, no TLS or `CFRunLoop` async integration). Missing `CFNetService*`, `CFNetworkCopySystemProxySettings`, `CFNetworkCopyProxiesForURL`, PAC evaluation, and `CFHTTPAuthentication*`.
- **Foundation `NSURLSession` (`Frameworks/Foundation/NSURLSession.m`):**
  - `488-506`: Built on legacy `NSURLConnection`/`NSURLProtocol` (plain HTTP dispatches to `NSURLProtocol_http.m` using `Connection: close` with no pooling; HTTPS dispatches to `EdenHTTPSURLProtocol.m`, inheriting its dropped headers).
  - `140-142`, `204-212`: `HTTPMaximumConnectionsPerHost`, `connectionProxyDictionary`, `HTTPCookieStorage` (`nil`), `URLCredentialStorage` (`nil`), and `waitsForConnectivity` are stored on `NSURLSessionConfiguration` and ignored during execution.
  - `369-382`: `streamTaskWithNetService:` unconditionally fails with `NSURLErrorCannotFindHost`, citing `bonjour.m` as a no-op.
  - `772-826`: `NSURLSessionStreamTask._startTLS` calls deprecated `SecureTransport` (`SSLCreateContext`), routing stream TLS through hand-rolled `SecEdenTLS.c`.
  - `869`: `NSURLSessionStreamTask._openStream` hardcodes `AF_INET` (IPv4-only).
  - `1152-1350`: `NSURLSessionWebSocketTask` implements RFC 6455 framing over `NSURLSessionStreamTask`, but drops custom request headers and cookies on the HTTP Upgrade handshake (`1159-1166`), lacks `permessage-deflate` (RFC 7692), lacks HTTP/2 extended `CONNECT` (RFC 8441), and inherits IPv4-only + `SecEdenTLS.c`.
- **Storage & Cache Stubs (`Frameworks/Foundation/`):**
  - `NSURL/NSURLCredentialStorage.m:16-45`: 100% `NSUnimplementedMethod()` stubs.
  - `NSHTTPCookie/NSHTTPCookieStorage.m:14-42`: 100% `NSUnimplementedMethod()` stubs.
  - `NSURL/NSURLCache.m:205`: `removeAllCachedResponses` is `NSUnimplementedMethod()`; disk caching uses one plist per response, ignores `Cache-Control`/`Max-Age`/`Vary`/`ETag`, and never updates memory/disk usage counters.
- **In-Tree `libcurl` & OpenSSL Build (`tools/build-sysroot-pcre-curl.sh`):**
  - Builds static OpenSSL `3.0.18` (`no-shared no-tests no-dso no-async no-engine no-legacy`, `--openssldir="/etc/ssl"`) into `../build/openssl-{arm64,amd64}/prefix`.
  - Builds `curl 8.7.1` into `../build/sysroot-{arm64,amd64}/usr/lib/libcurl.4.dylib` statically linked against `libssl.a`/`libcrypto.a`/`libz.1.dylib`.
  - Lines `258-281`: Configures `--with-ca-bundle=/etc/ssl/cert.pem`, and explicitly disables HTTP/2, HTTP/3, brotli, zstd, IDNA, PSL, GSSAPI, and LDAP (`--without-nghttp2 --without-nghttp3 --without-ngtcp2 --without-brotli --without-zstd --without-libidn2 --without-libpsl --without-gssapi --without-quiche --without-msh3 --disable-ldap --disable-ldaps`).

### 1.3 `SystemConfiguration` & Network Config Daemons

- **Split-Brain `configd` vs. `SystemConfiguration.framework`:**
  - `SysApps/configd/configd.c` + `com.apple.SystemConfiguration.configd.plist` implement a real clean-room `MPL-2.0` Mach MIG server (`com.apple.SystemConfiguration.configd`) supporting `_configopen`, `_configlist`, `_configadd`, `_configget`, `_configset`, `_configremove`, `_confignotify`, `_configget_m`, `_configset_m`, `_notifyadd`, `_notifyremove`, `_notifychanges`, `_notifyviaport`, `_notifycancel`, and `_notifyset`.
  - **Defects in `SysApps/configd/configd.c`:** `refresh_system_keys()` (`226-346`) is IPv4-only, ignores default routes and proxies (`State:/Network/Global/Proxies` is never populated), **never invokes `notify_key_changed()`** when system keys change, and relies on a 2000 ms `MACH_RCV_TIMEOUT` polling loop (`640`) rather than a `PF_ROUTE` socket.
  - **Complete Client Disconnect (`Frameworks/SystemConfiguration/Makefile:9`, `EdenSC.c`):** `Makefile:9` compiles only `EdenSC.c`, which **never communicates with `configd` over Mach MIG**. Instead, it maintains a separate XML plist at `/var/run/eden_sc_store.plist` synchronized via `flock`, a 4 KB `mmap` page, and a 20 ms `usleep(20000)` polling thread (`798`). `SCDynamicStoreCopyProxies` (`1007-1020`) always returns an empty dictionary. Missing: `SCDynamicStoreSetDispatchQueue`, `SCNetworkReachabilitySetCallback`, `SCNetworkReachabilityScheduleWithRunLoop`, `SCNetworkReachabilitySetDispatchQueue`, `SCNetworkReachabilityCreateWithAddressPair`, and all `SCPreferences*`, `SCNetworkInterface*`, `SCNetworkService*`, and `SCNetworkSet*` APIs.
- **DHCP & Interface Bring-Up (`SysApps/ipconfigd/eden-ipconfigd.c`, `org.eden.ipconfigd.plist`):**
  - Minimal DHCPv4 stopgap using UDP + BPF with a QEMU `10.0.2.15` bootstrap fallback on the first `en*` interface only (`find_iface`, `120-138`). Writes `/etc/resolv.conf` (`490-532`) and sends `SIGHUP` to `/var/run/mDNSResponder.pid` (`461-488`).
  - Does not publish leases to `configd` (`State:/Network/Interface/<if>/IPv4`, `State:/Network/Global/IPv4`, `State:/Network/Global/DNS`), has no IPv6 SLAAC/DHCPv6 support, no `PF_ROUTE` link-up/down reactivity, and cannot manage multiple NICs (e.g., VirtIO-Net + USB/PCIe NICs).

### 1.4 Bonjour / `mDNSResponder` & `.local` Resolution

- **Daemon & Launchd Wiring (`BSD/usr.sbin/mDNSResponder/Makefile:20`, `mDNSPosix/PosixDaemon.c`, `SysApps/mDNSResponder/com.apple.mDNSResponder.plist`):**
  - In-tree Apple OSS `mDNSResponder-1096.100.3` (`Apache-2.0` / `BSD-3-Clause`).
  - `PosixDaemon.c` is patched under `__RAVYNOS__` to stay in foreground (`115-117`), poll `/etc/resolv.conf` via `stat()` every 1–5 s (`150-217`), register `/etc/hosts` (`259`), and **skip dropping privileges to `nobody`** (`264-289`, leaving the network-facing mDNS daemon running as `root`).
  - `com.apple.mDNSResponder.plist` always launches `/usr/sbin/mDNSResponder -debug` with `MDNS_DEBUG_LOG=1` (noisy debug logging in production) and declares `MachServices: com.apple.dnssd.service` even though `PosixDaemon.c` serves UNIX domain socket `/var/run/mDNSResponder` rather than Mach IPC.
- **`.local` Resolution (`Libraries/Libsystem/libsystem_info/`):**
  - `makefile:22` compiles `lookup.subproj/mdns_module.c`, `si_module.c:195` registers `"mdns"`, and `dns.subproj/res_query.c:70` routes `res_query`/`res_search` through `"mdns"`.
  - **Ordering Defect (`lookup.subproj/search_module.c:950-968`):** Places `edenresolv` (direct UDP DNS bridge) between `file` and `mdns` with a comment noting the guest `mDNSResponder` was too slow. Consequently, `.local` queries hit `edenresolv` first and incur unicast DNS failure/timeout penalties before falling through to `mdns`.
- **Foundation & CFNetwork Bonjour Bridges:**
  - `Frameworks/Foundation/NSNetService/bonjour.m:39-44`: On non-Windows (`#else`), `bonjour_function()` logs `bonjour_%s` and **always returns `NULL`**, breaking 100% of `NSNetService` and `NSNetServiceBrowser`.
  - `Frameworks/CFNetwork/Makefile:20`: Excludes in-tree `NetServices/CFNetServices.c`, `CFNetServiceBrowser.c`, and `CFNetServiceMonitor.c`.

### 1.5 `Security.framework` & Keychain (`Frameworks/Security/`)

- **Build Isolation (`Frameworks/Security/Makefile:14-15`):**
  - Links **only** `-framework CoreFoundation -lSystem -lz` (no `libssl`, no `libcrypto`, no `libsqlite3`). All cryptography, X.509 parsing, TLS 1.2/1.3, and Keychain persistence are hand-rolled C in `Frameworks/Security/eden/*.c`.
- **Keychain (`Frameworks/Security/eden/SecEdenKeychain.c`):**
  - `124-230`: `save_store`/`load_store` serialize `~/Library/Keychains/login.keychain-db` (`103-116`) in a custom **plaintext** binary format (`EDENKC01`) — zero encryption at rest, no SQLite, no `securityd` daemon, and direct `fopen(path, "wb")` with no `flock` or atomic `rename()` (vulnerable to concurrent corruption/truncation).
  - `1476-1499`: `kc_write_password`/`kc_check_password` write an **unsalted raw SHA-256 hex digest** of the login keychain password to `<path>.pw`.
  - `1296-1314`, `1157-1208`: `SecKeychainLock`/`Unlock` only toggle an in-process `bool locked` flag, and `SecItemCopyMatching` does not even check `locked`.
  - **Strength to Preserve:** `SecItemAdd`/`CopyMatching`/`Update`/`Delete` (`1087-1290`) already implement thorough attribute matching across `kSecClassGenericPassword`, `kSecClassInternetPassword`, `kSecClassCertificate`, `kSecClassKey`, and `kSecClassIdentity`, including persistent refs, return-attribute flags, and `errSecDuplicateItem` semantics.
- **X.509 & Trust (`Frameworks/Security/eden/SecEdenTrust.c`):**
  - `728-782`: `sec_default_roots()` loads `/etc/ssl/cert.pem` (~333 KB) with `mtime`/`size` reload checks — good single CA bundle path shared with OpenSSL/curl.
  - `850-1080`: Implements chain building, `BasicConstraints` CA/`pathLen`, `KeyUsage`, `EKU`, temporal validity, 825-day leaf cap, and wildcard SAN/CN matching.
  - **Gaps:** No IDNA/punycode normalization in `hostname_matches` (`841-854`), no IPv6 SAN canonicalization, `SecTrustSetOCSPResponse` (`1229-1237`) is a `sec_unimpl_once` stub, `SecTrustSetSignedCertificateTimestamps` (`1179-1183`) is a no-op, and although `SecTrustSettings` (`1290-1420`) persists user/admin overrides to `~/Library/Keychains/TrustSettings.plist` and `/Library/Security/Trust Settings/Admin.plist`, **`build_chain()` (`798-839`) never consults `SecTrustSettings`**.
- **TLS / SecureTransport (`Frameworks/Security/eden/SecEdenTLS.c`):**
  - Hand-rolled TLS 1.2/1.3 client (`1-800`) using CommonCrypto AES-ECB + bit-by-bit software GHASH (`188-274`, non-constant-time and vulnerable to timing side-channels).
  - Supports only `0x1301`/`0x1302` (no ChaCha20-Poly1305 `0x1303`), sends only a P-256 key share (`510-516`, no X25519 `0x001d` and no HelloRetryRequest handling — fails on X25519-preferring TLS 1.3 servers), no server-side TLS (`437-440` `sec_unimpl_once`), no client mTLS (`637-640` sends empty certificate), no session resumption/tickets (`885`, `1111`), no OCSP stapling verification, and no DTLS.
- **Asymmetric Crypto (`Frameworks/Security/eden/SecEdenKeys.c`):**
  - Hand-rolled RSA + EC (P-256/P-384/P-521) via `SecEdenRSA.c`/`SecEdenEC.c` (`386-520`). Missing **Ed25519 / X25519**. `SecKeyWrapSymmetric`/`UnwrapSymmetric` (`896-907`) and `SecKeyCopyPersistentRef` (`719-725`) are `sec_unimpl_once` stubs; `SecKeyGeneratePairAsync` (`803-812`) runs synchronously, ignoring `deliveryQueue`.
- **Code Signing (`Frameworks/Security/eden/SecEdenCode.c`):**
  - `1-7`, `540-620`: Already aligned with **EdenOS FREEDOM Policy** — parses real Mach-O `LC_CODE_SIGNATURE` SuperBlob, CodeDirectory, XML/DER entitlements, and CMS certificates for `SecCodeCopySigningInformation` and `SecTaskCopyValueForEntitlement`, while `SecCodeCheckValidity` (`540-560`) returns `errSecSuccess` (`0`) for any existing code object when `req == NULL`. Minor stubs: `SecCodeCreateWithXPCMessage` (`490-496`), `SecCodeValidateFileResource` (`504-521`), and `R_INFO` in `rexpr_match` (`590`).

### 1.6 Concrete Defect & Gap Summary Matrix

| Area | Exact `file:line` | Defect vs. Real macOS | Severity |
|---|---|---|---|
| `Network.framework` | `Libraries/Libsystem/libsystem_network/nw_tls_bridge.c:103-108` | `dlopen`s `/usr/local/lib/libssl.3.dylib` (mismatches static OpenSSL); lacks ALPN, mTLS, OCSP, resumption | **P0 Critical** |
| `Network.framework` | `Frameworks/Network/EdenHTTPSURLProtocol.m:117,148,160,177` | Passes `extra_headers = NULL` (drops `Authorization`/`Cookie`/`Accept`); HTTP/1.1 `Connection: close`; no redirects/cancel | **P0 Critical** |
| `Network.framework` | `Libraries/Libsystem/libsystem_network/nw_path.c:76-119` | Counts `IFF_LOOPBACK` (`lo0`) and ignores default route; always reports `nw_path_status_satisfied` offline | **P0 Critical** |
| `Network.framework` | `Libraries/Libsystem/libsystem_network/nw_connection.c:398-445,607-611` | Blocking `getaddrinfo()` + sequential connect (no RFC 8305 Happy Eyeballs v2); listener hardcoded `127.0.0.1` | **P1 High** |
| `Network.framework` | `Frameworks/Network/Network.h` | Missing `nw_browser_*`, `nw_advertise_descriptor_*`, `nw_ws_*`, `nw_quic_*`, `nw_framer_*` | **P1 High** |
| `CFNetwork` | `Frameworks/CFNetwork/Makefile:20`, `eden/CFNetworkEden.c:355` | Excludes Apple OSS `CFNetServices.c`; HTTP stream drops `extra_headers = NULL`; no proxy/PAC APIs | **P0 Critical** |
| `Foundation` | `Frameworks/Foundation/NSURLSession.m:140-212,369-382,772-869,1159-1166` | Ignores pool/proxy/cookie/credential config; IPv4-only stream task; SecureTransport TLS; WS drops headers | **P0 Critical** |
| `Foundation` | `Frameworks/Foundation/NSURL/NSURLCredentialStorage.m:16-45` & `NSHTTPCookie/NSHTTPCookieStorage.m:14-42` | 100% `NSUnimplementedMethod()` stubs | **P0 Critical** |
| `Foundation` | `Frameworks/Foundation/NSURL/NSURLCache.m:205` | `removeAllCachedResponses` unimplemented; ignores `Cache-Control`/`Vary`/`ETag` | **P1 High** |
| `libcurl` | `tools/build-sysroot-pcre-curl.sh:258-281` | OpenSSL 3.0.18 (EOL) + curl 8.7.1 built `--without-nghttp2 --without-nghttp3 --without-ngtcp2 --without-libidn2` | **P1 High** |
| `SystemConfiguration` | `Frameworks/SystemConfiguration/EdenSC.c:798,1007-1020` vs `SysApps/configd/configd.c:226-346,640` | Split-brain: `EdenSC.c` polls `/var/run/eden_sc_store.plist` (20 ms `usleep`) instead of Mach MIG `configd`; `configd` polls 2 s, never fires notifications on system key changes; proxies always empty; missing `SCNetworkReachability` callbacks & `SCPreferences*` | **P0 Critical** |
| `ipconfigd` | `SysApps/ipconfigd/eden-ipconfigd.c:120-138,461-532` | Single `en*` DHCPv4-only; doesn't publish to `configd`; no IPv6 SLAAC/DHCPv6; no `PF_ROUTE` link reactivity | **P1 High** |
| Bonjour | `Frameworks/Foundation/NSNetService/bonjour.m:39-44` | `bonjour_function()` always returns `NULL` on non-Windows; 100% of `NSNetService*` broken | **P0 Critical** |
| Bonjour | `BSD/usr.sbin/mDNSResponder/mDNSPosix/PosixDaemon.c:264-289` & `SysApps/mDNSResponder/com.apple.mDNSResponder.plist` | Runs as `root` with `-debug` and `MDNS_DEBUG_LOG=1`; plist declares bogus MachService while daemon uses UNIX socket | **P1 High** |
| DNS / `.local` | `Libraries/Libsystem/libsystem_info/lookup.subproj/search_module.c:950-968` | `edenresolv` placed ahead of `mdns`, causing `.local` queries to stall on unicast DNS first | **P1 High** |
| `Security` Keychain | `Frameworks/Security/eden/SecEdenKeychain.c:124-230,1296-1314,1476-1499` | Plaintext `EDENKC01` file, no encryption, no `securityd`, no atomic write/locking, unsalted SHA-256 `.pw`, lock flag unchecked | **P0 Critical** |
| `Security` TLS | `Frameworks/Security/eden/SecEdenTLS.c:188-274,437-440,510-516,637-640` | Hand-rolled TLS with non-constant-time software GHASH; no X25519, no ChaCha20, no HRR, no server TLS, no mTLS, no resumption | **P0 Critical** |
| `Security` Trust | `Frameworks/Security/eden/SecEdenTrust.c:798-854,1179-1237` | `build_chain()` ignores `SecTrustSettings`; no IDNA/punycode or IPv6 SAN matching; OCSP/CT are stubs | **P1 High** |
| `Security` Keys | `Frameworks/Security/eden/SecEdenKeys.c:386-520,719-725,803-812,896-907` | Hand-rolled RSA/EC; no Ed25519/X25519; `SecKeyWrapSymmetric` & `SecKeyCopyPersistentRef` stubs; sync async-keygen | **P1 High** |
| `Security` CodeSign | `Frameworks/Security/eden/SecEdenCode.c:490-521,590` | FREEDOM policy compliant, minor stubs (`SecCodeCreateWithXPCMessage`, `SecCodeValidateFileResource`, `R_INFO`) | **P2 Medium** |

---

## 2. First-Principles Analysis of Apple/macOS Mechanisms

### 2.1 Modern Transport Stack (`Network.framework` + `NSURLSession`)

On real macOS, `Network.framework` (`libnetwork.dylib`) is the unified user-space transport substrate, while `CFNetwork` and `NSURLSession` layer HTTP semantics, pooling, caching, cookies, credentials, and proxy routing on top:

- **Happy Eyeballs v2 (RFC 8305):** Async DNS fires parallel `AAAA` and `A` queries (via `c-ares` / `DNSServiceGetAddrInfo`). As soon as the first `AAAA` arrives (or after a 50 ms Resolution Delay if `A` arrives first), endpoints are interleaved (`IPv6, IPv4, IPv6, ...` per RFC 6724) and non-blocking `connect()` attempts are staggered by 250 ms (`Connection Attempt Delay`). The first socket to complete TCP + TLS handshake wins; losers are cancelled immediately.
- **Unified TLS 1.3 + ALPN Negotiation:** `nw_protocol_tls` negotiates TLS 1.3 (RFC 8446) with X25519 + P-256 key shares, AES-128/256-GCM + ChaCha20-Poly1305, SNI, ALPN (`h2`, `http/1.1`, or `h3` for QUIC), OCSP stapling (`status_request`), and TLS 1.3 session tickets, delegating certificate chain & hostname verification to `SecTrustEvaluateWithError` (or custom `sec_protocol_options_set_verify_block` for apps like browsers/Git/SwiftPM).
- **HTTP/2 Multiplexing (`ALPN h2`, RFC 9113) & HTTP/3 QUIC (`ALPN h3`, RFC 9000/9114):** `NSURLSession` maintains a per-session connection pool keyed by `(scheme, host, port, proxy, TLS identity)` respecting `HTTPMaximumConnectionsPerHost` (default 6). Over `h2`/`h3`, concurrent `NSURLSessionDataTask`s multiplex onto a single connection with HPACK/QPACK header compression and stream-level flow control.
- **RFC 6455 WebSockets (`nw_protocol_ws` & `NSURLSessionWebSocketTask`):** Performs HTTP/1.1 `Upgrade: websocket` (preserving custom `NSURLRequest` headers, `Cookie`, and `Authorization`) or HTTP/2 extended `CONNECT` (RFC 8441), supports `permessage-deflate` (RFC 7692), ping/pong keepalives, and binary/text message framing over the same unified TLS + Happy Eyeballs transport.
- **Persistent Session State:**
  - `NSHTTPCookieStorage`: RFC 6265 cookie jar (domain/path/Secure/HttpOnly/SameSite matching) persisted per user/app in `~/Library/HTTPStorages/<bundle-id>/Cookies.sqlite` (or binarycookies-compatible SQLite) with atomic transactions.
  - `NSURLCache`: HTTP/1.1+RFC 9111 cache honoring `Cache-Control` (`max-age`, `no-store`, `no-cache`, `must-revalidate`), `ETag`/`If-None-Match`, `Last-Modified`/`If-Modified-Since`, and `Vary`, backed by SQLite metadata + blob files under `~/Library/Caches/<bundle-id>/`.
  - `NSURLCredentialStorage`: Session-scoped in-memory map + persistent `kSecClassInternetPassword` items stored via `SecItem*` in the user's encrypted Keychain.
- **Live Path Monitoring (`nw_path_monitor`):** Combines `PF_ROUTE` kernel events (`RTM_NEWADDR`, `RTM_DELADDR`, `RTM_IFINFO`, `RTM_ADD`, `RTM_DELETE`, `RTM_CHANGE`) with `SCDynamicStore` notifications (`State:/Network/Global/IPv4`, `IPv6`, `DNS`, `Proxies`). A path is `nw_path_status_satisfied` **only** when a non-loopback `IFF_UP | IFF_RUNNING` interface has a valid address **and** a default route (or scoped interface route) exists; transitions dispatch immediately to the monitor's `libdispatch` queue.

### 2.2 Dynamic Network State & Bonjour (`configd` + `SCDynamicStore` + `mDNSResponder`)

- **`configd` as Single Source of Truth:** On macOS, `ipconfigd` (DHCPv4/SLAAC/DHCPv6) writes per-interface leases into `configd` (`State:/Network/Interface/<if>/IPv4`, `IPv6`, `DNS`). `configd` also monitors `PF_ROUTE` directly, computes the primary service (`State:/Network/Global/IPv4`, `State:/Network/Global/IPv6`, `State:/Network/Global/DNS`, `State:/Network/Global/Proxies`), and fans out change notifications to subscribed clients over Mach ports (`_notifyviaport`) and `notifyd` (`com.apple.system.config.network_change`).
- **`SystemConfiguration.framework` Client:** Thin Mach MIG client talking directly to `com.apple.SystemConfiguration.configd` (zero plist polling!). `SCDynamicStoreSetDispatchQueue` / `SCDynamicStoreCreateRunLoopSource` attach a `DISPATCH_SOURCE_TYPE_MACH_RECV` / `CFMachPort` to the notification port. `SCNetworkReachability` evaluates the kernel routing table (`PF_ROUTE` / `sysctl` `NET_RT_DUMP`) + `SCDynamicStore` DNS/proxy state and fires callbacks on `PF_ROUTE` + `configd` changes.
- **Bonjour (`mDNSResponder`) & `.local` Resolution:**
  - `mDNSResponder` binds UDP 5353 (multicast `224.0.0.251` / `ff02::fb`), listens on `/var/run/mDNSResponder` for `libdns_sd` (`DNSServiceRegister`, `DNSServiceBrowse`, `DNSServiceResolve`, `DNSServiceGetAddrInfo`), and drops privileges to `_mdnsresponder` / `nobody` after binding port 5353 and creating the socket.
  - `libsystem_info` routes `.local` hostnames **directly** to `mdns_module` (bypassing unicast `edenresolv` so `.local` resolves in <5 ms instead of stalling on unicast timeouts), while non-`.local` queries go through `file` -> `edenresolv` / `mdns`.
  - `CFNetServices`, `NSNetService`/`NSNetServiceBrowser`, and `Network.framework` (`nw_browser` / `nw_listener` advertise descriptor) all sit cleanly on top of `libdns_sd` (`<dns_sd.h>`), ensuring 100% wire and API parity for `_http._tcp`, `_ssh._tcp`, `_airplay._tcp`, and `_ipp._tcp`.

### 2.3 Keychain & Trust Architecture (`securityd` + `SecTrust` + EdenOS FREEDOM Policy)

- **Encrypted Per-User Keychain (`securityd` + SQLite + AES-256-GCM):**
  - Instead of plaintext `EDENKC01` files or porting Apple's massive CDSA/AppleOSS `Security` daemon, EdenOS runs a lightweight native `MPL-2.0` **`securityd`** (registered via `launchd` at `com.apple.securityd` / per-user domain) backed by in-tree `SQLite3` (`WAL` mode, `0600` permissions) at `~/Library/Keychains/login.keychain-db`.
  - **Envelope Encryption at Rest:**
    - A 256-bit random Master Key (`MK`) is generated per keychain and wrapped with a Key-Encryption Key (`KEK`) derived via `PKCS5_PBKDF2_HMAC` (SHA-256, 600,000 iterations, 16-byte random salt) from the user's login password (or machine-local sealed session key for passwordless/auto-login QEMU test sessions).
    - Every item's `v_Data` (secret bytes) is encrypted with **AES-256-GCM** using a per-item 96-bit CSPRNG nonce (`RAND_bytes`), binding `(item_class, acct, svce, srvr, agrp)` as Additional Authenticated Data (AAD) so ciphertext cannot be swapped across rows. Non-secret searchable index attributes (`acct`, `svce`, `srvr`, `labl`, `agrp`, `cdat`, `mdat`) remain indexed in SQLite for fast `SecItemCopyMatching` queries.
  - **FREEDOM Policy Integration:** Upon user login (or session start), `securityd` unlocks the user's login keychain seamlessly — **zero modal "wants to use your confidential information / Always Allow" dialogs** ever interrupt the owner, Git, SSH, SwiftPM, Homebrew, or GUI apps. Real cryptographic security at rest (AES-256-GCM + PBKDF2) and UNIX per-user UID isolation (`0600`, peer-cred `getpeereid()` / `audit_token_t` verification in `securityd`) remain 100% enforced.
- **Unified `SecTrust` & Root CA Store:**
  - Single canonical Root CA bundle (`cacert.pem` extracted from Mozilla NSS, `MPL-2.0`) staged at `/etc/ssl/cert.pem`, symlinked from `/System/Library/OpenSSL/cert.pem` and `/etc/ssl/certs/ca-certificates.crt` so `Security.framework`, `OpenSSL`, `libcurl`, Python, Git, and SwiftPM all trust the exact same roots.
  - `SecTrustEvaluateWithError` uses OpenSSL 3.5 `X509_STORE` / `X509_VERIFY_PARAM` (`X509_V_FLAG_X509_STRICT`, `X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS`) augmented with:
    1. User & Admin `SecTrustSettings` (`~/Library/Keychains/TrustSettings.plist`, `/Library/Security/Trust Settings/Admin.plist`) — honoring explicit `kSecTrustSettingsResultTrustRoot` / `Deny` overrides (critical for local dev CAs like `mkcert`).
    2. RFC 5890 IDNA/punycode hostname normalization and IPv4/IPv6 SAN matching.
    3. Stapled OCSP response verification (`SecTrustSetOCSPResponse` via OpenSSL `OCSP_basic_verify`).
    4. Apple 825-day leaf validity policy (opt-out for user-trusted local roots).

---

## 3. Upstream-First Evaluation (Strictly Permissive — Zero GPL)

### 3.1 Unified TLS & Cryptography Engine: **OpenSSL 3.5 LTS (`Apache-2.0`)**

| Candidate | Repo URL | Latest Stable (Dec 2026) | License (SPDX) | Binary Size (stripped) | Cross-Build (`arm64` + `amd64`) | Duplicate Check | Verdict |
|---|---|---|---|---|---|---|---|
| **OpenSSL 3.5 LTS** | `https://github.com/openssl/openssl` | **3.5.10 LTS** (EOL Apr 2030) | `Apache-2.0` | ~3.6 MB (`libcrypto` + `libssl`) | Native `./Configure darwin64-{arm64,x86_64}-cc`; zero Rust/Go | Replaces EOL 3.0.18 in `tools/build-sysroot-pcre-curl.sh` | **ADOPT (Unified Engine)** |
| BoringSSL | `https://boringssl.googlesource.com/boringssl` | Rolling (no stable releases) | `ISC` / `OpenSSL` / `Apache-2.0` | ~2.8 MB | CMake + Go/Perl build deps; unstable ABI | Would duplicate OpenSSL already used by `curl`/Python | **REJECT** (no stable ABI, duplicates OpenSSL) |
| Hand-rolled `SecEdenTLS.c` / `SecEdenRSA.c` | In-tree `Frameworks/Security/eden/` | N/A | `MPL-2.0` | ~180 KB | In-tree | Duplicates OpenSSL | **RETIRE** (replace internals with OpenSSL 3.5 EVP/SSL) |

**Architectural Decision:** Upgrade EdenOS's single OpenSSL build from EOL `3.0.18` to **OpenSSL 3.5.10 LTS** (`Apache-2.0`) and build **shared dylibs** (`/usr/lib/libcrypto.3.dylib`, `/usr/lib/libssl.3.dylib`) alongside static archives in `../build/sysroot-{arm64,amd64}`. Every TLS/crypto consumer — `Security.framework` (`SecTrust`, `SecKey`, `SSLContext`), `Network.framework` (`nw_protocol_tls`, `nw_protocol_quic`), `libcurl`, `securityd`, and CLI tools (Git, OpenSSH, Python) — links this **one** OpenSSL 3.5 engine. Benefits:
- Native TLS 1.3 (X25519, P-256, ChaCha20-Poly1305, AES-GCM with ARMv8 Crypto / AES-NI constant-time assembly, HelloRetryRequest, ALPN, OCSP stapling, session resumption, mTLS, server TLS).
- Native Ed25519/X25519/RSA/ECDSA (`EVP_PKEY_*`), AES-256-GCM (`EVP_aes_256_gcm`), and PBKDF2/HKDF (`PKCS5_PBKDF2_HMAC`) for `SecKey` and `securityd`.
- Native QUIC TLS helper APIs (`libngtcp2_crypto_ossl`) for `ngtcp2` HTTP/3 without needing a second TLS library (like wolfSSL or BoringSSL).

### 3.2 HTTP/2, HTTP/3 (QUIC) & Async DNS

| Candidate | Repo URL | Latest Stable (Dec 2026) | License (SPDX) | Binary Size (stripped) | Cross-Build (`arm64` + `amd64`) | Duplicate Check | Verdict |
|---|---|---|---|---|---|---|---|
| **`nghttp2`** | `https://github.com/nghttp2/nghttp2` | **v1.71.0** | `MIT` | ~160 KB (`libnghttp2`, lib-only C) | CMake `-DENABLE_LIB_ONLY=ON`; pure C, zero deps | None in tree | **ADOPT (HTTP/2)** |
| **`ngtcp2`** | `https://github.com/ngtcp2/ngtcp2` | **v1.26.0** | `MIT` | ~225 KB (`libngtcp2` + `libngtcp2_crypto_ossl`) | CMake `-DENABLE_LIB_ONLY=ON -DENABLE_OPENSSL=ON`; pure C11 | None in tree | **ADOPT (QUIC)** |
| **`nghttp3`** | `https://github.com/ngtcp2/nghttp3` | **v1.19.0** | `MIT` | ~140 KB (`libnghttp3`) | CMake `-DENABLE_LIB_ONLY=ON`; pure C11 (no C++) | None in tree | **ADOPT (HTTP/3)** |
| `quiche` (Cloudflare) | `https://github.com/cloudflare/quiche` | 0.22.x | `BSD-2-Clause` | ~4.5 MB | Requires full Rust cross-toolchain + vendors BoringSSL | Duplicates TLS engine (BoringSSL) | **REJECT** |
| `msquic` | `https://github.com/microsoft/msquic` | 2.4.x | `MIT` | ~1.8 MB | Heavy CMake + custom OpenSSL/quictls fork | Duplicates TLS engine | **REJECT** |
| **`c-ares`** | `https://github.com/c-ares/c-ares` | **v1.34.9** | `MIT` | ~110 KB (`libcares`) | CMake `-DCARES_SHARED=ON`; pure C, RFC 3596/6724/9460/2782 | None in tree | **ADOPT (Async DNS)** |
| **`curl` (`libcurl`)** | `https://github.com/curl/curl` | **8.24.0** (in-tree `contrib/curl` is 8.7.1) | `curl` (MIT-like) | ~650 KB (`libcurl.4.dylib`) | Autotools/CMake; links OpenSSL 3.5 + `nghttp2` + `ngtcp2` + `nghttp3` + `c-ares` + in-tree `zlib`/`zstd` | **Reuse** existing `libcurl.4.dylib` pipeline | **UPGRADE & ENABLE H2/H3** |

### 3.3 Root CA Store, Bonjour, Keychain DB & `configd`

- **System Root CA Bundle:** Mozilla NSS CA bundle via `curl` extract (`https://curl.se/ca/cacert.pem`, **2026-12-03** revision, 113 root CAs, ~200 KB uncompressed, **`MPL-2.0`**). Staged at `/etc/ssl/cert.pem` in both sysroots; zero duplicate copies.
- **Bonjour / mDNS:** Reuse in-tree Apple OSS **`mDNSResponder-1096.100.3`** (`BSD/usr.sbin/mDNSResponder/`, `Apache-2.0` / `BSD-3-Clause`). Fix privilege drop, launchd plist, `libsystem_info` `.local` routing, and wire `CFNetServices` + `NSNetService` + `nw_browser` to `libdns_sd`.
- **Keychain Persistence (`securityd`):** Native `MPL-2.0` daemon (`Services/securityd/`) using in-tree **`SQLite3`** (`BSD/lib/libsqlite3/`, `Public Domain`) + **OpenSSL 3.5** (`EVP_aes_256_gcm`, `PKCS5_PBKDF2_HMAC`). Avoids porting Apple's massive CDSA/XPC `securityd` while delivering 100% binary-compatible `SecItem*` / `SecKeychain*` semantics and FREEDOM-compliant login unlock.
- **`configd`:** Reuse and complete in-tree `MPL-2.0` `SysApps/configd/configd.c` by replacing its 2 s poll with a `PF_ROUTE` event loop, populating IPv4/IPv6/DNS/Proxies keys, firing Mach notifications on change, and switching `Frameworks/SystemConfiguration/` to talk to it over Mach MIG.

---

## 4. Phased Implementation Blueprint & Disjoint Work Packages (`P8-NET-1..4`)

### 4.1 Disjointness Verification Against Existing `P8-*` Tracks

Checked against `Docs/fleet/ROADMAP.md`:
- `P8-FONT-1..4` owns `Frameworks/{Onyx2D,CoreGraphics,CoreText,AppKit}`, `Libraries/HarfBuzz`, `SystemLibrary/Fonts`.
- `P8-GPU-1..4` owns `Kernel/Extensions/{IOVirtIOGPU,IOSurface}`, `Frameworks/{IOSurface,OpenGL,Metal,QuartzCore,CoreVideo}`, `Libraries/{VulkanLoader,VulkanMetal}`, `contrib/indium`, `CoreServices/SkyLightServer`.
- `P8-SUI-1..4` owns `Libraries/SwiftOverlays/Observation`, `Frameworks/{Combine,AttributeGraph,SwiftUICore,SwiftUI}`.
- `P8-MEDIA-1..4` owns `Kernel/Extensions/{IOAudioFamily,IOVirtIOSound,EdenIntelHDA}`, `Services/coreaudiod`, `Frameworks/{CoreAudio,AudioToolbox,CoreMedia,VideoToolbox,AVFoundation}`.
- `P8-WEB-1..4` owns `Frameworks/{JavaScriptCore,WebKit}`, `Libraries/WebKitEngine`.
- `P8-UX-1..4` owns `contrib/{lcms2,libdisplay-info,libxkbcommon,xkeyboard-config}`, `Frameworks/{ColorSync,SkyLight}`, `Kernel/Extensions/{EdenVirtIOHID,EdenXHCIPort}`, `CGEvent.m`, `NSEvent.subproj`.

**Zero path overlap** exists between `P8-NET-1..4` and any other `P8-*` track, and **zero path overlap** exists between `P8-NET-1`, `P8-NET-2`, `P8-NET-3`, and `P8-NET-4` themselves.

### 4.2 Dependency DAG

```
P8-NET-1 (OpenSSL 3.5 LTS + nghttp2/ngtcp2/nghttp3/c-ares + Security.framework + securityd + Root CAs)
   ├──▶ P8-NET-3 (Network.framework: Happy Eyeballs v2, OpenSSL TLS 1.3 + ALPN, nw_ws, nw_quic, nw_browser, nw_path_monitor)
   └──▶ P8-NET-4 (CFNetwork + NSURLSession: libcurl H2/H3, Cookie/Credential/Cache persistence, Proxy/PAC)

P8-NET-2 (configd PF_ROUTE + ipconfigd + SystemConfiguration Mach MIG + mDNSResponder + .local + NSNetService)
   ├──▶ P8-NET-3 (nw_browser via libdns_sd; nw_path_monitor via SCDynamicStore + PF_ROUTE)
   └──▶ P8-NET-4 (CFNetServices via libdns_sd; Proxy/PAC via SCDynamicStoreCopyProxies)
```

- **Wave 1 (Parallel):** `P8-NET-1` and `P8-NET-2` can execute 100% in parallel on separate build slots.
- **Wave 2 (Parallel after Wave 1):** `P8-NET-3` and `P8-NET-4` can execute 100% in parallel once `P8-NET-1` and `P8-NET-2` stage their headers/dylibs into `../build/sysroot-{arm64,amd64}`.

---

### 4.3 Work Package Specifications

#### `P8-NET-1`: Unified OpenSSL 3.5 LTS Crypto Substrate, `SecTrust`/`SecKey` & Encrypted `securityd` Keychain
- **Owned Paths:**
  - `tools/build-net-crypto-upstream.sh` (new dual-arch cross-builder for OpenSSL 3.5.10 LTS, `nghttp2` 1.71.0, `ngtcp2` 1.26.0, `nghttp3` 1.19.0, `c-ares` 1.34.9, and `cacert.pem` staging into `../build/sysroot-{arm64,amd64}`)
  - `Frameworks/Security/**`
  - `Services/securityd/**` (new clean-room `MPL-2.0` daemon + `com.apple.securityd.plist`)
  - `tools/tests/HB-P8-NET-1-security-keychain-gate.sh`
- **Key Deliverables:**
  1. Stage shared `/usr/lib/libcrypto.3.dylib`, `/usr/lib/libssl.3.dylib`, `libnghttp2.14.dylib`, `libngtcp2.16.dylib`, `libngtcp2_crypto_ossl.0.dylib`, `libnghttp3.9.dylib`, `libcares.2.dylib`, and Mozilla `cacert.pem` (`MPL-2.0`) at `/etc/ssl/cert.pem` (plus `/System/Library/OpenSSL/cert.pem` symlink) for both `arm64` and `amd64`.
  2. Link `Security.framework` against `libcrypto.3.dylib` and `libssl.3.dylib`; replace hand-rolled `SecEdenTLS.c` and `SecEdenRSA.c`/`SecEdenEC.c` internals with OpenSSL 3.5 (`TLS 1.3`, X25519, ChaCha20-Poly1305, ALPN, mTLS, server TLS, session resumption, Ed25519/X25519 `SecKey`, async `SecKeyGeneratePairAsync`, `SecKeyWrapSymmetric`).
  3. Upgrade `SecEdenTrust.c` to evaluate via OpenSSL 3.5 `X509_STORE` + consult user/admin `SecTrustSettings` plists + IDNA/punycode & IPv6 SAN matching + real `SecTrustSetOCSPResponse` verification.
  4. Implement `Services/securityd` over in-tree `libsqlite3` + OpenSSL `EVP_aes_256_gcm` + `PKCS5_PBKDF2_HMAC` (600k iter), migrating `SecEdenKeychain.c` to IPC with `securityd` (preserving full `SecItem*` query semantics, atomic WAL persistence, automatic login unlock per FREEDOM policy, and zero plaintext `.keychain-db` or `.pw` files).
  5. Preserve FREEDOM policy in `SecEdenCode.c` and fill remaining minor stubs (`SecCodeCreateWithXPCMessage`, `SecCodeValidateFileResource`).
- **Verification Gate (`tools/tests/HB-P8-NET-1-security-keychain-gate.sh`, `FAILS=0` on `arm64` + `amd64`):**
  - **Keychain Encryption & Persistence:** `SecItemAdd` stores a secret -> inspect raw `~/Library/Keychains/login.keychain-db` bytes to assert plaintext secret does **not** appear -> reboot/restart `securityd` -> `SecItemCopyMatching` returns exact secret without any modal prompt -> `SecItemUpdate` + `SecItemDelete` succeed.
  - **Trust & Bad-Cert Rejection:** `SecTrustEvaluateWithError` accepts valid CA-signed leaf (TLS 1.3 + SAN + wildcard + IDNA punycode) and **rejects** expired, wrong-hostname, self-signed untrusted, and revoked/bad-basicConstraints certs; adding self-signed root via `SecTrustSettingsSetTrustSettings` causes subsequent evaluation to succeed.
  - **Crypto & TLS 1.3:** `SecKeyCreateRandomKey`/`Sign`/`Verify` passes for RSA-2048, ECDSA P-256/P-384, and Ed25519; `SSLContext` completes TLS 1.3 handshake with X25519 + ChaCha20-Poly1305 against local test server.

#### `P8-NET-2`: Live `configd`/`SystemConfiguration`, `ipconfigd` & Bonjour (`mDNSResponder` / `NSNetService`)
- **Owned Paths:**
  - `SysApps/configd/**`
  - `SysApps/ipconfigd/**`
  - `SysApps/mDNSResponder/**`
  - `BSD/usr.sbin/mDNSResponder/**`
  - `Frameworks/SystemConfiguration/**`
  - `Libraries/Libsystem/libsystem_info/lookup.subproj/{search_module.c,mdns_module.c}`
  - `Frameworks/Foundation/NSNetService/**`
  - `tools/tests/HB-P8-NET-2-configd-bonjour-gate.sh`
- **Key Deliverables:**
  1. Replace `SysApps/configd/configd.c`'s 2 s poll with a `PF_ROUTE` + `kqueue`/`dispatch` event loop; publish `State:/Network/Global/{IPv4,IPv6,DNS,Proxies}` and per-interface keys; invoke `notify_key_changed()` on every system change.
  2. Switch `Frameworks/SystemConfiguration/EdenSC.c` from `/var/run/eden_sc_store.plist` polling to Mach MIG RPCs against `com.apple.SystemConfiguration.configd`; implement `SCDynamicStoreSetDispatchQueue`, `SCNetworkReachabilitySetCallback` / `SetDispatchQueue` / `ScheduleWithRunLoop` / `CreateWithAddressPair`, `SCDynamicStoreCopyProxies`, and `SCPreferences*` / `SCNetworkInterface*` / `SCNetworkService*`.
  3. Upgrade `SysApps/ipconfigd/eden-ipconfigd.c` to monitor `PF_ROUTE` across all `en*` NICs (VirtIO-Net + real NICs), publish DHCPv4 + IPv6 SLAAC leases to `configd`, and keep `/etc/resolv.conf` synchronized.
  4. Fix `BSD/usr.sbin/mDNSResponder/mDNSPosix/PosixDaemon.c` to drop privileges to `nobody`/`_mdnsresponder` after binding UDP 5353 and `/var/run/mDNSResponder`; remove `-debug` / `MDNS_DEBUG_LOG=1` and bogus `MachServices` from `com.apple.mDNSResponder.plist`.
  5. Fix `libsystem_info/lookup.subproj/search_module.c` so `.local` queries route directly to `mdns` ahead of `edenresolv`.
  6. Replace `Frameworks/Foundation/NSNetService/bonjour.m` no-op with real `libdns_sd` (`DNSServiceRegister`/`Browse`/`Resolve`/`TXTRecord*`) bindings.
- **Verification Gate (`tools/tests/HB-P8-NET-2-configd-bonjour-gate.sh`, `FAILS=0` on `arm64` + `amd64`):**
  - **Dynamic Store & Reachability:** Subscribe via `SCDynamicStoreSetDispatchQueue` + `SCNetworkReachabilitySetDispatchQueue` -> toggle virtual NIC / route down and up -> assert callbacks fire within <500 ms with accurate `kSCNetworkReachabilityFlagsReachable` transitions (zero 20 ms plist polling).
  - **Bonjour Round-Trip:** `NSNetService` publishes `_eden-test._tcp` with TXT record -> `NSNetServiceBrowser` discovers, resolves host/port/TXT on loopback/LAN within <2 s -> `getaddrinfo("<hostname>.local")` resolves via `mdns` in <50 ms without unicast timeout.
  - **Privilege Check:** Assert `mDNSResponder` runs as non-root UID (`nobody`/`_mdnsresponder`) and `/var/run/mDNSResponder` is active.

#### `P8-NET-3`: Modern `Network.framework` (`Happy Eyeballs v2`, OpenSSL 3.5 TLS 1.3, `nw_ws`, `nw_quic`, `nw_browser`)
- **Owned Paths:**
  - `Frameworks/Network/**`
  - `Libraries/Libsystem/libsystem_network/**`
  - `tools/tests/HB-P8-NET-3-network-framework-gate.sh`
- **Key Deliverables:**
  1. Link `libsystem_network` directly against sysroot `/usr/lib/libssl.3.dylib`, `/usr/lib/libcrypto.3.dylib`, `libcares.2.dylib`, `libngtcp2.16.dylib`, `libngtcp2_crypto_ossl.0.dylib`, and `libdns_sd` (removing `dlopen` `/usr/local/lib` + `/opt/homebrew` hacks).
  2. Implement RFC 8305 Happy Eyeballs v2 in `nw_connection.c` using `c-ares` async `AAAA`/`A` resolution + 250 ms staggered non-blocking `connect()` on `libdispatch` I/O sources; fix `nw_listener_start` for dual-stack IPv6/IPv4 + Bonjour advertisement (`nw_advertise_descriptor_t`).
  3. Upgrade `nw_tls_bridge.c` to full OpenSSL 3.5 TLS 1.3 with ALPN (`h2`/`http/1.1`), OCSP stapling, session resumption, mTLS (`sec_protocol_options_set_local_identity`), and `SecTrustEvaluateWithError` peer verification.
  4. Add `nw_browser_*` (over `libdns_sd`), `nw_protocol_ws` (RFC 6455 WebSockets), and `nw_protocol_quic` (over `ngtcp2` + `libngtcp2_crypto_ossl`).
  5. Fix `nw_path.c` to exclude `IFF_LOOPBACK`, require a valid default/scoped route, and subscribe to `SCDynamicStore` + `PF_ROUTE` so `nw_path_monitor` accurately reports `nw_path_status_unsatisfied` when offline and `satisfied` when online.
- **Verification Gate (`tools/tests/HB-P8-NET-3-network-framework-gate.sh`, `FAILS=0` on `arm64` + `amd64`):**
  - **TLS 1.3 + ALPN:** `nw_connection` negotiates TLS 1.3 + ALPN `h2` against local test server and rejects untrusted cert via `SecTrust`.
  - **Happy Eyeballs v2:** Against a dual-stack test host where IPv6 blackholes/refuses, `nw_connection` falls back to IPv4 in <500 ms.
  - **WebSocket + QUIC + Bonjour:** `nw_ws` text/binary echo passes; `nw_quic` stream round-trip passes; `nw_listener` + `nw_browser` discovers and connects to a Bonjour service.
  - **Path Monitor:** Interface down -> `nw_path_status_unsatisfied`; interface up -> `nw_path_status_satisfied`.

#### `P8-NET-4`: `CFNetwork` & `NSURLSession` HTTP/2, HTTP/3, Persistence & Proxy/PAC
- **Owned Paths:**
  - `tools/build-sysroot-pcre-curl.sh` (upgrade in-tree/staged `libcurl.4.dylib` to 8.24.0 linked against `P8-NET-1`'s OpenSSL 3.5 + `nghttp2` + `ngtcp2` + `nghttp3` + `c-ares` + in-tree `zlib`/`zstd`)
  - `Frameworks/CFNetwork/**`
  - `Frameworks/Foundation/NSURLSession.m`
  - `Frameworks/Foundation/NSURL/**`
  - `Frameworks/Foundation/NSHTTPCookie/**`
  - `tools/tests/HB-P8-NET-4-urlsession-gate.sh`
- **Key Deliverables:**
  1. Rebuild `libcurl.4.dylib` with `--with-openssl --with-nghttp2 --with-ngtcp2 --with-nghttp3 --with-ares --with-zstd --with-ca-bundle=/etc/ssl/cert.pem` (using `P8-NET-1`'s sysroot libraries, zero duplicate vendoring).
  2. Re-architect `NSURLSession` (`dataTask`, `downloadTask`, `uploadTask`) onto `libcurl` multi-handle (`curl_multi_*` driven by `libdispatch` socket/timer callbacks), unlocking real connection pooling, `HTTPMaximumConnectionsPerHost`, HTTP/2 multiplexing, HTTP/3 QUIC, full request header forwarding (fixing the `extra_headers = NULL` bug!), redirects, `gzip`/`zstd` decoding, `NSURLAuthenticationChallenge` server-trust/HTTP-auth callbacks, and real task cancellation (`stopLoading`).
  3. Upgrade `NSURLSessionStreamTask` and `NSURLSessionWebSocketTask` to use `Network.framework` (`nw_connection` / `nw_ws`) instead of IPv4-only sockets + `SecureTransport`, preserving custom headers/cookies and enabling `streamTaskWithNetService:`.
  4. Implement real `NSHTTPCookieStorage` (SQLite RFC 6265 cookie jar), `NSURLCredentialStorage` (in-memory + `SecItem` Keychain persistence), and RFC 9111 `NSURLCache` (`Cache-Control`, `ETag`, `Vary`, `removeAllCachedResponses`).
  5. Enable in-tree Apple OSS `CFNetServices.c` / `CFNetServiceBrowser.c` / `CFNetServiceMonitor.c` in `Frameworks/CFNetwork/Makefile`, fix `CFReadStreamCreateForHTTPRequest` headers/redirects/TLS, and implement `CFNetworkCopySystemProxySettings` + `CFNetworkCopyProxiesForURL` + PAC support backed by `SCDynamicStoreCopyProxies`.
- **Verification Gate (`tools/tests/HB-P8-NET-4-urlsession-gate.sh`, `FAILS=0` on `arm64` + `amd64`):**
  - **Headers, HTTP/2 & HTTP/3:** `NSURLSessionDataTask` sends `Authorization` + `X-Custom` headers over TLS 1.3 + HTTP/2 (`h2`) and HTTP/3 (`h3`) to local test server, verifies echoed headers, status 200, and `NSURLResponse` metadata.
  - **Persistence:** `NSHTTPCookieStorage` persists `Set-Cookie` across process restart; `NSURLCredentialStorage` persists HTTP Basic/Digest credentials in encrypted Keychain; `NSURLCache` serves cached response on `304 Not Modified` / `Cache-Control: max-age=60` and clears on `removeAllCachedResponses`.
  - **WebSocket & Proxy:** `NSURLSessionWebSocketTask` preserves custom upgrade headers and completes binary/text echo over `wss://`; `CFNetworkCopySystemProxySettings` reflects `SCDynamicStore` proxy config and routes `NSURLSession` through local HTTP proxy.

---

### 4.4 Upstream Dependency & SPDX License Audit Table

| Component | Upstream Repo / Source | Target Version | SPDX License | GPL/AGPL? | Duplicate Check | Staging Target (`../build/sysroot-{arm64,amd64}`) |
|---|---|---|---|---|---|---|
| OpenSSL | `https://github.com/openssl/openssl` | `3.5.10` LTS | `Apache-2.0` | **No** | Replaces EOL `3.0.18` in `build-sysroot-pcre-curl.sh` | `/usr/lib/lib{crypto,ssl}.3.dylib` + headers |
| `nghttp2` | `https://github.com/nghttp2/nghttp2` | `1.71.0` | `MIT` | **No** | New (not in `Libraries/` or `contrib/`) | `/usr/lib/libnghttp2.14.dylib` + headers |
| `ngtcp2` | `https://github.com/ngtcp2/ngtcp2` | `1.26.0` | `MIT` | **No** | New (not in `Libraries/` or `contrib/`) | `/usr/lib/libngtcp2.16.dylib`, `libngtcp2_crypto_ossl.0.dylib` |
| `nghttp3` | `https://github.com/ngtcp2/nghttp3` | `1.19.0` | `MIT` | **No** | New (not in `Libraries/` or `contrib/`) | `/usr/lib/libnghttp3.9.dylib` + headers |
| `c-ares` | `https://github.com/c-ares/c-ares` | `1.34.9` | `MIT` | **No** | New (not in `Libraries/` or `contrib/`) | `/usr/lib/libcares.2.dylib` + headers |
| `curl` (`libcurl`) | `https://github.com/curl/curl` | `8.24.0` | `curl` (MIT-like) | **No** | Upgrades existing `libcurl.4.dylib` (`contrib/curl` 8.7.1) | `/usr/lib/libcurl.4.dylib` + headers |
| Mozilla CA Bundle | `https://curl.se/ca/cacert.pem` | `2026-12-03` | `MPL-2.0` | **No** | Refreshes existing `/etc/ssl/cert.pem` | `/etc/ssl/cert.pem` (+ OpenSSL symlink) |
| `mDNSResponder` | In-tree `BSD/usr.sbin/mDNSResponder/` | `1096.100.3` | `Apache-2.0` / `BSD-3-Clause` | **No** | Reused in-tree (zero vendoring) | `/usr/sbin/mDNSResponder`, `/usr/lib/libdns_sd.dylib` |
| `SQLite3` | In-tree `BSD/lib/libsqlite3/` | In-tree | `Public Domain` | **No** | Reused in-tree (zero vendoring) | `/usr/lib/libsqlite3.dylib` |
| `zlib` / `zstd` | In-tree `BSD/lib/libz/`, `BSD/lib/libzstd/` | In-tree | `Zlib` / `BSD-3-Clause` | **No** | Reused in-tree (zero vendoring) | `/usr/lib/libz.1.dylib`, `/usr/lib/libzstd.dylib` |
| `securityd` & `configd` | Native EdenOS `Services/securityd/`, `SysApps/configd/` | In-tree | `MPL-2.0` | **No** | Native clean-room daemons | `/usr/libexec/securityd`, `/usr/libexec/configd` |

**Audit Result:** **0 GPL/AGPL dependencies**, **0 duplicate vendored libraries**, **100% dual-arch `arm64` + `amd64` C/CMake/Autotools cross-buildable**, and **100% FREEDOM-policy compliant**.
