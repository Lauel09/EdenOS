<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS Architecture Memo: VPN, `NetworkExtension.framework`, `utun` Tunneling, Split-DNS & System Proxy

**Author:** Research-Only Architect (Slot #6)  
**Date:** 2026-12-21  
**Target Architectures:** `arm64` (HVF / bare metal) and `amd64` (TCG / KVM / bare metal)  
**Policies:** Upstream-First (**strictly zero GPL/AGPL**; zero duplicate vendoring of `Libraries/` or `contrib/`), **FREEDOM Policy** (zero Apple Developer ID / `com.apple.developer.networking.networkextension` entitlement / System Extension approval lockdowns), **Harmony Design System** (`NSVisualEffectView` + semantic `NSAppearance` tokens + Phosphor vector symbols).

---

## Executive Summary

Unmodified macOS VPN/mesh clients (**Tailscale**, **WireGuard**, **Mullvad**, **Cloudflare WARP**, external **OpenVPN** binaries) and enterprise **HTTP/HTTPS/SOCKS5/PAC/WPAD** proxy environments rely on four tightly coupled Darwin subsystems:

1. **Kernel `utun` & Scoped Routing:** `AF_SYSTEM` / `SYSPROTO_CONTROL` (`com.apple.net.utun_control`), 4-byte protocol-info (PI) framing, `RTF_IFSCOPE` / `IP_BOUND_IF` / `IPV6_BOUND_IF` split-tunneling, and clean interface teardown on crash.
2. **Split-DNS & Dynamic Store Merging:** `configd` merging DHCP (`ipconfigd`), VPN (`State:/Network/Service/<ID>/DNS`, `SupplementalMatchDomains`, `MatchDomainsNoSearch`), manual overrides (`Setup:/Network/Global/DNS`), and `/etc/resolver/*` into a unified `dns_config_t` consumed by `dns_configuration_copy()`, `libresolv`, `mDNSResponder`, and `scutil --dns`.
3. **System Proxy, PAC & WPAD:** `SCDynamicStore` `State:/Network/Global/Proxies`, `CFNetworkCopySystemProxySettings`, `CFNetworkCopyProxiesForURL`, async `CFNetworkExecuteProxyAutoConfigurationURL`/`Script` evaluated in a sandboxed **`JavaScriptCore`** (`P8-WEB-1`) VM (zero duplicate JS engines), propagated automatically to `NSURLSession`/`libcurl` (`P8-NET-4`), `WKWebView` (`P8-WEB-3`), `Chromium`/`Electron` (`P8-APP-*`), `scutil --proxy`, and `networksetup`.
4. **`NetworkExtension.framework` & Daemons (`nehelper` / `nesessionmanager`):** Complete ObjC/Swift ABI (`NEVPNManager`, `NETunnelProviderManager`, `NEPacketTunnelProvider`, `NEPacketTunnelFlow`, `NETransparentProxyProvider`, `NEFilterDataProvider`) backed by XPC (`P8-APP-2`) and `authd` (`P8-SEC-3`) under EdenOS's **FREEDOM** policy.

Our `file:line` audit of EdenOS reveals that **XNU's `utun`, `necp`, `pf`, `ipsec`, `RTF_IFSCOPE`, and `IP_BOUND_IF`/`IPV6_BOUND_IF` are already compiled on both `arm64` and `x86_64`**, but **six concrete defects and missing layers** currently block real VPN and enterprise proxy workloads:

- **Critical XNU `utun` teardown bug:** `Kernel/xnu/bsd/net/if_utun.c:1464` uses `#ifdef UTUN_NEXUS` (which evaluates to **true** even when `#define UTUN_NEXUS 0` at line 55), calling `lck_mtx_destroy(&pcb->utun_input_chain_lock, ...)` on an uninitialized mutex on every `utun` close; plus `UTUN_OPT_MAX_PENDING_PACKETS` defaults to `1` (`if_utun.c:1487`).
- **Split-DNS & DHCP clobbering:** `SysApps/ipconfigd/eden-ipconfigd.c:663,760-761` unconditionally overwrites `/etc/resolv.conf` and `State:/Network/Global/DNS` on every DHCP renewal; `SysApps/configd/configd.c:309-358` ignores `Setup:/Network/Global/DNS`, `State:/Network/Service/<ID>/DNS`, `SupplementalMatchDomains`, and `/etc/resolver/*`; and `Libraries/Libsystem/libsystem_configuration/dnsinfo.c:111-180` only parses `/etc/resolv.conf` (with `nwi_state_copy()` returning `NULL` at line 205).
- **Broken PAC & missing async proxy APIs:** `Frameworks/CFNetwork/eden/CFNetworkEden.c:498-772` uses a hand-rolled `strstr()` parser instead of `JavaScriptCore`, omits `CFNetworkExecuteProxyAutoConfigurationURL`/`Script` and WPAD (`kCFNetworkProxiesProxyAutoDiscoveryEnable`), and both `CFNetworkEden.c:1032-1056` and `Frameworks/Foundation/NSURLSession.m:1888-1922` silently drop `kCFProxyTypeAutoConfigurationURL` and proxy credentials.
- **Missing CLI & `SCNetworkConfiguration` APIs:** `Frameworks/SystemConfiguration/EdenSC.c` lacks `SCNetworkService*`/`SCNetworkInterface*`/`SCNetworkSet*`/`SCNetworkProtocol*`/`SCNetworkConnection*`; `SysApps/scutil/scutil.c:471-505` lacks `--proxy`, `--nwi`, `--nc`, and interactive stdin scripting; and `networksetup` does not exist in the repository.
- **Missing `NetworkExtension.framework`, `nehelper`, and `nesessionmanager`:** Zero implementation exists under `Frameworks/` or `Services/`.
- **System Settings UI gap:** `CoreServices/SystemSettings/SSPaneViews.m:1277-1460` has no VPN or Proxy/PAC UI, and `SSBackend.m:1233` writes `Setup:/Network/Global/DNS` which `configd.c` never reads.

---

## 1. Exact EdenOS Codebase Gap Audit (`file:line` Evidence)

### 1.1 XNU Kernel (`if_utun`, `kern_control`, `rtsock`, Scoped Routes, `necp`, `pf`, `ipsec`)

| Subsystem | Inspected Path & Exact Lines | Current Status on `arm64` & `x86_64` | Concrete Gap / Bug |
| :--- | :--- | :--- | :--- |
| **Kernel build configs** | `Kernel/xnu/bsd/conf/files:248,250`; `Kernel/xnu/config/MASTER.arm64.qemu_virt:40,44,72-74`; `MASTER.arm64:34,38,68-70`; `MASTER.x86_64:32,36,61-63` | `NETWORKING_RELEASE`, `PF`, and `VPN = [ ipsec flow_divert necp content_filter ]` are enabled across `RELEASE`/`DEVELOPMENT`/`DEBUG` on **both** `arm64` and `x86_64`. | `utun`, `necp`, `pf`, and `ipsec` are already compiled in. (`pflog` enablement on `arm64` is tracked by `P8-SEC-5`.) |
| **`utun` control registration** | `Kernel/xnu/bsd/kern/bsd_init.c:160,950`; `Kernel/xnu/bsd/net/if_utun.h:46`; `Kernel/xnu/bsd/net/if_utun.c:1410-1414` | `utun_register_control()` runs at boot; registers `"com.apple.net.utun_control"` with `CTL_FLAG_PRIVILEGED \| CTL_FLAG_REG_EXTENDED`, 512 KB send/recv buffers, `UTUN_DEFAULT_MTU 1500` (`if_utun.c:228`). | Root (`uid == 0`) required to open `utun` (matches macOS; `nesessionmanager` mediates for non-root apps). |
| **`utun` uninitialized mutex destroy bug** | `Kernel/xnu/bsd/net/if_utun.c:55,1464,1489-1499` | `#define UTUN_NEXUS 0` at line 55. `utun_ctl_bind()` guards `lck_mtx_init(&pcb->utun_input_chain_lock, ...)` with `#if UTUN_NEXUS` (lines 1489–1499), **NOT compiled**. | **CRITICAL BUG:** `utun_free_pcb()` at `if_utun.c:1464` uses `#ifdef UTUN_NEXUS` (which is **TRUE** when `UTUN_NEXUS` is defined as `0`!), calling `lck_mtx_destroy()` on an uninitialized mutex on every `utun` close. Must change `#ifdef UTUN_NEXUS` → `#if UTUN_NEXUS`. |
| **`utun` socket options & queue depth** | `Kernel/xnu/bsd/net/if_utun.h:50-75`; `Kernel/xnu/bsd/net/if_utun.c:1487,2200-2265` | Active options: `UTUN_OPT_FLAGS (1)`, `UTUN_OPT_IFNAME (2)`, `UTUN_OPT_EXT_IFDATA_STATS (3)`, `UTUN_OPT_INC_IFDATA_STATS_IN/OUT (4,5)`, `UTUN_OPT_SET_DELEGATE_INTERFACE (15)`, `UTUN_OPT_MAX_PENDING_PACKETS (16)`. | 1) `UTUN_OPT_MAX_PENDING_PACKETS` defaults to `1` (`if_utun.c:1487`), causing tail-drops under bursty userspace reads unless raised (recommend default `64` or caller `setsockopt`). 2) Skywalk nexus options (`17..27`) return `ENOPROTOOPT` (`if_utun.c:2261`) because `UTUN_NEXUS == 0`; classic `AF_SYSTEM` socket I/O works for all target VPN clients. |
| **`utun` ioctls & protocol addresses** | `Kernel/xnu/bsd/net/if_utun.c:1631-1636,2686-2716`; `Kernel/xnu/bsd/netinet/in.c:674,1312`; `Kernel/xnu/bsd/netinet6/in6.c:1460-1461` | Interface created with `IFF_UP \| IFF_MULTICAST \| IFF_POINTOPOINT` + `IFEF_NOAUTOIPV6LL`. `utun_ioctl` handles `SIOCSIFMTU` and `SIOCSIFFLAGS`. `SIOCAIFADDR` (`in.c`) and `SIOCAIFADDR_IN6_{32,64}` (`in6.c`) are handled at protocol layer. | Functional once `utun_free_pcb` bug is fixed; requires dual-arch functional gate testing `SIOCAIFADDR` + `SIOCAIFADDR_IN6` + `SIOCSIFMTU` + `kqueue` `EVFILT_READ`/`EVFILT_WRITE`. |
| **`utun` crash teardown** | `Kernel/xnu/bsd/net/if_utun.c:1809-1921` | `utun_ctl_disconnect()` calls `utun_cleanup_family(ifp, AF_INET)` & `AF_INET6` and `ifnet_detach(ifp)` automatically on socket close or `SIGKILL`. | Works by design, blocked only by the `if_utun.c:1464` mutex destroy bug. |
| **Scoped routes & socket interface binding** | `Kernel/xnu/bsd/net/rtsock.c:440-476`; `Kernel/xnu/bsd/netinet/in.h:477`; `in_pcb.c:2913`; `ip_output.c:2791-2958`; `Kernel/xnu/bsd/netinet6/in6.h:664`; `ip6_output.c:2771,3008` | `RTF_IFSCOPE` is implemented in `rtsock.c`. Darwin uses **`IP_BOUND_IF` (25)** and **`IPV6_BOUND_IF` (125)** (not `SO_BOUND_IF`, which does not exist in XNU). | Complete in kernel; must be exercised in split-tunneling verification gate so VPN outer UDP sockets (`wireguard-go` / `tailscaled`) bind to physical `en0` (`IP_BOUND_IF`) while default route points to `utunN`. |
| **NECP & FREEDOM privilege check** | `Kernel/xnu/bsd/net/necp.c:553,618,963,2533,5967,6023,6087,7342,9896`; `Kernel/xnu/bsd/kern/kern_priv.c:69-112` | `necp.c` calls `priv_check_cred(..., PRIV_NET_PRIVILEGED_NECP_*)`. `kern_priv.c:91-95` grants privilege to `kauth_cred_getuid(cred) == 0` when `PRIVCHECK_DEFAULT_UNPRIVILEGED_FLAG` is clear and no MACF policy denies. | **FREEDOM-compliant:** Zero Apple entitlement/AMFI checks in `priv_check_cred`. `nesessionmanager` running as `uid 0` can install NECP policies directly. |

### 1.2 `SystemConfiguration`, `configd`, `ipconfigd`, `libsystem_configuration`, `libresolv`, `scutil`, `networksetup`

| Component | Inspected Path & Exact Lines | Concrete Gap / Defect |
| :--- | :--- | :--- |
| **`SystemConfiguration.framework`** | `Frameworks/SystemConfiguration/Makefile:9`; `Frameworks/SystemConfiguration/EdenSC.c:1531,1660-2245+`; `VPN*.c` | Only `EdenSC.c`, `SCSchemaDefinitions.c`, and `configUser.c` are compiled. `SCDynamicStore`, `SCDynamicStoreCopyProxies`, `SCNetworkReachability`, and `SCPreferences` exist, **but the entire `SCNetworkConfiguration` API (`SCNetworkService*`, `SCNetworkInterface*`, `SCNetworkSet*`, `SCNetworkProtocol*`, `SCNetworkConnection*`) is completely missing** (0 matches in `EdenSC.c`), and `VPN{Configuration,Tunnel,Flow,AppLayer,Private}.c` are 67–70 byte stubs. |
| **`configd`** | `SysApps/configd/configd.c:236-254,309-358,559-578` | 1) **No DNS merger:** Reads *only* `/etc/resolv.conf` into `State:/Network/Global/DNS` and `State:/Network/Service/eden-primary/DNS` (`configd.c:309-358`). Ignores `Setup:/Network/Global/DNS`, `Setup:/Network/Service/<ID>/DNS`, `State:/Network/Service/<ID>/DNS`, `SupplementalMatchDomains`, `MatchDomainsNoSearch`, and `/etc/resolver/*`. 2) **No `dnsinfo` / `nwi` publishing:** Never updates `com.apple.system.SystemConfiguration.dns_configuration` or `nwi` notifyd state. 3) **Hardcoded proxies:** `configd.c:559-578` hardcodes `State:/Network/Global/Proxies` to `{HTTPEnable: 0, HTTPSEnable: 0, FTPPassive: 1}` and never reads `Setup:/Network/Global/Proxies` or `preferences.plist`. |
| **`ipconfigd`** | `SysApps/ipconfigd/eden-ipconfigd.c:371-416,447-452,462-505,610-667,760-761` | 1) **DHCP renewal clobbers VPN DNS:** On every lease acquisition and renewal (`need_dhcp`), calls `write_resolv(&lease)` (overwriting `/etc/resolv.conf`) AND `SCDynamicStoreSetValue(ds, "State:/Network/Global/DNS", dns)` (`eden-ipconfigd.c:663`). Must instead publish *only* to its per-service key `State:/Network/Service/eden-dhcp-<ifname>/DNS` and let `configd`'s DNS merger compute `State:/Network/Global/DNS` and `/etc/resolv.conf`. 2) **Default route collision:** `route_change()` (`eden-ipconfigd.c:371-416`) writes an unscoped global `0.0.0.0/0` route; when a full-tunnel VPN is active, DHCP should install/maintain a scoped `RTF_IFSCOPE` route for `en0` without clobbering the VPN default route. |
| **`libsystem_configuration` (`dnsinfo` & `nwi`)** | `Libraries/Libsystem/libsystem_configuration/dnsinfo.c:111-180,205-256` | `dns_configuration_copy()` **only parses `/etc/resolv.conf`** (single resolver, max `C57_MAXNS=3`, no `configd` IPC, no `SupplementalMatchDomains`, no `scoped_resolver[]`, no `service_specific_resolver[]`, no `/etc/resolver/*`). `nwi_state_copy()` (`dnsinfo.c:205`) is an unimplemented stub returning `NULL`. |
| **`libresolv` & `mDNSResponder`** | `Libraries/Libsystem/libresolv/dns.c:52,69,787-895,925-975,1084`; `SysApps/mDNSResponder/com.apple.mDNSResponder.plist` | Apple's `libresolv/dns.c` already implements suffix-matching (`_pdns_get_handles_for_name`, `dns.c:925-975`) and `/etc/resolver/*` scanning (`dns.c:860-891`), **but** when `dns_control_mdns == 1` (default), `dns_open(NULL)` sets `DNS_FLAG_FORWARD_TO_MDNSRESPONDER` (`dns.c:1084`), bypassing `/etc/resolver` and capping `sc_dns_count = 1` (`dns.c:795`). Therefore both `dns_configuration_copy()` and `mDNSResponder` must consume the merged multi-resolver config from `configd`. |
| **`scutil`** | `SysApps/scutil/scutil.c:471-505` | Supports only `--dns`, `--get`, `--set`, `--show`, `--list`. **Missing:** `--proxy`, `--nwi`, `--nc` (`list`/`status`/`start`/`stop`), and interactive stdin command mode (`open`, `d.init`, `d.add`, `set`, `get`, `show`, `remove`, `quit` — required by OpenVPN `update-resolv-conf` / Tunnelblick / WireGuard `wg-quick` macOS scripts). |
| **`networksetup`** | Repo-wide search (`0` matches) | **Completely missing.** Unmodified macOS VPN scripts (`wg-quick`, Tailscale CLI helpers, corporate MDM/proxy scripts) invoke `/usr/sbin/networksetup` for `-listallnetworkservices`, `-getdnsservers`/`-setdnsservers`, `-getwebproxy`/`-setwebproxy`, `-getsecurewebproxy`/`-setsecurewebproxy`, `-getsocksfirewallproxy`/`-setsocksfirewallproxy`, `-getautoproxyurl`/`-setautoproxyurl`, `-getproxyautodiscovery`/`-setproxyautodiscovery`, `-getproxybypassdomains`/`-setproxybypassdomains`. |

### 1.3 `CFNetwork`, `NSURLSession`, `NetworkExtension`, and `SystemSettings`

| Component | Inspected Path & Exact Lines | Concrete Gap / Defect |
| :--- | :--- | :--- |
| **`CFNetwork.framework`** | `Frameworks/CFNetwork/Makefile:20-26`; `Frameworks/CFNetwork/eden/CFNetworkEden.c:50-79,498-772,774-888,1032-1056` | 1) Does not link `JavaScriptCore.framework`. 2) Missing `kCFNetworkProxiesProxyAutoDiscoveryEnable` (WPAD). 3) `CFNetworkCopyProxiesForAutoConfigurationScript` (`CFNetworkEden.c:498-772`) is a fragile C `strstr()` parser — cannot execute real JS PAC scripts (variables, regexes, loops, `myIpAddress()`, `dnsResolve()`, `isResolvable()`, `dnsDomainLevels()`, `weekdayRange()`, `dateRange()`, `timeRange()`). 4) **Missing async RunLoop PAC APIs:** `CFNetworkExecuteProxyAutoConfigurationURL` and `CFNetworkExecuteProxyAutoConfigurationScript` do not exist. 5) `_http_stream_open` (`CFNetworkEden.c:1032-1056`) only inspects `proxies[0]` and skips `kCFProxyTypeAutoConfigurationURL` because `kCFProxyHostNameKey` is `NULL`. |
| **`Foundation` (`NSURLSession`)** | `Frameworks/Foundation/NSURLSession.m:1888-1922,460-760` | 1) `NSURLSession.m:1898-1920` calls `CFNetworkCopyProxiesForURL`, inspects only `proxies[0]`, and checks `kCFProxyHostNameKey` — **silently ignoring PAC URLs (`kCFProxyTypeAutoConfigurationURL`) and PAC scripts**. 2) Does not pass `CURLOPT_PROXYUSERPWD` when `kCFProxyUsernameKey`/`kCFProxyPasswordKey` are present, nor try fallback proxies `proxies[1..N]`. 3) `NSURLSessionStreamTask` & `NSURLSessionWebSocketTask` (`NSURLSession.m:460-760`) open `nw_connection` directly without applying system/session proxy `HTTP CONNECT` or `SOCKS5` tunneling. |
| **`NetworkExtension.framework` & Daemons** | `Frameworks/` (absent); `Services/` (only `coreaudiod`, `securityd`) | No `NetworkExtension.framework`, no `nehelper`, and no `nesessionmanager` exist. (`ROADMAP.md:415` `P8-APP-6` lists only a future ABI stub; `P8-VPN-3` will provide the real functional framework and daemons.) |
| **`System Settings` Network Pane** | `CoreServices/SystemSettings/SSBackend.m:1102-1255`; `SSPaneViews.m:1277-1460` | Only displays IPv4 interfaces, DNS servers/search domains, and Wi-Fi. **Live bug:** `SSBackend.m:1233` writes `Setup:/Network/Global/DNS`, which `configd.c` ignores. Missing **VPN** configuration/toggle UI, **Proxies (HTTP/HTTPS/SOCKS5/PAC/WPAD/Bypass)** UI, and **Split-DNS / `utun` status** readout. |

---

## 2. First-Principles Apple/macOS Mechanism Analysis

### 2.1 `utun` Tunneling & Scoped Routing

#### Control Socket & Framing Lifecycle
1. **Creation:** A privileged process (`nesessionmanager`, `wireguard-go`, `tailscaled`, `mullvad-daemon`, `openvpn`) opens `socket(PF_SYSTEM, SOCK_DGRAM, SYSPROTO_CONTROL)`, resolves `"com.apple.net.utun_control"` via `ioctl(fd, CTLIOCGINFO, &ctl_info)`, and calls `connect(fd, &sc, sizeof(sc))` with `sc.sc_unit = 0` (auto-assign lowest `utunN`) or `sc.sc_unit = N + 1` (explicit `utunN`).
2. **Discovery & Tuning:** `getsockopt(fd, SYSPROTO_CONTROL, UTUN_OPT_IFNAME, name, &len)` retrieves `"utunN"`. `setsockopt(..., UTUN_OPT_MAX_PENDING_PACKETS, &64, ...)` prevents burst drops. `fcntl(fd, F_SETFL, O_NONBLOCK)` + `kqueue()` (`EVFILT_READ` / `EVFILT_WRITE`) drives the event loop.
3. **4-Byte PI Header:** Every packet read from or written to the `utun` fd is prefixed by a 4-byte **network-byte-order** address family (`htonl(AF_INET)` = `0x00000002`, `htonl(AF_INET6)` = `0x0000001e`) matching `utun_ctl_send` (`if_utun.c:1924-1940`) and `utun_framer` (`if_utun.c:2624-2658`).
4. **Address & MTU Configuration:** Userspace configures the interface via `SIOCAIFADDR` (IPv4 point-to-point local + peer + mask), `SIOCAIFADDR_IN6` (IPv6 prefix), and `SIOCSIFMTU` (typically `1280` for WireGuard/Tailscale/IPv6-safe or `1420` for WireGuard over 1500-byte Ethernet). TCP MSS clamping is enforced either in `pf` (`scrub on utun* max-mss 1240`) or by lowering the route/interface MTU so XNU's `tcp_mssopt()` advertises `MTU - 40` (IPv4) / `MTU - 60` (IPv6) automatically.
5. **Split-Tunneling & Anti-Loop Protection:**
   - **Underlay Socket Binding:** The VPN daemon's encrypted outer UDP/TCP transport socket binds to the physical interface via `setsockopt(udp_fd, IPPROTO_IP, IP_BOUND_IF, &en0_idx, sizeof(en0_idx))` (and `IPV6_BOUND_IF` for IPv6). This guarantees encrypted tunnel packets bypass the `utunN` default route and never create a routing loop.
   - **Scoped Routes (`RTF_IFSCOPE`):** The physical interface's DHCP default route is kept as a scoped route (`RTF_IFSCOPE`, `rtm_index = en0_idx`), while the VPN installs either a global default route (`0.0.0.0/0` → `utunN`) or the classic two-half override (`0.0.0.0/1` + `128.0.0.0/1` → `utunN` and `::/1` + `8000::/1` → `utunN`) plus specific split-tunnel CIDRs (`100.64.0.0/10` for Tailscale CGNAT).
   - **Crash Cleanup:** When the tunnel process exits or receives `SIGKILL`, the kernel closes the `AF_SYSTEM` fd, triggering `utun_ctl_disconnect()` (`if_utun.c:1809`) → address removal + `ifnet_detach(ifp)` + kernel route flush. `configd` receives the `PF_ROUTE` `RTM_IFINFO`/`RTM_DELETE` event and automatically removes any session-scoped `SCDynamicStore` keys (`SCDynamicStoreAddTemporaryValue`) owned by the dead process (`configd.c:200-233`), restoring pre-VPN DNS and routing cleanly.

### 2.2 `NetworkExtension.framework` & Daemon Stack (`nehelper` / `nesessionmanager`)

#### Required ObjC / Swift ABI Surface
To run unmodified macOS VPN apps and Swift/ObjC tunnel clients, `Frameworks/NetworkExtension/NetworkExtension.framework` must export the following classes and protocols with standard Darwin ABI (matching macOS 13–15 SDK headers):

| Layer | Classes / Protocols | Core Responsibilities |
| :--- | :--- | :--- |
| **VPN Manager & Session** | `NEVPNManager`, `NEVPNConnection`, `NEVPNProtocol`, `NEVPNProtocolIKEv2`, `NEVPNProtocolIPSec`, `NEOnDemandRule` (`Connect`/`Disconnect`/`Ignore`/`EvaluateConnection`), `NEVPNStatus` | Load/save VPN profiles (`nehelper`), start/stop tunnels (`nesessionmanager`), observe `NEVPNStatusDidChangeNotification`, configure IKEv2 (`openiked`) or IPsec parameters. |
| **Packet Tunnel Client** | `NETunnelProviderManager`, `NETunnelProviderSession`, `NETunnelProviderProtocol`, `NEProvider` | Discover/save custom packet-tunnel configs (`loadAllFromPreferencesWithCompletionHandler:`), start/stop tunnels, and send/receive app↔provider IPC messages (`sendProviderMessage:returnError:responseHandler:`). |
| **Packet Tunnel Provider** | `NEPacketTunnelProvider`, `NEPacketTunnelFlow`, `NEPacket`, `NETunnelNetworkSettings`, `NEPacketTunnelNetworkSettings` | Out-of-process provider lifecycle (`startTunnelWithOptions:completionHandler:`, `stopTunnelWithReason:completionHandler:`, `handleAppMessage:completionHandler:`), `setTunnelNetworkSettings:completionHandler:`, and async packet I/O (`readPacketsWithCompletionHandler:`, `readPacketObjectsWithCompletionHandler:`, `writePackets:withProtocols:`, `writePacketObjects:`) directly over the `utun` fd. |
| **Network Settings** | `NEIPv4Settings`, `NEIPv4Route`, `NEIPv6Settings`, `NEIPv6Route`, `NEDNSSettings`, `NEDNSOverHTTPSSettings`, `NEDNSOverTLSSettings`, `NEProxySettings`, `NEProxyServer` | Declarative IPv4/IPv6 addresses, included/excluded routes, split-DNS (`matchDomains`, `matchDomainsNoSearch`, `searchDomains`), and per-tunnel/global proxy settings pushed to `nesessionmanager` → kernel routes + `configd`. |
| **Transparent Proxy & Filter** | `NEAppProxyProviderManager`, `NETransparentProxyManager`, `NETransparentProxyProvider`, `NEAppProxyFlow`, `NEAppProxyTCPFlow`, `NEAppProxyUDPFlow`, `NENetworkRule`, `NEFilterManager`, `NEFilterProvider`, `NEFilterDataProvider`, `NEFilterFlow`, `NEFilterVerdict` | App-level TCP/UDP flow interception (`PF` `rdr` / `necp` flow divert) and connection filtering (`IOEdenAppFirewall` `P8-SEC-5` hook). |

#### XPC Lifecycle & Daemon Architecture

```mermaid
sequenceDiagram
    participant App as VPN App / System Settings
    participant NEH as nehelper (LaunchDaemon, uid 0)
    participant NESM as nesessionmanager (LaunchDaemon, uid 0)
    participant Auth as authd / SecurityAgent (P8-SEC-3)
    participant Prov as Tunnel Provider (.appex / helper)
    participant XNU as XNU Kernel (utun + rtsock + pf)
    participant Cfg as configd (SCDynamicStore)

    App->>NEH: XPC saveToPreferences (NEConfiguration plist)
    NEH->>Auth: Verify admin/user auth (FREEDOM: no Apple entitlement)
    Auth-->>NEH: Authorized
    NEH->>NEH: Persist /Library/Preferences/SystemConfiguration/com.apple.networkextension.plist
    App->>NESM: XPC startVPNTunnel (config UUID, options)
    NESM->>XNU: Open AF_SYSTEM utun_control -> utunN fd
    NESM->>Prov: Spawn .appex / helper via launchd/XPC, transfer utunN fd
    Prov->>NESM: setTunnelNetworkSettings (IPv4/IPv6/Routes/DNS/Proxy)
    NESM->>XNU: SIOCAIFADDR, SIOCSIFMTU, PF_ROUTE (included/excluded + RTF_IFSCOPE)
    NESM->>Cfg: SCDynamicStoreSetValue State:/Network/Service/ne-<uuid>/{IPv4,IPv6,DNS,Proxies}
    Cfg->>Cfg: Merge DNS & Proxies -> update dns_config_t + notifyd
    NESM-->>App: NEVPNStatusConnected
    Note over Prov,XNU: Data plane: Prov reads/writes utunN fd directly (zero daemon copy!)
```

- **Zero-Copy Data Plane:** `nesessionmanager` creates the `utunN` control socket (as `uid 0`) and passes the file descriptor to the out-of-process tunnel provider via Mach/XPC `xpc_dictionary_set_fd` (`P8-APP-2`). Once configured, `NEPacketTunnelFlow` reads/writes the `utunN` fd directly with `dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, utun_fd, ...)` — zero packets ever traverse `nesessionmanager`.
- **Provider Discovery (`.appex` and Standalone Helpers):** `nehelper` discovers providers in `<App>.app/Contents/PlugIns/*.appex` (checking `NSExtensionPointIdentifier == com.apple.networkextension.packet-tunnel` / `app-proxy` / `filter-data`) **and** `<App>.app/Contents/Library/SystemExtensions/*.systemextension` (treating System Extensions identically to `.appex` without macOS's SIP/notarization gate).

#### FREEDOM Policy Compliance (Non-Negotiable)
- **Zero Apple Developer ID / Entitlement Gating:** `nehelper` and `nesessionmanager` MUST NEVER check `com.apple.developer.networking.networkextension`, `com.apple.developer.system-extension.install`, provisioning profiles, or Apple notarization.
- **Zero System Extension Lockdown:** Any user-installed `.appex`, `.systemextension`, or standalone CLI daemon (`wireguard-go`, `tailscaled`, `mullvad-daemon`, `openvpn`) runs cleanly without SIP-locked approval prompts.
- **Normal Unix & `authd` Security:** Mutating system-wide VPN profiles, kernel routes, or opening raw `utun` sockets still respects standard Unix permissions (`uid 0`) and `authd` (`P8-SEC-3`, `system.services.systemconfiguration.network` right) so unprivileged background malware cannot silently hijack routes, while the user (or `sudo`) remains 100% sovereign.

### 2.3 Split-DNS & Resolver Architecture (`scutil --dns` / `/etc/resolver` / MagicDNS)

#### Unified Multi-Source DNS Merge Algorithm in `configd`
Currently, `ipconfigd` overwrites `/etc/resolv.conf` and `State:/Network/Global/DNS`, breaking any active VPN. Under the new architecture, **`configd` is the sole authority** that computes the merged DNS state from five inputs in strict precedence order:

1. **`/etc/resolver/<domain>` files** (highest precedence for explicit domain overrides, scanned via `kqueue` `EVFILT_VNODE` on `/etc/resolver`).
2. **VPN / Tunnel Services** (`State:/Network/Service/<VPN-ID>/DNS`, e.g., Tailscale `100.100.100.100`, WireGuard, `nesessionmanager` `ne-<uuid>`):
   - **Split-DNS (`SupplementalMatchDomains` non-empty, no `""` wildcard):** Creates one scoped/supplemental `dns_resolver_t` per match domain (e.g., `ts.net`, `corp.internal`) with `search_order = 100000` (ahead of default `200000`). Unless `MatchDomainsNoSearch == 1`, also appends those domains to the primary search list.
   - **Full-Tunnel DNS (`SupplementalMatchDomains` contains `""` or `OverridePrimary == 1`):** Replaces the primary default resolver (`resolver #1`, `search_order = 50000`) so **zero DNS queries leak** to the physical interface's DHCP DNS server.
3. **User Manual Overrides** (`Setup:/Network/Global/DNS` or `Setup:/Network/Service/<ID>/DNS`, written by `System Settings` or `networksetup -setdnsservers`).
4. **Physical Interface DHCP Services** (`State:/Network/Service/eden-dhcp-<ifname>/DNS`, written by `ipconfigd` — **never** directly to `State:/Network/Global/DNS` or `/etc/resolv.conf`!).
5. **Fallback `/etc/resolv.conf`** (only if no `State:`/`Setup:` DNS service exists, e.g., static early-boot environments).

#### Propagation to All Consumers Without Leaks
- **`configd` → `dns_config_t` Shared Snapshot:** Whenever any input changes, `configd` recomputes the ordered `dns_config_t` (global `resolver[]` + per-interface `scoped_resolver[]`), atomically writes a compatibility `/etc/resolv.conf` containing **only the active primary default resolver(s)** (never mixing DHCP DNS into a full-tunnel VPN!), serializes the full `dns_config_t` binary blob to a `configd` MIG endpoint (or shared memory `/var/run/dnsinfo.bin` + `configd` RPC), and posts `notify_post("com.apple.system.SystemConfiguration.dns_configuration")`.
- **`libsystem_configuration` (`dns_configuration_copy`)**: Reads the merged multi-resolver snapshot from `configd` (falling back to `/etc/resolv.conf` only if `configd` is unreachable), returning all `resolver[]` (including `domain`, `search_order`, `if_index`, `flags`) and `scoped_resolver[]`. Also implements `nwi_state_copy()` from `configd` interface state.
- **`mDNSResponder` & `libresolv`:** `mDNSResponder` listens for `com.apple.system.SystemConfiguration.dns_configuration` and routes queries by longest-suffix match (`*.ts.net` → `100.100.100.100` over `utunN` via `IP_BOUND_IF`, `*.local` → mDNS multicast, everything else → primary default resolver). `libresolv` (`dns.c`) already performs identical suffix-matching when `dns_configuration_copy()` returns multiple resolvers.
- **DHCP Renewal Immunity:** When `ipconfigd` renews a DHCP lease on `en0`, it updates *only* `State:/Network/Service/eden-dhcp-en0/DNS`. `configd` re-runs the merge: if a full-tunnel VPN is active, primary DNS remains the VPN's nameserver; if a split-DNS VPN is active, default DNS updates to the new DHCP servers while `*.ts.net` / `*.corp.internal` supplemental resolvers remain completely intact.

### 2.4 System Proxy, PAC & WPAD Architecture

#### Canonical `SCDynamicStore` Schema (`State:/Network/Global/Proxies`)
`configd` merges `Setup:/Network/Global/Proxies` (persisted in `preferences.plist` by `networksetup` / `System Settings`) with active VPN `State:/Network/Service/<VPN-ID>/Proxies` into `State:/Network/Global/Proxies` supporting the full Apple key set:
- `HTTPEnable` (0/1), `HTTPProxy` (host), `HTTPPort` (int), `HTTPUser`, `HTTPPassword` (or Keychain lookup)
- `HTTPSEnable` (0/1), `HTTPSProxy` (host), `HTTPSPort` (int)
- `SOCKSEnable` (0/1), `SOCKSProxy` (host), `SOCKSPort` (int)
- `ProxyAutoConfigEnable` (0/1), `ProxyAutoConfigURLString` (URL), `ProxyAutoConfigJavaScript` (inline script)
- `ProxyAutoDiscoveryEnable` (0/1 — WPAD: DHCP Option 252 from `ipconfigd` → `http://wpad/wpad.dat` fallback)
- `ExceptionsList` (`["*.local", "169.254/16", "127.0.0.1", "localhost", ...]`), `ExcludeSimpleHostnames` (0/1)

#### Sandboxed `JavaScriptCore` PAC Evaluator (Zero Duplicate JS Engines)
Instead of the fragile C string parser in `CFNetworkEden.c:498-772` or vendoring LGPL `libproxy` / a second JS engine, `CFNetwork.framework` links EdenOS's already-landed **`JavaScriptCore.framework` (`P8-WEB-1`)** (using `dlopen` fallback or direct link):
- **Isolated `JSContextGroupRef` + `JSGlobalContextRef`:** Each PAC evaluation runs in a dedicated, clean JS context with a **200 ms watchdog timeout** (`JSContextGroupSetExecutionTimeLimit` or worker thread cancellation) and zero access to filesystem/DOM APIs.
- **Standard Netscape/Apple PAC Helper Library:** Pre-inject the complete RFC/Mozilla/Apple helper suite:
  - Pure JS helpers: `isPlainHostName`, `dnsDomainIs`, `localHostOrDomainIs`, `dnsDomainLevels`, `shExpMatch`, `weekdayRange`, `dateRange`, `timeRange`, `isInNet` (IPv4 CIDR/mask), `isInNetEx` (IPv4 + IPv6).
  - Native C callbacks bound via `JSObjectMakeFunctionWithCallback`: `dnsResolve(host)`, `dnsResolveEx(host)`, `isResolvable(host)`, `isResolvableEx(host)`, `myIpAddress()`, `myIpAddressEx()` (backed by `getaddrinfo`/`getifaddrs` with bounded 1 s DNS timeout).
- **Async RunLoop & Cached PAC Fetch:** Implement `CFNetworkExecuteProxyAutoConfigurationURL(pacURL, targetURL, cb, clientContext)` and `CFNetworkExecuteProxyAutoConfigurationScript(script, targetURL, cb, clientContext)` with in-memory PAC script caching (keyed by URL + `ETag`/`Cache-Control`/5 min TTL, invalidated immediately on `State:/Network/Global/Proxies` change notifications) so `CFNetworkCopyProxiesForURL` + `NSURLSession` never re-fetch `proxy.pac` on every HTTP request.
- **Universal Propagation:**
  1. **`NSURLSession` (`Frameworks/Foundation/NSURLSession.m`):** Resolve `kCFProxyTypeAutoConfigurationURL` / `kCFProxyTypeAutoConfigurationJavaScript` via the cached JSC PAC evaluator before submitting to `libcurl`; pass `CURLOPT_PROXY` (`http://`, `https://`, `socks5h://`) + `CURLOPT_PROXYUSERPWD`; iterate fallback proxies `proxies[1..N]` on `CURLE_COULDNT_CONNECT` to proxy; also wire `HTTP CONNECT` / `SOCKS5` for `NSURLSessionStreamTask` & `NSURLSessionWebSocketTask`.
  2. **`WKWebView` (`P8-WEB-3`):** `WPENetworkProcess` (`libsoup 3`) reads `CFNetworkCopySystemProxySettings()` / `CFNetworkCopyProxiesForURL()` via a thin `GProxyResolver` adapter.
  3. **`Chromium` / `Electron` (`P8-APP-*`):** Unmodified macOS Chromium already calls `SCDynamicStoreCopyProxies`, `CFNetworkCopySystemProxySettings`, and `CFNetworkExecuteProxyAutoConfigurationURL` — implementing these exact Apple APIs makes Chromium/Electron/VS Code/Slack inherit EdenOS system proxies and PAC scripts with zero patches.
  4. **CLI Tools:** `scutil --proxy` dumps `State:/Network/Global/Proxies` in exact macOS format; `networksetup` reads/writes `Setup:/Network/Global/Proxies` via `SCPreferences` and triggers `configd` refresh.

---

## 3. Upstream-First Evaluation Matrix (Strictly Zero GPL/AGPL)

Cross-checked against EdenOS's existing `Libraries/` (27 entries) and `contrib/` (`curl`, `expat`, `indium`, `lcms2`, `libarchive`, `lzfse`, `mandoc`, `openjpeg`, `pdfium`, `speexdsp`, `sqlite3`) — **zero duplicate vendoring**.

| Domain | Candidate Upstream | Repo / Version | License | Verdict | Dual-Arch (`arm64` + `amd64`) & Integration Rationale |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **WireGuard (Userspace)** | **`WireGuard/wireguard-go`** | `git.zx2c4.com/wireguard-go` (`0.0.20250522`) | **MIT** | **ADOPT (Primary)** | Official reference userspace WireGuard with native macOS `utun` (`utun[0-9]+` / `WG_TUN_NAME_FILE`) and UAPI control socket (`/var/run/wireguard/*.sock`). Trivial dual-arch cross-build (`GOOS=darwin GOARCH=arm64\|amd64`). Zero C/Rust FFI fragility; serves as both in-box WireGuard backend and dual-arch `utun` verification target. |
| **WireGuard (Userspace Alt)** | `cloudflare/boringtun` | `github.com/cloudflare/boringtun` (`v0.7.1` crate) | **BSD-3-Clause** | **OPTIONAL / SECONDARY** | Fast Rust userspace WireGuard with C FFI (`wireguard_ffi.h`) and macOS `utun` support, but upstream README warns `master` is undergoing restructuring (must pin crates.io `v0.7.1`) and adds Rust toolchain weight if not already required. Use `wireguard-go` first; `boringtun` remains a clean permissive option if embedding WireGuard in-process inside a C/Swift `NEPacketTunnelProvider`. |
| **WireGuard (Kernel Linux)** | Linux `wireguard-linux` | kernel.org | **GPL-2.0** | **REJECT** | Strictly forbidden by EdenOS's zero-GPL policy. |
| **WireGuard (Kernel FreeBSD)** | FreeBSD `sys/dev/if_wg` | `cgit.freebsd.org/src` (`FreeBSD 15.x`) | **BSD-2-Clause-FreeBSD** | **DEFER (Post-Phase 8)** | Permissive license, but porting FreeBSD `ifnet`/crypto KPIs + `mbuf` locking to XNU KPIs carries high maintenance/security risk (e.g., `FreeBSD-SA` errata) for minimal gain over `utun` + `wireguard-go` on desktop/QEMU. Revisit only if >5 Gbps kernel-space WireGuard is needed on bare metal. |
| **Mesh VPN Compat Target** | **`tailscale/tailscale`** | `github.com/tailscale/tailscale` (`v1.8x+`) | **BSD-3-Clause** | **ADOPT (Compat / Test Target)** | Unmodified Darwin `tailscaled` + `tailscale` CLI exercises `utun`, `IP_BOUND_IF`, `SCDynamicStore` split-DNS (`SupplementalMatchDomains` for MagicDNS `*.ts.net`), and `NEPacketTunnelProvider` (GUI variant). Cross-builds cleanly for `darwin/arm64` and `darwin/amd64`. |
| **IKEv2 / IPsec Daemon** | **`openiked/openiked-portable`** | `github.com/openiked/openiked-portable` (`7.4` / `master`) | **ISC** | **ADOPT** | Active portable port of OpenBSD `iked` (C, CMake, links EdenOS's existing **OpenSSL 3.5 LTS** from `P8-NET-1`, zero duplicate crypto). Talks directly to XNU's already-compiled `PF_KEY` / `ipsec` (`MASTER.*` `VPN = [ ipsec ... ]`). Backs `NEVPNProtocolIKEv2` cleanly on both `arm64` and `amd64`. |
| **IKEv2 / IPsec Alt** | `strongSwan` | strongswan.org | **GPL-2.0+** | **REJECT** | Strictly forbidden by EdenOS's zero-GPL policy. |
| **OpenVPN** | `OpenVPN/openvpn` | openvpn.net | **GPL-2.0** | **REJECT (In-Tree Vendoring)** | Strictly forbidden in-tree. **External user binary compatibility** is 100% supported over `utun` (`--dev utun`) + `scutil` interactive stdin scripting + `route`/`ifconfig` without vendoring a single line of OpenVPN code. |
| **Proxy / PAC Engine** | **In-tree `JavaScriptCore` (`P8-WEB-1`) + `libcurl` (`P8-NET-4`)** | Already staged in `Frameworks/JavaScriptCore` & `contrib/curl` | **BSD-2-Clause / LGPL-2.1 (JSC) + MIT (curl)** | **ADOPT** | Zero new external dependencies, zero duplicate JS engines, native macOS `CFNetwork` architecture. |
| **Proxy / PAC Alt** | `libproxy/libproxy` | `github.com/libproxy/libproxy` (`0.5.x`) | **LGPL-2.1** | **REJECT** | Unnecessary LGPL dependency + pulls GLib/Duktape/QuickJS duplicates when `JavaScriptCore` and `SCDynamicStore` are already in-tree. |

---

## 4. File-Disjoint Phase 8 Work Packages (`P8-VPN-1`..`P8-VPN-4`) & Dual-Arch Verification Gates

All four work packages are strictly file-disjoint from each other and from in-flight Phase 8 tracks (`P8-NET-1..4`, `P8-WEB-1`, `P8-APP-2`, `P8-SEC-3`, `P8-SEC-5`, `P8-HARM-4`). Note: `P8-APP-6` (`ROADMAP.md:415`) mentions an empty `NetworkExtension` ABI stub; `P8-VPN-3` takes sole ownership of `Frameworks/NetworkExtension/**` and supersedes any stub.

### Dependency Graph

```
P8-NET-2 (configd/SC) ──► P8-VPN-1 (XNU utun + Split-DNS + SCNetConfig + scutil/networksetup)
                              │
P8-WEB-1 (JSC) + P8-NET-4 ───┼──► P8-VPN-2 (CFNetwork JSC PAC/WPAD + NSURLSession Proxy)
                              │
P8-APP-2 (XPC) + P8-SEC-3 ───┼──► P8-VPN-3 (NetworkExtension.framework + nehelper + nesessionmanager + openiked + wireguard-go)
+ P8-SEC-5 (pf/AppFW)         │
                              ▼
P8-HARM-4 (Harmony UI) ──────► P8-VPN-4 (System Settings VPN & Proxies Pane + SystemUIServer VPN Menu Extra)
```

### Work Package Breakdown

| ID | Owned Paths (Strictly Disjoint) | Dependencies | Key Deliverables | Dual-Arch (`arm64` HVF + `amd64` TCG) Verification Gate |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-VPN-1`** | `Kernel/xnu/bsd/net/if_utun.c`, `Frameworks/SystemConfiguration/{EdenSC.c,SCNetworkConfiguration.c,Makefile}`, `SysApps/configd/configd.c`, `SysApps/ipconfigd/eden-ipconfigd.c`, `Libraries/Libsystem/libsystem_configuration/dnsinfo.c`, `SysApps/scutil/scutil.c`, `BSD/usr.sbin/networksetup/**`, `tools/tests/HB-P8-VPN-1-utun-splitdns-gate.sh` | `P8-NET-2` | 1) Fix `if_utun.c:1464` `#ifdef UTUN_NEXUS` → `#if UTUN_NEXUS` mutex destroy bug & raise default `UTUN_OPT_MAX_PENDING_PACKETS` to `64`. 2) Implement `configd` 5-tier DNS & Proxy merger (supporting `SupplementalMatchDomains`, `MatchDomainsNoSearch`, `/etc/resolver/*`, `OverridePrimary`, and `Setup:/Network/Global/{DNS,Proxies}`). 3) Fix `eden-ipconfigd.c` to publish to `State:/Network/Service/eden-dhcp-<if>/DNS` and scoped `RTF_IFSCOPE` routes so DHCP renewals never clobber VPN DNS/routes. 4) Upgrade `dns_configuration_copy()` & `nwi_state_copy()` in `dnsinfo.c` to read merged `configd` state. 5) Implement `SCNetworkService*`/`SCNetworkInterface*`/`SCNetworkSet*`/`SCNetworkProtocol*`/`SCNetworkConnection*` in `SystemConfiguration`. 6) Add `--proxy`, `--nwi`, `--nc`, and interactive stdin mode to `scutil`; implement `/usr/sbin/networksetup`. | **`HB-P8-VPN-1-utun-splitdns-gate.sh --arch both`**: (a) Create/destroy 100 `utun` interfaces in a loop (`0` kernel panics, `0` leaked ifnets, `SIGKILL` crash cleanup verified); (b) Dual-end `utun0`↔`utun1` userspace loopback packet forwarding with `SIOCAIFADDR` + `SIOCAIFADDR_IN6` + `IP_BOUND_IF` scoped routing + `kqueue` readiness; (c) Split-DNS test: inject `State:/Network/Service/vpn-test/DNS` with `SupplementalMatchDomains=["corp.eden"]` + local UDP DNS responder, trigger a simulated DHCP renewal in `ipconfigd`, verify `corp.eden` resolves via VPN DNS while public names resolve via DHCP DNS, and `scutil --dns` / `/etc/resolver/test.local` match; (d) `networksetup` + `scutil --proxy` round-trip. (`FAILS=0` on both arches.) |
| **`P8-VPN-2`** | `Frameworks/CFNetwork/{Makefile,eden/CFNetworkEden.c,eden/CFNetworkPAC_JSC.c}`, `Frameworks/Foundation/NSURLSession.m` (proxy block + Stream/WS proxy), `tools/tests/HB-P8-VPN-2-proxy-pac-gate.sh` | `P8-VPN-1`, `P8-WEB-1`, `P8-NET-4` | 1) Replace fragile C `strstr()` PAC parser in `CFNetworkEden.c` with sandboxed `JavaScriptCore` (`P8-WEB-1`) evaluator + full PAC helper library (`isPlainHostName`, `dnsDomainIs`, `localHostOrDomainIs`, `shExpMatch`, `isInNet`, `isInNetEx`, `myIpAddress`, `dnsResolve`, `isResolvable`, `dnsDomainLevels`, `weekdayRange`, `dateRange`, `timeRange`) with 200 ms watchdog. 2) Implement async `CFNetworkExecuteProxyAutoConfigurationURL` & `CFNetworkExecuteProxyAutoConfigurationScript` + cached PAC fetch + WPAD (`kCFNetworkProxiesProxyAutoDiscoveryEnable`). 3) Fix `NSURLSession.m` & `CFNetworkEden.c` `_http_stream_open` to evaluate PAC URLs, support `CURLOPT_PROXYUSERPWD`, iterate proxy fallbacks, and tunnel `StreamTask`/`WebSocketTask` through HTTP `CONNECT` / `SOCKS5`. | **`HB-P8-VPN-2-proxy-pac-gate.sh --arch both`**: Spin up local HTTP `CONNECT`, SOCKS5, and PAC-serving HTTP test servers in guest; configure `State:/Network/Global/Proxies` via `networksetup`; verify (a) `FindProxyForURL` JS script with variables, regexes, `isInNet`, and `dnsResolve` routes `*.proxied.test` → HTTP proxy, `*.socks.test` → `SOCKS5`, `*.direct.test` → `DIRECT`; (b) `NSURLSession` dataTask + WebSocketTask honor PAC URL, authenticated proxy (`407`→creds), and proxy fallback; (c) Infinite-loop malicious PAC script terminates cleanly at 200 ms watchdog without hanging caller. (`FAILS=0` on both arches.) |
| **`P8-VPN-3`** | `Frameworks/NetworkExtension/**`, `Services/nehelper/**`, `Services/nesessionmanager/**`, `contrib/openiked/**`, `tools/build-vpn-upstream.sh`, `tools/tests/HB-P8-VPN-3-ne-wireguard-ikev2-gate.sh` | `P8-VPN-1`, `P8-VPN-2`, `P8-APP-2`, `P8-SEC-3`, `P8-SEC-5`, `P8-NET-1` | 1) Implement `NetworkExtension.framework` full ObjC/Swift ABI (`NEVPNManager`, `NEVPNConnection`, `NEVPNProtocolIKEv2`, `NETunnelProviderManager`/`Session`/`Protocol`, `NEPacketTunnelProvider`/`Flow`/`NetworkSettings`, `NEIPv4Settings`, `NEIPv6Settings`, `NEDNSSettings`, `NEProxySettings`, `NETransparentProxyProvider`, `NEFilterDataProvider`). 2) Build `nehelper` and `nesessionmanager` LaunchDaemons over `P8-APP-2` XPC + `P8-SEC-3` `authd` under **FREEDOM** policy (zero Apple Developer ID / entitlement / System Extension gating). 3) Cross-build `openiked-portable` (`ISC`, linking `OpenSSL 3.5`) for `NEVPNProtocolIKEv2` and stage `wireguard-go` (`MIT`) as dual-arch WireGuard backend & verification target. 4) Zero-copy `utun` fd handoff from `nesessionmanager` to out-of-process `.appex` providers. | **`HB-P8-VPN-3-ne-wireguard-ikev2-gate.sh --arch both`**: (a) Unprivileged app saves & starts an unsigned `.appex` `NEPacketTunnelProvider` (FREEDOM check: zero entitlement/signing errors), verifies `NEPacketTunnelFlow` read/write round-trip + split-DNS + clean teardown on provider `SIGKILL`; (b) Dual-end `wireguard-go` encrypted `utun` loopback tunnel (`10.200.0.1` ↔ `10.200.0.2`) verified with ICMP ping + 10 MiB TCP throughput & SHA-256 integrity check; (c) `openiked` IKEv2 loopback SA establishment over XNU `ipsec`/`PF_KEY`; (d) Unmodified Darwin `tailscaled` binary smoke check (creates `utun`, registers `SCDynamicStore` MagicDNS key without crashing). (`FAILS=0` on both arches.) |
| **`P8-VPN-4`** | `CoreServices/SystemSettings/{SSVPNPane.*,SSProxySheet.*,SSNetworkPane*,SSBackend.m,SSAppController.m}`, `CoreServices/SystemUIServer/{VPNMenuExtra.*,SystemUIServer.m}`, `tools/tests/HB-P8-VPN-4-vpn-proxy-ui-gate.sh` | `P8-VPN-1..3`, `P8-HARM-4` | **UI-only Harmony pass** (strictly separated from backend plumbing): 1) Add **VPN** & **Proxies (HTTP/HTTPS/SOCKS5/PAC/WPAD/Bypass)** sections to `System Settings` (`Network & VPN` pane) wired to `NEVPNManager`/`NETunnelProviderManager` + `SCPreferences`/`configd`, fixing the `SSBackend.m:1233` `Setup:/Network/Global/DNS` wiring. 2) Add optional **VPN Status Menu Extra** in `SystemUIServer` (live connection state, elapsed timer, quick connect/disconnect). 3) Strictly use shared `AppKit` + `SkyLight` Harmony semantic `NSColor`/`NSAppearance` tokens, `NSVisualEffectView` (backdrop blur opt-in/OFF default), and Phosphor (`MIT`) vector symbols via `CoreUI`. | **`HB-P8-VPN-4-vpn-proxy-ui-gate.sh --arch both`**: Functional UI round-trip (toggle VPN profile, save PAC URL + HTTP proxy, verify `scutil --proxy` & `NEVPNStatusConnected`), PLUS **mandatory Vision-Critique Loop**: boot QEMU, capture `2x` Retina Light + Dark QMP PNG screenshots of `System Settings -> Network & VPN` and `SystemUIServer` VPN popover, visually inspect against `/Users/ariya/eden-os/desktop-mockup.jpeg`, document concrete visual defects, and complete `>= 2` critique-and-fix passes (`FAILS=0` on both arches). |

---

## 5. Summary of Architectural Guardrails & Non-Goals

- **Zero GPL/AGPL Guarantee:** All recommended upstream components are strictly permissive (`wireguard-go` MIT, `tailscale` BSD-3-Clause, `openiked-portable` ISC, `boringtun` BSD-3-Clause if ever needed, in-tree `JavaScriptCore`/`libcurl`/`OpenSSL 3.5`). Linux kernel WireGuard, `strongSwan`, in-tree `OpenVPN`, and `libproxy` are explicitly rejected.
- **No Premature Kernel WireGuard Port:** Defer FreeBSD `if_wg` until userspace `utun` + `wireguard-go` is proven on both `arm64` and `amd64`; all target macOS VPN apps (Tailscale, WireGuard, Mullvad, Cloudflare WARP, OpenVPN) use userspace `utun` on Darwin.
- **Strict Separation of Plumbing and UI:** `P8-VPN-1..3` land and verify all kernel, daemon, DNS, PAC, and `NetworkExtension` plumbing headless before `P8-VPN-4` runs its dedicated Harmony UI + QMP Vision-Critique pass.
