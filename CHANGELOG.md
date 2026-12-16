## 2026-12-16 - B114 gate PASS: networking CLI 17 (netstat -R/-x/-S: llreach_info reachability table, -x RSSI/LQM/NPM, SIOCGIFINTERFACESTATE lqm/rrc/availability with Apple's text; B114-NETSTAT-GATE PASS x2 warm; promoted netstat 9c1b6923, probe bf15e0d4, golden c245b660)
## 2026-12-16 - C256 gate PASS: libsystem_c breadth 19 (3465 host cases = C249 3360 + 105 new in 10 families: memops1, stdio14, string7, wchar8, locale14, glob13, time7, scanf8, ndbm3, regex14; warm PASS C256-CHECK PASS n=3463 matched=3463 diffs=0 skipped=2 (tzdata tz2.10, glob11.12 as root); memops1 pins bcmp/bzero/memset_pattern* through libsystem_platform re-exports, no libsystem_c change host-pinned; promoted survey f3f51c0d, golden f22306e7)
## 2026-12-16 - C253 gate PASS: libxpc breadth 30 (390 host-pinned lines, 13 groups/334 cases: format-string dictionary grammar, mach send COPY/MOVE disposition, send-once second-extract trap, array copy mach send range, readonly shmem, inspect descriptions, apply_f, inline data max, bundle id/xpcservice; fixes xpc_create_with_format grammar, %value double release, unknown-conversion and NULL-format traps, COPY_SEND vs MOVE_SEND, second-extract and array-range traps, XPC_ARRAY_APPEND, readonly PROT_READ; promoted libxpc a0c9b1a2, probe 1f69275f, golden fa930711)
## 2026-12-16 - F161 gate PASS: Foundation breadth 31 (F161-GATE PASS diff=0 on a 10-family survey: NSFileManager, NSProcessInfo, NSThread/runloop, NSNotificationCenter, NSTimeZone/DST exact transitions, URL parsing, NSJSONSerialization, NSUserDefaults, NSScanner, NSRegularExpression; fixes NSURL empty-path edges, NSScanner matched substring, NSThread main isExecuting/threadPriority, NSRunLoop currentMode, NSFileManager contentsEqual, NSRegularExpression flags/enumerate, NSTimeZone absolute names and zoneinfo walk; Foundation 8386da77 promoted)
## 2026-12-16 - C255 gate PASS: libresolv breadth 14 (316 host-pinned lines = C247 273 kept in order + 43 new: dns_open search order, dn_expand/dn_skipname eom edges, res_nopt corners, retry matrix, hostent parsing, resolver state edges; warm PASS r2 after r1 L13 nscount FAIL; promoted probe cf54a19c, golden 04eca241; libresolv unchanged 8bb8bc54)
## 2026-12-16 - C254 gate PASS: libsystem_info breadth 13 (222 host-pinned lines covering getifaddrs/lo0 invariants, if_nametoindex/if_indextoname round trips, netdb struct layouts and EAI_/AI_/NI_/RES_ constants, resolver state and 255-byte encoded-name limit, freeaddrinfo edges, gai_strerror text, servent/protoent/hostent from files, gethostbyname2 edges; warm PASS x3 C254-CHECK PASS 222 notes=0; probe-only, no library change)
## 2026-12-16 - HB-phase4-iohid PASS: Phase 4 Pillar A — End-to-End IOHIDFamily / RavynVirtIOHID -> com.apple.iohideventsystem Mach Event Stream (`RavynVirtIOHID.cpp` adds `EV_REL` / `virtio-mouse-pci` support via `inputHasRel()`, `setRelative()`, `postRel()`, and `EV_SYN` frame batching across both legacy and modern `IOHIDEventService` nubs; `com.apple.hidd.plist` updated to `RunAtLoad=true`/`KeepAlive=true` checking in `com.apple.iohideventsystem` via `launchd` `bootstrap_check_in` as root; `ravyn-hidd.c` fixes `CFStringRef` leaks, dead-client port cleanup + slot reuse, and logs `W2HIDD-CHECKIN ok`; `Kernel/IOKitUser/hid.subproj/IOHIDEvent.{h,cpp}` adds `IOHIDEventCreateKeyboardEvent`/`CreateRelativePointerEvent`/`CreateMouseEvent` and timestamp/sender/flags/value setters; `IOHIDEventSystemClient.c` fixes `MACH_SEND_MSG | MACH_SEND_TIMEOUT` flags and `options` serialization in `IOHIDEventSystemClientDispatchEvent`; cold `BULKTEST` `HB-phase4-iohid-probe --hw` with QMP `virtio-keyboard`/`virtio-tablet`/`virtio-mouse` PASS `HB-PHASE4-IOHID-PASS totalEvents=10` `A8 SERIAL PASS` verifying `bootstrap_look_up` + hijack rejection, 3 hardware `IOHIDEventService` providers, 4 synthetic key/pointer round-trips with exact timestamps/senderIDs/coordinates, and 6 real hardware key/tablet/mouse/button events; promoted `RavynVirtIOHID` `babd604c`, `kernelcache` `9832a3ee`, `IOKit` `5bc23d14`, `hidd` `4ad819c2`, `com.apple.hidd.plist` `fef15f0f`, `HB-phase4-iohid-probe` `8a28e175`)
## 2026-12-16 - HB-phase4-skylight PASS: Phase 4 Pillars C & D — Live SkyLight WindowServer LaunchDaemon + Multi-Window IOSurface Compositing (`com.apple.WindowServer.plist` `RunAtLoad=true` checks in all 9 SkyLight Mach services via `launchd` `bootstrap_check_in` including `com.apple.windowserver.active`, `com.apple.windowserver`, `com.apple.CARenderServer`, `com.apple.CoreDisplay.master`; removes frozen `rpc.h`/`/dev/fb` shm path from `Frameworks/SkyLight/SkyLight.c`; wires `SLSSetWindowSurface`/`SLSSetWindowSurfacePort`/`SLSSetWindowAlpha`/`SLSSetWindowOpacity`/`SLSSetWindowLevel`/`SLSFlushWindow` and `CARenderServerPresentIOSurface` over cross-process `IOSurfaceCreateMachPort` + `IOSurfaceLookupFromMachPort` into `SkyLightServer`/`CARenderServerCore` BGRA SrcOver compositor onto runtime-discovered `/dev/fb`; cold `BULKTEST` `HB-phase4-skylight` r4 PASS `HB-PHASE4-SKYLIGHT-PASS fail=0` on QEMU `ramfb` 800x600@32bpp verifying 2 separate client processes, alpha-blended overlap `(127,0,128)`, z-order swap, order-out hide, and clean disconnect; promoted `SkyLight` `fc537c80`, `QuartzCore` `46c195bf`, `SkyLightServer` `100b365e`, `com.apple.WindowServer.plist` `ab5bafb7`, `HB-phase4-skylight-probe` `4e780f82`)
## 2026-12-16 - F158 gate PASS: CoreText shaping 8 (647 host-pinned checks: line-break edges, run attributes, font descriptor matching, metrics/optical bounds, truncation, tab stops; warm PASS x2 F158-GATE PASS; fixes CTTypesetter/CTLine/CTFont/CTFontManager; CoreText 88cffbbb promoted)
## 2026-12-16 - C251 gate PASS: libsystem_kernel breadth 22 (2287 host-pinned cases = C246 set + 6 groups msg/port/vfs/sig/spawn/thr; warm PASS n=2287 diffs=60 all known_outoflane (mach_port_rename kernel handover); probe-only, no library change)
## 2026-12-16 - C249 gate PASS: libsystem_c breadth 18 (3360 host-pinned cases = C239 3261 + 99 new in 9 families: stdio13, string6, wchar7, locale13, glob12, time6, scanf7, ndbm2, regex13; warm PASS n=3356 diffs=0 skipped=4; probe-only, no library change)
## 2026-12-16 - C247 gate PASS: libresolv breadth 13 (273 host-pinned lines: resolver-config parsing, RES_* option bits, dn_comp 14-bit pointer boundary, search domains, res_nopt OPT framing/DO flag, no retry on SERVFAIL/NXDOMAIN; fixes res_nopt UDP payload clamp to 0xffff (res_mkquery.c:259); warm PASS; probe 2267376c, golden 31f611d3, libresolv 8bb8bc54 promoted)
## 2026-12-16 - C250 gate PASS: libsystem_info breadth 12 (199 host-pinned lines: getaddrinfo, getnameinfo, dn_expand, hstrerror, mDNS .invalid, gethostby*; warm PASS x2; probe-only, no library change)
## 2026-12-16 - C244 gate PASS: libxpc breadth 29 (365/367 host-diff lines pass, 3 known launchd lookup-code; warm PASS x2; fixes dict set trap, xpc_date absolute epoch, array pointer append; libxpc e0307c1f promoted)
## 2026-12-16 - F159 gate PASS: Foundation breadth 30 (8 groups NSString/NSLocale/NSPredicate/KVC/NSSet/NSNumber/NSCalendar/NSDecimalNumber; warm F159-GATE PASS + F155/F150 regression PASS; Foundation 3d4aeb1f promoted)
## 2026-12-16 - HB-kern3 PASS: Phase 1 final hard-blocker closure (`launchd` `bootstrap_check_in` + XNU VFS/Net parity + `sysroot-arm64-good` refresh; removes legacy `machservice_new` dynamic creation in `job_mig_check_in2` in `BSD/sbin/launchd/core.c` and `BSD/old-launchd/src/core.c` so unregistered/hijack check-ins return `BOOTSTRAP_NOT_PRIVILEGED`/`BOOTSTRAP_UNKNOWN_SERVICE` and duplicate check-ins return `BOOTSTRAP_SERVICE_ACTIVE` while preserving LaunchDaemon/XPC check-in and lookup; fixes `RTM_CHANGE`/`RTM_LOCK` `ESRCH` for non-host fallback matches in `Kernel/xnu/bsd/net/rtsock.c`, installs `127.0.0.0/8` `RTF_UP|RTF_CLONING|RTF_STATIC` loopback subnet route in `Kernel/xnu/bsd/netinet/in.c`, adds `IFDATA_LINKHEURISTICS` tag 6 / 144-byte `struct if_linkheuristics` in `Kernel/xnu/bsd/net/if_mib.{h,c}`, documents HFS+-vs-APFS boundary for `utimensat` 1s resolution and `exchangedata(2)`; host differential probe + cold `BULKTEST` `HB-kern3` r1 PASS 10/10 `HB-kern3-probe: 0 failures` `wall=280s`; promoted & refreshed `sysroot-arm64-good` with kernel `f6f865ce`, kernelcache `6a3ce6a7`, `sbin/launchd` `0a03177a`, `HB-kern3-probe` `6bc5bac7`)
## 2026-12-16 - C248 gate PASS: libsystem_malloc breadth 25 (3297 pinned keys x2 envs + 28 guard, 344 new; warm PASS x3; probe-only, no library change; observed magazine_tiny phantom mag_num_objects after split headers, magazine_tiny.c:1347)
## 2026-12-16 - C246 gate PASS: libsystem_kernel breadth 21 (+62 host cases in 6 families ps/mm/ipc/aio/ptrace/proc; warm C246-CHECK PASS n=2227 diffs all known_outoflane; probe-only, no libsystem_kernel change host-pinned)
## 2026-12-16 - HB-security-final gate PASS: host keychain isolation + Security parity closure (sec_test_isolate.h across all 57 B*-* probes with fork-safe SecKeychainSetUserInteractionAllowed(false) + isolated $TMPDIR keychains + cleanup, B16/B24 CLI removal; Security.h constants, SecEdenKeychain.c store_add item_new_with_path & locked legacy_find -25308, SecEdenCMS.c certs-only content encode; HB-security-final-probe.sh 1.351s x2 identical 0 prompts 0 diffs; warm BULKTEST3 r1 PASS wall=7s HB-SECURITY-FINAL PASS; promoted Security 7098bf18)
## 2026-12-16 - D12 gate PASS: Denim xcrun/xcode-select hardening 2 (xcrun 58/58 + xcode_select 31/31 proved strict, fmt clean; D12-probe 38/38 twice identical; warm BULKTEST PASS x3 D12-GATE-OK; promoted xcrun d1b31d7d, xcode-select 23eb86a2, D12-probe 4393ac38)
## 2026-12-16 - C239 gate PASS: libsystem_c breadth 17 (3261 host cases, +95 in 8 families: ndbm/stdio12/string5/wchar6/locale12/glob11/time5/scanf6; warm C239-CHECK PASS n=3257 diffs=0 skipped=4; probe-only, no libsystem_c change host-pinned)
## 2026-12-16 - B112 gate PASS: networking CLI 16 (netstat -L/-aL listen queues, -i -b/-w byte counters via IFMIB if_data64; warm PASS x3; promoted netstat 7e459768, probe fd0dd03e, golden 42dc31b6)
## 2026-12-16 - C245 gate PASS: libsystem_malloc breadth 24 (2953/2953 base+scribble, warm PASS x2; c29_align_valid size%align fix)
## 2026-12-16 - D10 gate PASS: iso9660 + kcgen ported to strict Denim (461/461 + 1687/1687 proved, fmt clean, D10-probe 11/11 twice; 10 .pk removed, mkimage.sh denim backends)
## 2026-12-16 - C243 gate PASS: libsystem_kernel breadth 20 (probe-only; 2165 checks, warm BULKTEST PASS 17:04, no wrapper bug found)
## 2026-12-16 - D9 gate PASS: disk+hfs ported to strict Denim (522/522 + 674/674 proved, fmt clean, D9-probe PASS x2; 9 .pk removed)
## 2026-12-16 - F157 gate PASS: Foundation breadth 29 (KVC @count, de_DE measure, decomposableCharacterSet.bitmap; warm BULKTEST PASS 15:44; promoted Foundation 0b24d008)
## 2026-12-16 - C242 gate PASS: libsystem_malloc breadth 23 (printf %s format fix, signal-encoded capture hashing; warm BULKTEST PASS x3 14:17)
## 2026-12-16 - C240 gate PASS: libxpc breadth 28 (xpc_array/dictionary fixes + harness trap-line strip; warm BULKTEST PASS 13:42; promoted libxpc ce86d95e)
## 2026-12-16 - B110 gate PASS: Security breadth 47 (SecAccess/SecACL/SecTrust/CMS host-pinned fixes; warm BULKTEST PASS x3 13:49; promoted Security 1bfbc469)
## 2026-12-16 - HB-denim-tools PASS: 6 standalone pure-Denim macOS binary/format systems tools in strict mode (unproved=error, 1100/1100 proved, 0 runtime, denim fmt --check clean; no ObjC/C FFI/networking/shell wrappers): tools/clt/macho-tools/{lipo,install_name_tool,codesign} (Mach-O/fat parsing & rewriting + ad-hoc arm64 LC_CODE_SIGNATURE SuperBlob/SHA-256 page hashes, FREEDOM policy), tools/denim/plutil (bplist00/xml1/json -lint/-convert/-p/-extract/-replace), tools/denim/{lsbom,xar} (BOMStore B-tree reader + XAR header/TOC + pure-Denim RFC 1950/1951/1952 inflate -tf/-xf); host differential probe tools/tests/HB-denim-tools-probe.sh PASS=35/35 x2 (425ms/419ms) + BULKTEST3 warm r1 PASS 1/1 wall=9s (HB-DENIM-TOOLS-GATE PASS); promoted lipo c48be670, install_name_tool ad8861b6, codesign 17ab370d, plutil ee62bc52, lsbom 16fd79f9, xar b42aff74
## 2026-12-16 - HB-kern2 PASS: Phase 1 XNU arm64 + libsystem_kernel parity batch (adds TASK_VM_INFO rev6+rev7 count 93 in task_info.h/task.c/mach_types.defs, HOST_VM_INFO64 rev2 swapped_count count 40 in vm_statistics.h/host_info.h/host.c, ENOTSOCK mapping for PROC_PIDFDSOCKETINFO in proc_info.c, enables pcblist64 sysctls on arm64 in socketvar.h/uipc_socket2.c/in_pcb.h/in_pcb.c/unpcb.h/uipc_usrreq.c/tcp_var.h/tcp_subr.c/udp_usrreq.c/raw_ip.c, wraps vm_copy -> mach_vm_copy in vm_map.defs/mach_vm.c, fixes waitq_unlink_cb returning WQ_ITERATE_INVALID after Scenario 1 link invalidation in waitq.c; host 8/8 + BULKTEST3 cold HB-kern2 r1 PASS 1/1 wall=144s; promoted kernel b427f0d8, kernelcache 47dc40b5, libsystem_kernel.dylib a54145f5, HB-kern2-probe 37b898b2)
## 2026-12-16 - B109 gate PASS: networking CLI 15, netstat -s per-protocol statistics (full tcp/udp/ip/icmp/igmp/ip6/icmp6 sections matching the host; probe B109-netstat-probe.sh with golden, warm PASS 13:11; promoted netstat 17c9bbd1, probe 6ac50dab, golden 7cf667e2)
## 2026-12-16 - C238 gate PASS: libsystem_malloc breadth 22 (9 new host-pinned groups: posix_memalign/aligned_alloc/zone_memalign edges, pthread thread-options, fork zone-state isolation, purgeable vtab, mstats relations, 8 malloc_printf formats; probe 2356/2356 base+MallocScribble; warm PASS x1 after probe fix; probe-only, library dcf0328e unchanged)
## 2026-12-16 - HB-kern1 PASS: Phase 1 XNU kernel parity batch + tzdata + D8 audit (fixes lio_listio SIGEV_NONE retval in kern_aio.c, arm64 MAP_32BIT ENOMEM and MADV_ZERO in kern_mman.c/mman.h, MACH_NOTIFY_NO_SENDERS NULL KERN_INVALID_ARGUMENT in mach_port.c, PT_ATTACH CONFIG_EMBEDDED gate in mach_process.c, arm64 SA_ONSTACK uu_sigstk/UT_ALTSTACK + frame/redzone alignment in unix_signal.c; wires host IANA tzdata into sysroot-arm64; audits D8 Denim xcrun/xcode-select clean; host 7/7 + BULKTEST3 cold HB-kern1 r1 PASS 1/1 wall=187s; promoted kernel 7a6fbdf7, kernelcache e2c407c9, HB-kern1-probe 2f0c1cd3)
## 2026-12-16 - D5 gate PASS: symaudit ported to strict Denim (196/196 proved, unproved=error; denim fmt --check clean; D5-probe twice identical; .pk and proto test removed; denim-tools.md rolling doc)
## 2026-12-16 - D6 gate PASS: pe + elf + stamp ported to strict Denim (1380/1260/1106 lines, real PE32+/ELF64 parsers and stamp sha256 walker, no shell wrappers; strict proved 260/260, 299/299, 173/173; D6-probe 8/8 twice identical + proto Python suites OK)
## 2026-12-16 - F153 gate PASS: ImageIO breadth 21 (JPEG segment order/DQT/DRI/SOS/restart, PNG chunk layout + masked iCCP, GIF/APNG loop, TIFF IFD/CMYK; fixes in ImageIO GIF multi-frame, APP13 IRB, CMYK JPEG, compact Adobe profile; Onyx2D quant/sampling + TIFF CMYK photometric; warm F153-GATE PASS 130; promoted ImageIO 09d74fd2 Onyx2D bbc2855c)
## 2026-12-16 - D7 gate PASS: fat + bootstub ported to strict Denim (175 fns, real FAT16/GPT + El Torito, no shell wrappers; package.lock via denim 0.2.4; mkimage.sh EDEN_FAT/EDEN_BOOTSTUB=denim branches; D7-probe 15/15 twice identical vs Python references)
## 2026-12-16 - HB-security PASS: /usr/bin/security verify-cert + .keychain-db (adds verify-cert PEM/DER validation and .keychain-db mapping to BSD/usr.bin/security/security.c for Homebrew ca-certificates post-install; B82-security-probe host + arm64 14/14 PASS; BULKTEST3 warm HB-security r1 PASS wall=6s; promoted usr/bin/security c689352f)
## 2026-12-16 - F156 gate PASS: CoreText shaping 7 (598 checks, up from 485: truncation of mark sequences, ligature-run slicing, mixed-font Arabic/Hebrew segments, GSUB/GPOS extension lookups, nested records; CTRunGetAdvances subrange last entry spans to next non-attached glyph origin or run end; promoted CoreText 420b3a72; warm F156-GATE PASS x3)
## 2026-12-16 - D8 gate PASS: genuine Denim xcrun/xcode-select (xcrun search order toolchain/sdk/platform/devdir/PATH with is_file_exec, toolchain+sdk resolution, TMPDIR cache -n/-k/-v, SDKROOT propagation; xcode-select real --install from URL/file with zip/tar, versioned CLT dirs, --list/--switch-version, never replaces a real CLT dir; strict Denim 54/54 + 24/24 proved, denim fmt --check clean; host probe 49/49 x2, warm D8-GATE-OK)

## 2026-12-16 - B108 gate PASS: Security breadth 46 (7 new groups: cert identity/summary/SAN/CA key, trust setters and pinning, policy OID/options/revocation, EC key attribute+algorithm matrix, ECDH std/cofactor, transform digests/base32/errors, SecItem parameter errors; 82-line host golden x2, eden-host 0 diffs; warm B108-CHECK PASS 1/1; fix SecPolicySetOptionsValue NULL removes the key; Security dfdba277 promoted)

## 2026-12-16 - B107 gate PASS: networking CLI 14 (ifconfig -C cloneable interface names, -L IPv6 address lifetimes, -X regex interface filter; -C wins over -l and family args, -X filters both -l names and detail listing; host golden x2 27/27, warm B107-GATE PASS 27/27 x2 testers; B105/B85 host regression PASS)

## 2026-12-16 - F155 gate PASS: Foundation breadth 28 (json3-tld/serialization, pred3 functions/expressions, kvc3 search order and proxies, decimal3 behavior/locale, cal3 ISO week, locale3 components, number3 factory promotion; fixes NSKeyValueCoding setArgument &ioValue/&outError, Foundation promoted d565639a; warm F155-gate 1/1, F152/F150 regression diff=0)

## 2026-12-16 - C237 gate PASS: libxpc breadth 27 (307 golden lines, 15 new groups / 269 cases: serializer wire types INT64_MIN/UINT64_MAX, 511-deep arrays, duplicate keys, NaN/inf/-0.0, xpc_data NUL hash, deep equal/hash/copy, dict NULL removes, shmem copy/hash/write, string numerics, error hash matrix, session missing service, count getters on wrong types; host diff 297/297; warm C237-DIFF pass=297 known=1; libxpc xpc_array_set_value traps past end like Apple)

## 2026-12-16 - C236 gate PASS: libsystem_c breadth 16 (3166 golden lines, 206 new in 20 families: stdio11 scanf5 wchar5 locale11 iconv11 regex12 glob10 fts9 sort10 search6 str5 wcs6 vis5 conf4 spawn5 time4 math4 asl11 pwdgrp8 env5; host --check PASS n=3166 diffs=0; warm PASS probes 1/1; probe-only, no library change)

## 2026-12-16 - C233 gate PASS: libsystem_kernel breadth 19 (2079 golden lines, 65 new in 12 groups: clock approx/continuous, port seqno/srights/dnrequest, VM region ext/top+minherit+behavior+vm_copy+read edges, mm SEEK/msync/madvise/mlock, semaphore_signal_thread, thread policy/double-suspend/task_threads, host processor info/load/assignment, proc info flavors/lists/dtablesize/prio, sys loadavg/osrelease/ncpu/arm64/cacheline/kinfo, file at-family + getfh split, kqueue vnode/receipt/kevent64, unix dgram source; host --check PASS n=2079; warm PASS probes 1/1; probe-only, no library change)

## 2026-12-16 - C235 gate PASS: libresolv breadth 12 (237 golden lines, 51 new: dn_comp/expand/skipname, res_hnok/ownok, ns_initparse/skiprr/parserr, TTL/date, res_setservers/getservers, EDNS OPT rdata, UDP retry matrix, res_hostalias, res_nquerydomain; host 237 notes=0; warm PASS probes 1/1; probe-only, no library change)

## 2026-12-16 - C234 gate PASS: libsystem_malloc breadth 21 (2197 pinned keys/env, 235 new in 7 groups: typed edges, zone registry/statistics, purgeable vtable/stats, alignment matrix, thread options, fork inheritance, msl reader obs; warm PASS 2/2 envs C226-PASS 2197/2197; probe-only, no library change)

## 2026-12-16 - B106 gate PASS: Security breadth 45 (8 new survey groups: certificate field getters/normalized sequences, multi-OID CopyValues, trust anchors/exceptions/options/key, policy name/options/compatibility OID, key encrypt/decrypt + ECDH + CreateWithData, HMAC/base32 transforms, transform group execution/find, legacy key pair/encrypt/raw sign; 141-line host golden x2, 0 eden-host diffs; warm PASS x2 testers B106-CHECK PASS; fixes EC SecKeyGetBlockSize coordinate length, SecKey CFEqual/CFHash, transform group output reuse + TransformName, SecTrustGetTrustResult no-evaluate)

## 2026-12-16 - C231 gate PASS: libxpc breadth 26 (254 cases/292 golden lines, 33 new groups: serializer depth/width, shmem, conn/session/endpoint edges, activity, event streams, error/dict, traps; host diff 282/282; warm C231-DIFF pass=282 known=1; lib fixes xpc_type equal/hash/copy NULL, shmem identity hash, xpc_connection NULL traps)

## 2026-12-16 - B105 gate PASS: networking CLI 13 (ifconfig link-level report detail: ether/lladdr, media/status/supported -m, index/eflags/xflags/hwassist/capabilities -v, link quality, state, timestamp, qosmarking, low power, mpklog, routermode4/6; host golden 41/41 x2 runs, B85 regression 34/34; warm PASS 3x x2 testers 41/41)

## 2026-12-16 - C230 gate PASS: libsystem_c breadth 15 (2982 cases, 269 new in 25 families: stdio/pf/scanf/mb/locale/iconv/regex/glob/fnmatch/strftime/pwdgrp/env/getopt/sort/search/fts/str/wcs/vis/conf/spawn/time/math/asl; warm C230-CHECK PASS n=2979 matched=2979 skipped=3 tzdata only; probe-only, no library change)

## 2026-12-16 - C232 gate PASS: libresolv breadth 11 (186 golden lines, 95 new: ns_name*, p_*/ns_sprintrr, res_* helpers, res_search/querydomain, gethostbyname*, res_send TCP TC/EDNS; warm C232-CHECK PASS 186 notes=4 documented xl; no library change)

## 2026-12-16 - C229 gate PASS: libsystem_malloc breadth 20 probe-only (12 new groups/1962 pinned keys x2 envs: type_ops, globals, legacy/wrapped/freezedry, purgeable vtable, align/pvalloc, printf %y/%q, registry/nesting, thread options; warm C226-PASS 1962/1962 base + MallocScribble; library unchanged dcf0328e)
## 2026-12-16 - B104 gate PASS: Security breadth 44 (118 new golden lines/10 groups: SecPolicy OID/properties, SecTrust policies/verify-time/result, SecCertificate OIDs, SecRandom, SecKey attrs/sign/verify matrix, keygen, digests, base64; warm B104-CHECK PASS x3; SecTrustGetTrustResult no longer evaluates, SecKeyCopyPublicKey retains; promoted Security c3b9a44b)
## 2026-12-16 - C228 gate PASS: libsystem_kernel breadth 18 probe-only (107 new cases/12 groups on C225 corpus: SysV IPC, mach_vm/port/semaphore edges, kqueue, mmap, thread, signal, sysctl, socketpair; warm PASS C228-CHECK n=2014 diffs=61 known=61; promoted C228-probe db882788)
## 2026-12-16 - F154 gate PASS: CoreText shaping 6 (485 checks: nested GPOS Context2/Chain2 + GSUB Context2, PairPos/SinglePos value formats, cursive RTL, MarkBase/MarkLig/MarkMark, ligature-with-marks, feature gating, Arabic joining, real Tahoma; warm F154-GATE PASS x3; promoted CoreText c64e7021)
## 2026-12-16 - C227 gate PASS: libresolv breadth 10 (91 new golden cases: res_mkquery framing, res_send/res_query vs scripted UDP server, dns_open/query/search, res_nsendsigned hmac-md5, ns_sign NULL matrix, p_* sweeps, gethostbyaddr corners; warm PASS 10:09 C227-CHECK; hmac-md5 compiled-out + ns_sign NULL-deref fixes; promoted libresolv 4ae927c2)
# Changelog
## 2026-12-16 - C224 gate PASS: libresolv breadth 9 (165 new golden cases: fp_query/p_query, res_ndestroy _pad-free fix, tsig/dns_util/ns_* wire parsing, dretrans nscount re-probe; cold PASS C224-CHECK 165 notes=3; promoted libresolv 4de4726a)
## 2026-12-16 - C221 gate PASS: libxpc breadth 25 (26 new groups: peer/audit-token/session/serializer/shmem/trap matrix; warm PASS C221-DIFF pass=249 known=3; promoted libxpc 2ae10c6f)
## 2026-12-16 - B103 gate PASS: networking CLI 12 netstat socket tables (-v/-A pcblist_n, AF_UNIX pcblist64 + guest fallback, -q/-p/getopt host text; warm PASS 3/3 incl B95/B98 regressions; promoted netstat 4ef6b28f)
## 2026-12-16 - C223 gate PASS: libsystem_c breadth 14 probe-only (388 new cases/31 families on C216 corpus; warm PASS x2 C223-CHECK n=2710 diffs=0 skipped=3 tzdata; promoted libsystem_c cd71202c restored from C216 tree)
## 2026-12-16 - C226 gate PASS: libsystem_malloc breadth 19 (per-thread malloc options, purgeable_statistics_task slot + zone v12; warm PASS x2 C226-PASS 1772/1772; promoted libsystem_malloc dcf0328e)
## 2026-12-16 - B102 gate PASS: Security breadth 43 (SecPolicy OID matrix, trust getters, SecItem ReturnAttributes, SecKey SPKI/EC reject, transform/authz edges; warm PASS x4 B102-CHECK; promoted Security 1d0d490b)
## 2026-12-16 - C225 gate PASS: libsystem_kernel breadth 17 probe-only (99 new cases/11 groups on C222 corpus; warm PASS C225-CHECK n=1907 diffs=60 known=60; promoted C225-probe 4d4ed867)
## 2026-12-16 - C219 gate PASS: libsystem_malloc breadth 18 (aligned_alloc ENOMEM-before-EINVAL priority, create_zone/zone stats/good_size/reporter edges; warm PASS x2 C219-PASS 1503/1503 both envs; promoted libsystem_malloc 594cf55a)
## 2026-12-16 - C222 gate PASS: libsystem_kernel breadth 16 probe-only (139 new cases/11 groups on C218 corpus; warm PASS C222-CHECK n=1808 diffs=60 known=60 incl MADV_ZERO/portset-extract/map_rwx handovers; promoted C222-probe 464b1ac2)
## 2026-12-16 - F152 gate PASS: Foundation breadth 27 (KVC union sets/@sum NaN, JSON5 reading+sorted keys, predicate arithmetic/SUBQUERY/$variables, locale country names; warm PASS F152-GATE + F150 regression diffs=0; promoted Foundation 706d9c6f)
## 2026-12-16 - F149 gate PASS: CoreText shaping 5 (GPOS Cursive/Context/ChainContext, GSUB Multiple/Alternate/Context/Chain/ReverseChain, mark ink fallback ccc ranges, 0xFFFF never to CG advances; warm PASS F149-GATE checks=223; promoted CoreText b4b51f2b)
## 2026-12-16 - C220 gate PASS: libresolv breadth 8 (res_init env determinism, res_getservers/setservers edges, ns_name malformed, res_debug fp_* extremes; cold PASS C220-CHECK 141 notes=1 retrans host-formula pin; promoted libresolv 86657bb4)
## 2026-12-16 - C216 gate PASS: libsystem_c breadth 13 (346 new cases/28 families, vis VIS_SHELL fix, asl_client_open NULL stderrp guard in libsystem_asl; warm PASS C216-CHECK n=2323 matched diffs=0 skipped=2 tzdata)
## 2026-12-16 - B101 gate PASS: networking CLI 11 (traceroute/traceroute6 loopback parity: getopt suppression, number() overflow, -t/-z/-f/-M bounds, packetlen<=32768, -s/-g/-P names, -D/-E/-S/-a host text; warm PASS 4/4 x2 B101+B95 gates; promoted traceroute ddba44c7 traceroute6 56778f44)
## 2026-12-16 - F151 gate PASS: ImageIO breadth 20 (CGColorSpaceCopyICCData host profiles incl GenericCMYK, PNG sRGB/iCCP+cICP rules, JPEG APP2 rule, TIFF host layout+ICC tag 8773 multi-strip rule; warm PASS F151-GATE checks=123; promoted CoreGraphics 092788e6 Onyx2D fcfd7b59 ImageIO d7dd6770)
## 2026-12-16 - C218 gate PASS: libsystem_kernel breadth 15 probe-only (147 new cases/12 groups on C212 corpus; warm PASS C218-CHECK n=1669 diffs=58 known=58 incl aio lio_wait + ptrace handovers; promoted C218-probe 64dffd93)
## 2026-12-16 - C217 gate PASS: libxpc breadth 24 (session/conn peer-CS second-call traps, transaction unmatched-end trap, named-conn audit token -1s, xpc_hash error-as-dict; warm PASS x2 C217-DIFF pass=220 known=1; promoted libxpc 98096a16)
## 2026-12-16 - B100 gate PASS: Security breadth 42 (SecItemCopyMatching edges, trust/SSL setters, SecKey bad sizes, local MD2 per RFC1319 - libcommonCrypto lacks CC_MD2, EC encrypt-transform, ACL/CMS/PKCS12 edges; warm+cold PASS x4 B100-CHECK; promoted Security bb0a40d5)
## 2026-12-16 - C215 gate PASS: libresolv breadth 7 (RES_NSID p_option bit23, p_rcode sweep, search try-order, EDNS0 BADVERS, dn_comp pointer bytes, res_nmkquery bounds; cold PASS C215-CHECK 155 notes=1 H08 libsystem_info handover; promoted libresolv 840d7f46)
## 2026-12-16 - C214 gate PASS: libsystem_malloc breadth 17 (engaged-secure-allocator host value, register_stack_logger NULL fix, scalable default-zone stats no-crash; warm PASS x2 C214-PASS 866/866 both envs; promoted libsystem_malloc c405c747)
## 2026-12-16 - B99 gate PASS: networking CLI 10 (ping/ping6 loopback parity: -i 0.002s threshold, ping6 -t/-w/-W NodeInfo flags, gethostbyname2-style hop resolution, -B boundif, --apple-* hooks; warm PASS r3 x2 B99-PING-GATE + B91 regression; promoted ping/ping6 aab65384)
## 2026-12-16 - F150 gate PASS: Foundation breadth 26 (KVC operators via NSDecimalNumber, JSON duplicate-key/control-char/overflow/BOM handling, KVC exception owner format, calendar TZ fix, NSDecimalNumber true long division; warm PASS F150-GATE; promoted Foundation 0385c8d1)
## 2026-12-16 - C212 gate PASS: libsystem_kernel breadth 14 (159 new host-differential cases probe-only; warm PASS C212-CHECK n=1525 diffs=55 known_outoflane=55 incl mnotify NULL kr and killpg(-1) handovers; promoted C212-probe b8944938)
## 2026-12-16 - F139 gate PASS: ImageIO breadth 19 (TIFF 8/16-bit gray/RGB/alpha native decode, PNG 16-bit/gray normalize, BMP sRGB, eXIf A001, cananim host codes, GIF GCE transparency, TIFF encoder IFD entry count; warm PASS r13 F139-GATE checks=231; promoted ImageIO bda94ccc, Onyx2D ef3698ad)
## 2026-12-16 - C207 gate PASS: libxpc breadth 23 (serializer depth/wide/fd edges, peer-requirement + code-signing error object, session/activity/shmem groups; warm PASS C207-DIFF pass=192 known=3; promoted libxpc 2bb8adaf)
## 2026-12-16 - B97 gate PASS: Security breadth 41 (cert DER trailing-byte trim, kSecAttrAccessible unvalidated, AuthorizationCopyInfo -60001, CMS finalize error codes, transform input/external reps; warm+cold PASS B97-CHECK; promoted Security ee012e042)
## 2026-12-16 - C213 gate PASS: libsystem_c breadth 12 (280 new cases/23 families on C209 corpus; probe-only; warm PASS x2 C213-CHECK n=1977 matched diffs=0 skipped=2 tzdata; promoted C213-survey 93a392c4)
## 2026-12-16 - B98 gate PASS: networking CLI 9 (netstat -i -s per-interface stats + route add/delete/change/flush/monitor; warm PASS r2 x2 B98-NETSTAT/ROUTE-GATE; promoted netstat 854c1ba5, route 34447623)
## 2026-12-16 - C210 gate PASS: libresolv breadth 6 (p_option RES_NO_NIBBLE2, sprintrrf zero-rdata hexify, res_nsearch SERVFAIL-continues/REFUSED-stops search incl REFUSED h_errno pinned; cold PASS x3 C210-CHECK 185 notes=0; promoted libresolv 22a139ee)
## 2026-12-16 - C211 gate PASS: libsystem_malloc breadth 16 (zero-on-free <=8192 wins over scribble in cache/no-lock paths; warm PASS x2 C211-PASS 794/794 both envs; promoted libsystem_malloc d2312e34)
## 2026-12-16 - C209 gate PASS: libsystem_c breadth 11 (235 new cases/18 families on C203 corpus; probe-only, no lib change; warm PASS C209-CHECK n=1697 matched=1697 diffs=0 skipped=2 tzdata; promoted C209-survey 459e31ba)
## 2026-12-16 - C208 gate PASS: libsystem_kernel breadth 13 (cond/rwlock/sem timeouts, kevent64, mmap/socket/filetime/fcntl/clock/sysctl/mach-sem/spawn-env edges; probe-only; warm PASS C208-CHECK n=1366 diffs=53 known_outoflane=53 incl MAP_32BIT + utimensat-nsec kernel handovers; promoted C208-probe 72f55a8f)
## 2026-12-16 - C205 gate PASS: libsystem_malloc breadth 15 (50 case groups/698 pinned; fixed pressure-relief mag_num_objects sign, max_size_in_use, large claimed empty-entry skip, szone claimed_address any-zone, stack_logger NULL guard; warm PASS x2 C205-PASS 698/698; promoted libsystem_malloc bf9c0aa1)
## 2026-12-16 - C204 gate PASS: libresolv breadth 5 (ns_parse/ns_sprintrr/EDNS/qtype/res_nsearch edges; fixed ns_initparse zero-on-failure, p_type/p_class 65535 range, ns_sprintrrf rdlen0, ns_parse_ttl empty EINVAL, res_nsearch NO_RECOVERY skip; cold PASS C204-CHECK 253 notes=0; promoted libresolv 84affe2f)
## 2026-12-16 - C203 gate PASS: libsystem_c breadth 10 (1464 host-pinned cases; fixed libsystem_info getgrouplist unknown-user [base,-1]; warm PASS C203-CHECK n=1462 matched=1462 skipped=2 tzdata; promoted libsystem_info 0119b6af)
## 2026-12-16 - C206 gate PASS: libsystem_kernel breadth 12 (fsync/ftruncate/lseek/flock, O_EVTONLY/O_NOFOLLOW/O_APPEND, mach_vm, SA_SIGINFO/sigaltstack, proc_info, renamex_np/exchangedata, EVFILT_VNODE, dirent, mlockall, posix_spawn edges; probe-only, no source change; warm PASS C206-CHECK n=1216 diffs=50 known_outoflane=50 incl exchangedata kernel handover; promoted C206-probe 18f031a6)
## 2026-12-16 - C201 gate PASS: libxpc breadth 22 (array/dict mutation, endpoint/listener matrix, connection state machine, shmem/fd passing edges; probe-only, no source change; warm PASS C201-DIFF pass=136 known=1 launchd check-in handover)
## 2026-12-16 - C200 gate PASS: libsystem_malloc breadth 14 (zone_from_ptr/batch/memalign/valloc/realloc/pressure edges; fixed malloc_set_zone_name ownership, szone_batch_malloc count, malloc_set_thread_options TSD bits; warm PASS x2 C200-PASS 487/487; promoted malloc a8743c64)
## 2026-12-16 - C202 gate PASS: libsystem_kernel breadth 11 (pipe/mmap/kqueue/sigaltstack/wait4/rlimit/fcntl/SCM_RIGHTS/mach/spawn/sem/clock/proc_info edges; probe-only, no source change; warm PASS x2 diffs=known; promoted C202-probe f28dc49b)
## 2026-12-16 - C194 gate PASS: libresolv breadth 4 (name codec/mkquery/EDNS0/search/retry/res_init env edges; fixed res_init per-select timeout x(retry+1)*nscount bug; warm PASS x2 C194-CHECK notes=4 out-of-lane; promoted libresolv 92efcb68)
## 2026-12-16 - F148 gate PASS: Foundation breadth 25 (NSJSONSerialization parse-error parity, @unionOfObjects/@unionOfArrays/@distinctUnionOfArrays KVC operators; warm PASS 1/1 F148-GATE; promoted Foundation 37cf50c0)
## 2026-12-16 - B95 gate PASS: networking CLI 8 (netstat -rs/-g incl -g -s, new arp extended table, ndp, traceroute incl -I datalen/cksum fix, traceroute6; warm PASS all probes 2 testers; promoted netstat 402878b6 arp 9eadc890 ndp d85f19eb traceroute d4e6a415 traceroute6 6a653d1a)
## 2026-12-16 - C198 gate PASS: libsystem_c breadth 9 (1217 host-pinned cases; fixed dbm_firstkey/dbm_nextkey/dbm_fetch empty-db SIGSEGV via dbtretkey.size=0 on seq EOF in ndbm.c; host C198-CHECK PASS n=1217, warm PASS x2 n=1215 matched skipped=2 no-tzdata; promoted libsystem_c 624ee646)
## 2026-12-16 - C197 gate PASS: libsystem_kernel breadth 10 (C195 850-line golden + 17 groups/~149 cases: procctl, spawnx, openflags, sendfile2, copyfile2, statfs2, rand, sysctl2, machtrap, sem2, shm3, kq5, sig6, taskinfo3, poll3, sockopt2, proc2; host golden ac839963 x2 identical, warm C197-CHECK PASS n=1007 diffs=48 known_outoflane=48; fixed probe fd inheritance; probe-only, no libsystem_kernel source change; handovers: sendfile SIGSYS, TASK_VM_INFO/host_statistics64 short)
## 2026-12-16 - C199 gate PASS: libxpc breadth 21 (113 cases/136 lines = C193 89 + 24: peer creds/audit token, cancel with queued messages, endpoint two clients/compare/wire-connect, wire serializer richness, dict order-insensitive facts, xpc_copy fd/connection, equality matrix, reply after cancel, fd reply sharing/flags/many, dispatch ordering, transaction nested/interrupt/enable, activity CHECK_IN extras, anonymous listener accept/cancel; host golden x2 identical, warm C199-DIFF pass=136 guest byte-identical; fixed xpc_transaction_try_exit_clean depth==0 exit and interrupt_clean_exit no-op; promoted libxpc 5ac71139)
## 2026-12-16 - B96 gate PASS: Security breadth 40 (SEC40 slice: policy search lists, certificate extension matrix and values, transform edges, key attribute/algorithm edges, SecCode validity/flags/requirement/signing info, keychain surface, trust metadata; host golden x2 identical, warm B96-CHECK PASS 1/1; promoted Security 919d460a)
## 2026-12-16 - F146 gate PASS: CoreText shaping 4 (CTLine/CTRun breadth, baseline offset, GPOS 5 MarkLigPos; 536 host-pinned checks x2 identical, warm F146-GATE PASS checks=536; promoted CoreText b95c65b1)
## 2026-12-16 - F145 gate PASS: Foundation breadth 24 (KVC/KVO/invocation/predicate/description/formatter probe vs host golden x3 warm PASS; msgSendv class lookup via object_getClass, KVC mutation notifications, distinctUnionOfObjects, predicateWithBlock, %@ width/nil, NSDecimalNumber NaN+multiply, lossy ASCII encoding, host descriptions; promoted Foundation d16307bc)
## 2026-12-16 - C187 gate PASS: libsystem_malloc breadth 13 (C184 design + 7 cases: zone_realloc, realloc edges, calloc overflow, page-aligned, zone extras, stats fields, interior from_ptr; 178 host-pinned keys x2 identical, warm C187-PASS 178/178; fixed szone_good_size 16K overflow; promoted libsystem_malloc 9fb3a1ad)
## 2026-12-16 - C193 gate PASS: libxpc breadth 20 (89 cases/113 lines = C191 68 + 21: serializer edge types, connection state machine, rich-error text, dispatch_data objects, fd/credential edges; host golden x2 identical, warm C193-DIFF pass=112, guest byte-identical to host; probe-only, libxpc 060d3830 promoted)
## 2026-12-16 - C196 gate PASS: libsystem_c breadth 8 (1006 host-pinned cases = C192 849 + 157: stdio3, printf2, scanf3, regex4, collation, iconv3, fnmatch2, path, tz2, err2, setjmp2, sort2, xlocale; host golden a85f34f8 x2 identical, warm PASS n=1004 matched=1004 diffs=0 skipped=2 (no tzdata); fixed _ftello to stop flushing input streams (ungetc pushback) like Apple; promoted libsystem_c 0f9c9fd0)
## 2026-12-16 - C195 gate PASS: libsystem_kernel breadth 9 (C189 723-line golden + 10 groups: waitpid/waitid edges, signal SA_ONSTACK/NODEFER/RESETHAND/RESTART + sigwait, thread suspend/resume + exception ports, mach_vm allocate/overwrite/protect/copy/inherit, Mach port rights/port sets/dead names/SEND_ONCE, fcntl locks/flock, dup2/stat family/path corners, unix socket edges, kqueue timer/vnode/proc, clock services, shm_open/mmap inheritance; host golden 850 lines x2 identical bbd496b9, warm C195-CHECK PASS n=847 diffs=40 known_outoflane=40 (35 C185 + 4 C189 + SA_ONSTACK altstack delivery, handed to kernel lanes); probe-only, no promotion, libsystem_kernel 835a268a stays)
## 2026-12-16 - B94 gate PASS: Security breadth 39 (SEC39 slice: key import/attribute edges, policy search lists, transform codec edges, certificate values/extensions, SecCode/SecStaticCode signature reading and validity answering; host golden x2 identical, warm B94-CHECK PASS 1/1; promoted Security a8c092f5)
## 2026-12-16 - C192 gate PASS: libsystem_c breadth 7 (849-case fork survey: getopt/getsubopt, regexec backrefs, nl_langinfo breadth, strftime/strptime, setjmp/sigsetjmp signal masks, posix_spawn file actions/attributes, fts deep trees/cycles, tsearch edges, realpath edges, tty/termios, syslog masks, dbm, fmtmsg; host golden x2 identical C192-CHECK 849/849, warm C192-CHECK PASS n=848 diffs=0 skipped=1 no-tzdata; probe-only, no promotion, libsystem_c 5e1d210b stays)
## 2026-12-16 - C189 gate PASS: libsystem_kernel breadth 8 (609 golden lines + 9 groups: posix_spawn file actions, socketpair/SCM_RIGHTS, poll/select, kqueue filters, mach clocks, semaphores, task/thread info, shm/mmap; host golden 723 lines x2 identical, warm C189-CHECK PASS n=720 diffs=39 known_outoflane=39; probe-only, no promotion, libsystem_kernel stays)
## 2026-12-16 - C188 gate PASS: libresolv breadth 3 (168-case resolver survey: res_state options across multi-server send, RES_ROTATE/RES_BLAST, IPv6 and AF_UNSPEC nsaddr, TCP reuse/failure, EDNS0 payload edges, search sequencing, HOSTALIASES; host golden x2 identical after a guarded res_send ext check, warm C188-CHECK PASS 168 notes=2; promoted libresolv.9 239f487b)
## 2026-12-16 - C191 gate PASS: libxpc breadth 19 (68-case host survey: xpc_session cancel rich error text is "Session manually canceled", from-endpoint connection pid/euid/egid and audit token are zero while a listener carries process creds; host golden x2 identical, warm C191-DIFF pass=91; promoted libxpc 5b9bd38a)
## 2026-12-16 - F143 partial: CoreGraphics/Onyx2D offscreen breadth 14 (5 deterministic slices BULKTEST-verified: blend stage unclamped with final clamp, empty-path bbox CGRectNull, GenericGray identity + NULL conversion, exact arc bbox, image Low=High on magnification; composite gate still FAIL, 8 sections ranked in Docs/compat/F143.md; Onyx2D 579be311 + CoreGraphics 33e72e promoted)
## 2026-12-16 - C190 gate PASS: libsystem_c breadth 6 (670-case fork survey: locale data + newlocale/uselocale/duplocale, printf %a/%n/truncation corners, scanf corners, string/search family, glob flags, wordexp flags, iconv error paths and encodings, multibyte in C and en_US.UTF-8, stdio locking/errors; host golden x2 identical C190-CHECK 670/670, warm C190-CHECK PASS n=669 diffs=0 skipped=1 no-tzdata; probe-only, no promotion, libsystem_c 5e1d210b stays)
## 2026-12-16 - B91 gate PASS: networking CLI 7 (FreeBSD ping/ping6 imported with Apple CLI parity behind __APPLE__ guards: IPv4-only ping, IPv6-only ping6, Apple options/usage/error text/exit codes, PING6 header, unprivileged ICMP datagram sockets first; netstat -m/-mm/-mmm/-mmmm mbuf report from kern.ipc.mbstat/mb_stat/njclbytes + mleak message + tags when the kernel has mb_tag_stats, and -w interval display for interfaces and -s -p proto; warm B91-PING-GATE PASS and B91-NETSTAT-GATE PASS; promoted ping/ping6 e772545a, netstat a8dffb6f)
## 2026-12-16 - F141 gate PASS: CoreText shaping 3 (GPOS types 1/2 full ValueRecords, 4, 6, 9 in lookup order; mark attachment host model: base absorbs mark advance, mark advance 0, anchor-delta origin, below-base ink fallback; GSUB ccmp always applies, ContextSubst fmt 3, ChainContextSubst fmt 2; CTLine GPOS offsets, private CTRunStatus bit 16, kern attribute turns off GPOS kern, host-measured caret model; 76-font survey shows host uses only GPOS types 1/2/4/6/9; host golden 456 checks x2 identical, warm F141-GATE PASS checks=456; promoted CoreText 69ec2775)
## 2026-12-16 - B93 gate PASS: Security breadth 38 (errSec message table complete from the SDK enum, EC public-key attrs, cert normalized content, policy creators incl MacAppStoreReceipt, requirement parse/string/data round-trips, HMAC/AES transforms, ASN.1 template codec, OID strings, extension matrix, access-control DER flag order; host golden 716 lines x2 identical, warm B93-CHECK PASS; promoted Security f10fccd0)
## 2026-12-16 - F144 gate PASS: Foundation breadth 23 (re-survey 73/92 match; enumerateAttributesInRange/enumerateAttribute with forward+reverse order, run clipping, longest-range merge by dictionary or named attribute value incl nil, noLongest option, stop flag, empty/zero-length/at-end ranges; host golden x2 identical, warm F144-ATTRS PASS; promoted Foundation 0397b765)
## 2026-12-16 - C186 gate PASS: libxpc breadth 18 (41-case host survey: type names incl endpoint, NULL-object getters, wrong-type accessor returns, UTF-8 string length and format expansion, dispatch_data-backed data, NULL array entry, duplicate dict keys keep last, primitive copy identity vs empty-container copies, cross-type equality, empty array/dict hash collision, error description stability, listener activate, fd create/dup; 16 host-trap degenerate calls documented FREEDOM; host golden x2 identical, warm C186-DIFF pass=64; probe-only, no libxpc source change, libxpc 8004eb60 stays)
## 2026-12-16 - C183 gate PASS: libsystem_c breadth 5 (428-case fork survey: regex/regcomp flags, ctype/locale tables, wcwidth, qsort_r/tsearch/hsearch/lsearch, fts/nftw, fnmatch FNM_*, float printf rounding, scanf %m, mkstemp modes, ttyname_r/ptsname/openpty, sysconf/pathconf/confstr, wordexp incl WRDE_NOCMD, plus C177 families; host golden 428/428, warm C183-CHECK PASS x3 01:42-01:43; 2 diffs were probe artifacts not libsystem_c; probe-only, no promotion; env gap noted: no tzdata in the arm64 image)
## 2026-12-16 - C185 gate PASS: libsystem_kernel breadth 7 (609-line host golden x2 identical: Mach trailer seqno/audit, send/receive timeouts, OOL descriptors, dead names; port right semantics kobject/construct/destruct/notifications/space_info/guard/mscount/send-once/allocate_qos/rename/extract; task and thread info flavors; vm memory entry names, remap/overwrite/msync/page_query/behavior/inherit/protect; host clock services; named semaphore and kqueue corners; warm C185-CHECK PASS n=606 diffs=35 all documented out-of-lane kernel/VFS; probe-only, no promotion)
## 2026-12-16 - C181 gate PASS: libresolv query path (res_nmkquery framing, res_nopt EDNS0, res_nquery/res_nsend against a local pinned UDP+TCP server incl TC truncation and TCP retry, res_nsearch/res_nquerydomain, getaddrinfo/gethostbyname against an /etc/hosts fixture; res_send errno choice inverted and res_nquery_soa_min h_errno reset fixed behind __RAVYNOS__; host golden 112 lines x2 identical, warm C181-CHECK PASS 112 notes=2 documented libsystem_info h_aliases; promoted libresolv d4e52888)
## 2026-12-16 - C184 gate PASS: libsystem_malloc breadth 12 (errno parity on failed aligned allocation: memalign leaks ENOMEM when it fails like the host, aligned_alloc checks MALLOC_ABSOLUTE_MAX_SIZE before the C11 size-multiple check; host golden x2 identical, warm C184-PASS 119/119; promoted libsystem_malloc 9878609d)
## 2026-12-16 - F142 gate PASS: Foundation breadth 22 (percent-decoding, longLongValue/doubleValue, rangeOfCharacterFromSet, URL lastPathComponent/pathExtension, pathExtension rules, scanUpToString edges, capitalizedString word rules, immutable dict duplicate key keeps first, NSCalendar firstWeekday/minDays/weekday base, NSThread name ""; host goldens x2 identical, warm F142-pct + F142-misc PASS; promoted Foundation 29f70b49)
## 2026-12-16 - C182 gate PASS: libxpc breadth 17 (accessor type-leniency and range clip, xpc_copy primitive singletons vs deep container copies, error identity, reply-path create_reply once, peer-cancel INTERRUPTED then INVALID, one-arg xpc_dictionary_get_connection SPI, BOOL hash uses host singletons, invalid-port mach_lookup rejected; host golden x2 identical, warm C182-DIFF pass=32; promoted libxpc)
## 2026-12-16 - C178 gate PASS: libsystem_kernel breadth 6 (Mach message descriptors incl OOL ports MOVE vs COPY and trailer overwrite, task/thread info flavors, vm_region/recurse/map, semaphore/kqueue, POSIX shm, spawn file actions; 527-line host golden x2 byte-identical, warm C178-CHECK PASS n=527 diffs=29 all documented out-of-lane kernel/VFS; probe-only, no promotion)
## 2026-12-16 - B92 gate PASS: Security breadth 37 (certificate accessors sha256/pubkey-sha1/spki-sha256/akid/skid/precert/seq-raw/dates-cf/algid/issuer/cert-type/cl-handle plus oid/errors/asn1/keygen/keydata/policy2/trust dates/access/keychain/transform; SecKeyGetBlockSize reports the max DER ECDSA signature length for generated EC keys, access-control DER emits pbioh for BiometryCurrentSet and serializes constraint keys in host order; host golden x2 identical, warm B92-CHECK PASS; promoted Security 11aff176)
## 2026-12-16 - C179 gate PASS: libsystem_malloc breadth 11 (zone statistics after free/reuse, malloc_zone_from_ptr edges, realloc across classes, valloc/alignment, zone enumeration, good_size/malloc_size invariants, calloc zeroing; small_free_no_lock now decrements mag_num_objects and szone_statistics_task excludes the cached last-free block; host 154/160 before, C179-PASS 160/160 after, warm PASS; promoted libsystem_malloc eecbbbcb)
## 2026-12-16 - F135 gate PASS: CoreGraphics offscreen breadth 13 (CGContext stroke geometry: dash patterns and phase on open/closed subpaths, caps, joins with miter limits, CTM width scaling, degenerate subpaths; Onyx2D VGPath fixes for odd dash repeat, cap-vs-join decisions; 43 sections/473 golden lines, warm F135-GATE PASS x3; promoted Onyx2D d45bda20)
## 2026-12-16 - C177 gate PASS: libsystem_c breadth 4 (iconv, stateful mbstate, stdio buffering/locking, open_memstream/fmemopen, positional printf %n$, scanf scansets, strftime/strptime TZ, glob GLOB_* depth incl a trailing-slash S_ISDIR guard in glob2, wordexp, realpath, syslog masks, err/warn, dbm; one kernel gap handed off: trailing slash through a symlink to a non-dir; 179/179 host-golden, warm C177-CHECK PASS n=179; promoted libsystem_c 52bc55c3)
## 2026-12-16 - C180 gate PASS: libxpc breadth 16 (wire serializer round-trip of every value type, shmem and mach send rights over an in-process connection, event-handler edges; 5 forked cases, host golden x2 identical, warm C180-DIFF pass=8; probe-only, libxpc already at C174's gate)
## 2026-12-16 - F140 gate PASS: Foundation breadth 21 (NSRegularExpression replacementStringForResult:inString:offset:template: and escapedTemplateForString:; NSLock tryLock via pthread_mutex_trylock; 68-case host survey ranked gaps, warm F140-GATE PASS twice; promoted Foundation 44d1c9e5)
## 2026-12-16 - C176 gate PASS: libresolv DNS name codec and resolver config parity (dn_comp/dn_expand/dn_skipname, ns_name_* presentation/pack/unpack/compress/rollback, label validity, samename/subdomain, res_ninit _res fields under RES_OPTIONS/LOCALDOMAIN; res_init.c now treats the a6 option as a no-op and keeps trailing dots in LOCALDOMAIN defdname/search like the host; 865-line host golden x2, warm C176-CHECK PASS 865; promoted libresolv 3dd79dc7)
## 2026-12-16 - C174 gate PASS: libxpc breadth 15 (connection/endpoint lifecycle with an in-process peer: xpc_equal on connections compares object identity, cancel delivers terminal INVALID after INTERRUPTED, xpc_dictionary_get_connection on an endpoint received over the wire is the receiving connection, listener credentials carry this process's asid and audit token, per-connection deferred events so a suspended peer drains in order on resume, activate idempotent and exported; 8 forked cases, host golden x2 identical, warm C174-DIFF pass=13; promoted libxpc 8de1a3ce)
## 2026-12-16 - C172 gate PASS: libsystem_malloc breadth 10 (malloc_zone_batch_malloc above tiny: szone_batch_malloc was tiny-only so a client asking 8 blocks of 1 KB+ got 0; tiny keeps its batch path, other zones serve up to count blocks one at a time with szone_malloc, the best-attempt API contract; host golden x2, C172-probe --check 16/16 on the fixed dylib (11/16 before), warm C172-PASS 16/16; promoted libsystem_malloc e82f2871)
## 2026-12-15 - C175 gate PASS: libsystem_kernel breadth 5 (extended C170's 276-case fork probe with 8 groups: spawn file-action ordering and edge fds, spawn attr combos and NULL attr/actions, more proc_pidinfo flavors, fdinfo, signal mask/pending/sigsuspend/altstack, Mach port right refs/type/attributes/context/names/destroy, clock ids + itimer, mk_timer arm/cancel/destroy; host golden 413 lines x2, warm C175-CHECK PASS n=412 diffs=7 all documented out-of-lane (HFS/VFS/kernel posix_spawn, proc_info); probe-only, libsystem_kernel 835a268a already matches the host)
## 2026-12-15 - B90 gate PASS: Security breadth 36 (SecCertificateCopyValues property shape host-pinned: double dates, 2.5.29.24 keyed Expired/Valid from from notAfter/notBefore, IPADDRESSES from SAN IP, email OID entry on subject emailAddress, empty DN sections, algorithm parameters only when present as Unparsed Parameters data or Parameters none; SecBase64Decode2 ends at a padded quantum and stops on unknown chars only with 0x100; IPv6 SAN printed expanded uppercase; 1286-line fork-per-case host golden x2, warm B90-CHECK PASS 1/1; promoted Security f65245ff)
## 2026-12-15 - C171 gate PASS: libsystem_c breadth 3 (334-check fork survey over printf/scanf numeric+width edges, wordexp/glob flags, getopt, fts, tsearch/qsort/mergesort/qsort_r, regex error paths+extensions, sigset, strfmon, wide stdio, path/stream edges and the full xlocale _l API; host golden x2, warm C171-CHECK PASS 334; no remaining gap in these families, locale data staged into the arm64 image)
## 2026-12-15 - B89 gate PASS: netstat -s statistics and TCP/UDP socket listing (per-protocol -s from the public stats sysctls, -s -s non-zero only, -p selector, default/-l/-a/-A/-L listing from pcblist64 with the kernel's unpadded 260-byte xinpcb64 stride so every UDP entry is listed, explicit stderr for the unimplemented flags; 277-line host golden x2 byte-identical, warm B89-NETSTAT-GATE PASS; promoted netstat 17b14a49)
## 2026-12-15 - C173 gate PASS: libsystem_info XDR codec parity (129-check fork probe over scalars and LP64 widths, float/double bit patterns incl -0/inf/NaN payloads/denormals, string/opaque/bytes/netobj maxsize and truncation, array/vector/reference/pointer/union arms, stdio streams, rpc_msg call/reply and pmap helpers; host golden x2, warm C173-CHECK PASS 129; probe-only, libsystem_info 8f9b1882 already matches the host)
## 2026-12-15 - F137 gate PASS: CoreText shaping 2 (GSUB ligatures before GPOS per run, lookup types 1/4/6-format3/7, features by kCTLigatureAttributeName: rlig always, liga/clig/calt >= 1, dlig >= 2; GDEF classes and lookup flags in GSUB+GPOS so marks do not block kern pairs; CTLine clusters kept through shaping with advances redistributed and string-index APIs cluster-aware; F137-probe = F128 metrics + FA liga + Inter dlig + mark summaries, golden 165 lines x2 host runs, host-only check equals Apple CTLine; warm F137-GATE PASS; promoted CoreText 6e1a3a34)
## 2026-12-15 - F138 gate PASS: Foundation breadth 20 (NSPredicate CONTAINS parsed as NSContainsPredicateOperatorType instead of IN; CONTAINS evaluation for strings with [c]/[d], empty needle NO, canonical-equivalence fallback, arrays/sets/dictionaries, NSNull, NSInvalidArgumentException on bad left type; NSContainsPredicateOperatorType=99/NSBetweenPredicateOperatorType=100 per SDK NSComparisonPredicate.h; 70-case forked host survey ranks remaining gaps in Docs/compat/F138.md; warm F138-GATE PASS; promoted Foundation ee750a2f)
## 2026-12-15 - C170 gate PASS: libsystem_kernel breadth 4 (276-case survey incl. spawnattr file actions, fcntl extras, getattrlist, proc_pidinfo, aio, shm/sem names, mmap/madvise/mincore, __ulock, kqueue, renamex_np, iopolicy; c62 proc_set_csm/proc_setthread_csm now reject flags above bit 2 with EINVAL like the host; host golden 276 lines x2, warm n=276 diffs=4 all FS/VFS-level documented; promoted libsystem_kernel 3cda439c)
## 2026-12-15 - C164 gate PASS: libxpc breadth 12 (data/uuid/date edge arguments; xpc_data_create_with_dispatch_data now holds the mapped dispatch data like the host instead of copying bytes, xpc_internal.h _XPC_OWNS_DISPATCH; array storage as heap vector so one object can live in several arrays, xpc_hash sums value hashes, type-name/plist edge rules; 8 forked cases 28 host-pinned facts, warm C164-DIFF pass=28; promoted libxpc 016fa883)
## 2026-12-15 - F136 gate PASS: ImageIO breadth 18 (ICC-profile color spaces: embedded iCCP/APP2 profiles decode verbatim, ProfileName from the ICC desc text, invalid profile falls back to sRGB-named space with no ProfileName, destination re-encodes keep the profile for PNG/JPEG; 10 fixtures, host golden 150 lines x2, warm F136-GATE PASS checks=84; promoted ImageIO 952e9919, Onyx2D e56a6391)
## 2026-12-15 - B87 gate PASS: curl(1) CLI parity (curl 8.7.1 from vendored contrib/curl installed as macOS does, /usr/bin/curl -> /usr/lib/libcurl.4.dylib; --version/-h/--help all, file:// GET/PUT/-I/-o/-O, -s/-S/-f, --data variants, exits 2/3/7/28, http:// GET/HEAD/POST/404/DELETE against a local host-pinned server; 176-line host golden x2 exact-diff, warm B87-GATE PASS; promoted curl 88a28f2e, libcurl 8b18f6e4)
## 2026-12-15 - C169 gate PASS: libxpc breadth 14 (shared immortal null and bool-true identity, error objects hash as their description, 9 SDK-declared public APIs declared; 180-case fork probe, 164 host-pinned compared, warm C169-DIFF pass=164)
## 2026-12-15 - B88 gate PASS: Security breadth 35 (SecKeyCopyAttributes for certificate-backed public keys matches the host: no private _rsae/_rsam entries, kSecAttrIsPermanent and priv true, public capability defaults encrypt/verify/wrap with RSA decrypt; 9 embedded DER certs x 25 accessors + 12 global cases, 749-line fork-per-case host golden x2, warm B88-CHECK PASS 1/1; promoted Security d4c1a773)
## 2026-12-15 - C168 gate PASS: libsystem_c breadth 2 (newlocale for en_US.UTF-8 names setlocale serves uses the built-in UTF-8 rune locale in _modifylocale instead of failing EFTYPE; 372-case fork-per-case host survey over strerror/strsignal/strmode, string/stdio edges, fnmatch/glob, regex, strftime/strptime with POSIX TZ strings, setlocale/nl_langinfo/localeconv, xlocale, multibyte; warm C168-CHECK PASS 372/372; promoted libsystem_c c52dc4f0)
## 2026-12-15 - B86 gate PASS: net CLI host(1) (Apple BIND9 host 9.10.6 CLI clone on res_nsend: default A/AAAA/MX chain, -t types/classes, -a/-v/-W/-w/-R/-r/-N/-T/-4/-6/-i/-d/-V, usage/error texts; 21-case host golden x2, warm B86-HOST-GATE PASS 21/21; promoted usr/bin/host 422d1d2f)
## 2026-12-15 - C165 gate PASS: libsystem_kernel breadth 3 (kdebug_timestamp_from_continuous returns its argument like the host; mach_msg_priority encode/decode implemented from xnu osfmk/mach/message.h and host-pinned; 71-case fork-per-case survey, remaining diffs are HFS-level clonefile/getattrlistbulk, documented; warm C165 r4 PASS; promoted libsystem_kernel 1243fe18)
## 2026-12-15 - F134 gate PASS: Foundation breadth 19 (NSArray family: differenceFromArray/applyDifference Myers diff pinned to the host on 3000/3000 random cases, arrayByApplyingDifference, URL read/write errors; NSMutableArray comparator sorting; KVO context-aware removal and setters using class_getSuperclass(object_getClass(self)) fixing an arm64 va_arg crash; warm F134-GATE PASS; promoted Foundation 31ae2a30)
## 2026-12-15 - B84 gate PASS: Security breadth 34 (certificate name accessors exactly host-pinned: CommonName is the last CN with errSecInternal when none, SubjectSummary follows the desirability order None<Printable<O<OU<CN joining equal types newest-first with ", ", CN+description as "%@ (%@)", falls back to the first RFC822 then DNS name; RFC822Names are SAN then subject emails and EmailAddresses wraps them; DNSNames are SAN dNSNames else CNs accepted by SecFrameworkIsDNSName; 375-line fork-per-case host golden x2 with 9 embedded DER certs, warm B84-CHECK PASS 1/1; promoted Security 16da9713)
## 2026-12-15 - B85 gate PASS: ifconfig listing parity (ifconfig -a/-l/-u/-d and family filters inet/inet6/link/ether/lladdr, named reports, usage/error texts; 64-line host golden x2, 22 structural checks, warm B85-GATE PASS 34/34 from four testers; promoted usr/sbin/ifconfig adea3dce)
## 2026-12-15 - C167 gate PASS: libxpc breadth 13 (xpc_copy/xpc_equal/xpc_hash round-trip over all public types and nested containers; array membership was a TAILQ link that truncated shared elements on copy - now a heap vector; container hash is the sum of value hashes with keys ignored; 60-case host golden x2, warm C167-DIFF pass=60; promoted libxpc 19065872)
## 2026-12-15 - F128 gate PASS: CoreText shaping (GPOS pair kerning: extension lookup unwrap, PairPos format 1/2, ValueRecord by format bits, kCTKernAttributeName semantics incl. last-glyph tracking in optical bounds; 123-check host golden x2, warm F128-GATE PASS 123 from three testers; promoted CoreText 79d04dac)
## 2026-12-15 - B81 gate PASS: net CLI 3+4 (netstat -i/-I interface report in Apple if.c format, route(8) read-only get over PF_ROUTE RTM_GET with Apple's block format; explicit stderr for unwritten flags/commands; warm B81-GATE 6/6 + B81-ROUTE-GATE 7/7; promoted usr/sbin/netstat 0701cce4, sbin/route 61e4db0a)
## 2026-12-15 - F132 gate PASS: ImageIO breadth 17 (APNG sequence-number rule: fatal fcTL seq collapse, bad fdAT skips one frame, zlib failure blanks the rest; Exif ColorSpace 0xA001=1 iff sRGB-named, explicit input ignored; 86+22-check host golden x2, warm r4 PASS F132E 22/22 + F132A 86/86; promoted ImageIO 0a3e5ca8)
## 2026-12-15 - C166 gate PASS: libsystem_pthread breadth 3 (survey of the remaining pthread surface: 1012-line fork-per-case host golden, warm C166-SURVEY lines=1012 diffs=0; pthread_jit_write_protect_np stays a logged EDEN-UNIMPL no-op, no source change)
## 2026-12-15 - B82 gate PASS: security CLI (BSD/usr.bin/security: find-identity/find-certificate/verify-cert/create-keypair against the Keychain API; ca-certificates post-install exits 0; 0.5s host golden, warm B82-PROBE PASS; promoted /usr/bin/security 6e55a905)
## 2026-12-15 - B83 gate PASS: Security breadth 33 (SecInferLabelFromX509Name exactly host-pinned: last printable CN, else first OU/O/email, else any printable field; BER tags 12/19/20/21/22/26/27/28/30; exact OID length+bytes; 23-line host golden x2, warm B83-CHECK PASS 1/1; promoted Security 873249be)
## 2026-12-15 - C162 gate PASS: libxpc breadth 12 (plist parser edge parity: any bplist0X version prefix, duplicate dict key keeps the last value, leading UTF-16 BOMs stripped and U+FFFE rejected, depth caps 4096 XML/10000 binary, XML parses values until </plist> keeping the last and ignores trailing bytes, NULL type name "<unknown>"; 39-case host golden x2, warm 1/1 twice C162-DIFF pass=39; promoted libxpc 718b4118)
## 2026-12-15 - F133 gate PASS: CoreGraphics/Onyx2D offscreen breadth 12 (CGContext clipping parity: mask images sampled top-down bounded by the rect, clipBoundingBox includes mask phases, nested/union clips, save/restore/reset; 169-line host golden, warm F133-GATE PASS lines=169 exact=169 maxdelta=14 tol=16; promoted CoreGraphics 0a5b1892, Onyx2D 32c51051)
## 2026-12-15 - C163 gate PASS: libsystem_pthread breadth 2 (pthread_attr_setstacksize stores round_page(size) like the host, sizes below PTHREAD_STACK_MIN round to a page instead of SIGTRAPping the client; 843-check fork-per-case host golden x2, warm C163-SURVEY lines=843 diffs=0; promoted libsystem_pthread 58a3bbe6)
## 2026-12-15 - C160 gate PASS: libsystem_malloc breadth 9 (allocator first-use init leaked errno; _malloc_initialize_once saves/restores errno around os_once, posix_memalign never modifies errno like the host; 13-check host probe, C154 survey 47 -> 45 NE, cold boot C160-PASS 13/13; promoted libsystem_malloc cb9b0a82)
## 2026-12-15 - F131 gate PASS: Foundation breadth 18 (modern NSHashTable ObjC class, 17 selectors, backed by NSPointerFunctions with weak/copyIn personality and set algebra, legacy C API on the same storage; 39-line host golden x2, warm F131-GATE PASS 1/1; promoted Foundation 0c3af51e)
## 2026-12-15 - B80 gate PASS: Security breadth 32 (SecFrameworkIsDNSName/IsIPAddress/CopyIPAddressData exactly host-pinned: IPv4 four atoi fields <= 255, IPv6 2..41 chars with optional brackets and one :: expansion, DNS 255/63 limits with '_' accepted anywhere; 329-line host golden x2, warm B80-CHECK PASS 1/1; promoted Security 9a1c8a71)
## 2026-12-15 - C158 gate PASS: csr_check answers allowed (FREEDOM), arm64 kernel (CONFIG_CSR on; arm64 boot_args carry no CSR fields so csr_get_active_config answers CSR_VALID_FLAGS and csr_check 0 for valid masks, EPERM outside; no SIP/rootless enforcement added, x86_64 path unchanged; 17-check host golden + 13 variants, cold boot PASS x2 kernel 4cb1a2b2; promoted kernel/kernelcache)
## 2026-12-15 - C155 gate PASS: libsystem_c collation parity (LC_COLLATE DARWIN 1.0 loads all 10 Apple weights with per-pass substitute offsets, 24-wide collating strings; legacy 1.1A stays 2-weight; `C.` locale names accepted by all category loaders; 1400-check host golden + C149 re-probe, warm C155-CHECK PASS n=1400 matched=1400; promoted libsystem_c ce6acbc4)
## 2026-12-15 - C161 gate PASS: libsystem_pthread breadth 1 (pthread_getspecific out-of-range key returns NULL like the host, pthread_attr_setstacksize rejects sizes whose round_page overflows; 578-check fork-per-case host golden x2, warm C161-SURVEY lines=578 diffs=0; promoted libsystem_pthread 1bb9aef8)
## 2026-12-15 - B78 gate PASS: networking CLI parity 2 (netstat -r from NET_RT_DUMP2 with Apple column widths, flags legend, -n/-a/-f inet|inet6 and the unknown-family error; socket/-i/-l/stats print an explicit stderr not-implemented; host golden x2, warm B78-GATE PASS 3/3; promoted netstat 39fc9743)
## 2026-12-15 - B79 gate PASS: Security breadth 31 (cssmErrorString with exactly host-pinned CSSM code texts, errno range via strerror, unknown fallback; NULL how -> "error"; 417-line host golden x2, 3x warm B79-CHECK PASS; promoted Security 2bd1374b)
## 2026-12-15 - F127 gate PASS: CoreGraphics offscreen breadth 11 (transparency layers, global alpha as a real gstate property applied by spans to fills/strokes/images/layer composites, blend modes; 60-line host golden x2, warm F127-GATE PASS; promoted CoreGraphics 3078b6a6, Onyx2D fa52541c)
## 2026-12-15 - C159 gate PASS: libxpc breadth 11 (dictionary typed accessors/error paths: get_value no longer reads a string's bytes as dictionary pairs, get_count counts only dictionaries/errors; typed getters default on wrong/null/missing, xpc_data_get_bytes edges; 5-case host golden x2, warm 1/1 C159-DIFF 20; promoted libxpc d01d8e21)
## 2026-12-15 - F130 gate PASS: ImageIO breadth 16 (APNG frame facts: RGB IHDR frames report alpha=Last like the host, OVER blending truncates the exact double formula instead of rounding; 25-check host golden x2, warm 1/1 F130A-gate 25/25; promoted ImageIO 3b91a256)
## 2026-12-15 - F129 gate PASS: Foundation breadth 17 (NSFileAttributes getters + fileSize longLongValue, URL/error plist init/write, shared key sets; NSSharedKeySet dedupe and NSNotFound for absent keys; host golden x2, warm 11/11 incl 8 prior gates; promoted Foundation 6788533b, CoreFoundation 30aac905)
## 2026-12-15 - C157 gate PASS: libsystem_info membership conversions (mbr_sid_to_string / mbr_string_to_sid / mbr_uuid_to_string without DS_AVAILABLE guards, since they use no directory-service API; 41-check host golden x2, warm 3/3 C157-CHECK PASS 41; promoted libsystem_info 8f9b1882)
## 2026-12-15 - C154 gate PASS: libsystem_malloc breadth 8 (malloc_get_all_zones initializes the allocator before reading the zone list, so a fresh dlopened instance returns the registered zones like the host; 12-check host golden x2, warm 1/1 C154-PASS 12/12; promoted libsystem_malloc 50b26329)
## 2026-12-15 - C156 gate PASS: libxpc breadth 10 (clean/short/debug description walkers and inspect_* NULL returns; scalar/dict/null formatting, container capacity rules, short top-level array abbreviation; 4-case host golden x2, warm 1/1 C156-DIFF pass=44; promoted libxpc 05ec8a6e)
## 2026-12-15 - B77 gate PASS: Security breadth 30 (SecCodeSetDetachedSignature SPI: storage/finalizers, SuperBlob and native-arch validation, bundle executable resolution, host-pinned status codes; 28-line host golden x2, warm 1/1; promoted Security c44924f4)
## 2026-12-15 - C152 gate PASS: libsystem_kernel breadth 2 (Mach OOL ports: mig user stubs left the descriptor copy field uninitialized so mach_ports_register returned MACH_SEND_INVALID_TYPE; Makefile glue sets MACH_MSG_PHYSICAL_COPY after mig, kernel untouched; 5-check host golden x2, warm 1/1; promoted libsystem_kernel cf666e3f)
## 2026-12-15 - F126 gate PASS: ImageIO breadth 15 (partial PNG incremental decode 16-bit: placeholder image with true layout from the first IDAT header, real pixels only at complete payload, host-order swap, RGBA64->8-bit premultiply rounding; 371/371 checks on the arm64 warm guest, host golden x2; promoted Onyx2D c2b7b545, ImageIO e4444426)
## 2026-12-15 - C151 gate PASS: libsystem_info breadth 8 (110-check differential probe: in6addr constants, servent/protoent/netent edges, hostent via /etc/hosts only, getpw/getgr ERANGE and field parity, if_* relations; host PASS 110, warm 2/2 PASS 110; probe-only, library source unchanged)
## 2026-12-15 - C153 gate PASS: libxpc breadth 9 (array typed setters/getters and error paths: non-array accessors return defaults, wrong-type/null-element getters return defaults, append keeps order, apply stops on false; xpc_array.c type checks fixed a dictionary-counted-as-array bug; 7-case host golden x2, warm 1/1 C153-DIFF pass=23; promoted libxpc 5eaa6255)
## 2026-12-15 - B76 gate PASS: networking CLI ifconfig report slice (Apple-format read-only report of a named interface: flags, ifcap options, inet/inet6 with prefixlen %scope, nd6 options, metric, mtu, plus the missing-interface error path; byte-identical to the host golden, warm 1/1 B76-GATE 2/2; promoted ifconfig a4492e7f)
## 2026-12-15 - C149 gate PASS: libsystem_c breadth 14 (289 differential checks: string/memory edges, stdio buffering/errors, locale/multibyte/wcwidth, time conversions, regex, glob, fnmatch, wordexp; warm 3/3 sprobe 120, tprobe 82, gprobe 87; documented strcoll collation-weight limitation)
## 2026-12-15 - C147 gate PASS: libsystem_malloc breadth 7 (szone_memalign truncated 64-bit alignments via __builtin_ctz(unsigned) - now ctzll; vm.c guard-page math uses uintptr_t/mach_vm_size_t shifts; 128-check host golden x2, warm 2/2 C147 128/128 + C141 14/14; promoted libsystem_malloc)
## 2026-12-15 - C150 gate PASS: libxpc breadth 8 (type names, xpc_strerror=strerror, xpc_copy across all public types incl. shmem/pointer, XPC_ERROR_* globals, shmem create/map/equality; 42-check host golden x2, warm 1/1 x3 testers; promoted libxpc bc97bdb4)
## 2026-12-15 - B75 gate PASS: Security breadth 29 (AuthSession SessionGetInfo from the audit token incl. root/TTY bits and foreign-id status, MDS invalid-handle context; 13-line host golden x2, warm 3/3 B75/B73/B71 gates; promoted Security 71a9dfce)
## 2026-12-15 - C148 gate PASS: libsystem_info breadth 7 (gai_strerror, hstrerror/herror, ether_aton/ntoa/line, RFC 2292/3542 inet6 option+routing helpers; 145-line host golden x2, warm 1/1 C148-CHECK PASS; promoted libsystem_info 1ec9dd66)
## 2026-12-15 - F125 gate PASS: Foundation breadth 16 (collection enumeration/filtering: NSIndexSet 13 selectors, NSSet/NSOrderedSet/NSArray additions; 70-line host golden, warm 10/10 incl 8 prior gates; promoted Foundation 68707edc)
## 2026-12-15 - F122 gate PASS: CoreText breadth 1 (CTFont/CTLine/CTRun/CTTypesetter metrics; 51-check host golden x2, warm 1/1 F122-GATE PASS; promoted CoreText 73b0b14d)
## 2026-12-15 - F124 gate PASS: CoreGraphics ICC/ColorSync color spaces (9 host-imported symbols, 6 ICC profiles + edge inputs; 118-line host golden, warm 1/1 F124-GATE PASS; promoted CoreGraphics 5259b026)
## 2026-12-15 - B74 gate PASS: networking CLI survey + dscacheutil host slice (macOS-shaped dscacheutil -q host -a name/-h; netstat/route/arp/host ranked absent; 4-case host golden x2, warm 1/1 B74-GATE PASS 4/4; promoted dscacheutil 1d39ff95)
## 2026-12-15 - C144 gate PASS: libxpc breadth 7 (xpc_copy_description format across every value type; date renders like Apple's localtime "(approx)" instead of raw ns; array capacity next power of two min 8; 9-case host golden x2, warm 1/1; promoted libxpc a8735983)
## 2026-12-15 - C142 gate PASS: libsystem_c breadth 13 (compiler-inserted entry points: stack guard/fortify _chk family, ctype tables, abort/_Exit, sys_errlist, inet_*, mk*temp*; host golden x2, warm 2/2 after stripping the intentional EDEN-FATAL dump; no source change needed)
## 2026-12-15 - F123 gate PASS: ImageIO breadth 14 (incremental JPEG decode: truncated-JPEG dealloc guard and nil decoder -> nil image; 15-check gate + 1029-check survey with 511 diffs ranked; warm 2/2; promoted Onyx2D 9feb8e5f, ImageIO 29ba83b8)
## 2026-12-15 - C143 gate PASS: libsystem_info breadth 6 (identity functions getpwnam/getpwuid/getgrnam/getgrgid, getaddrinfo/getnameinfo edge matrix, in6addr constants, ifaddrs/nameindex relations; 115-line host golden; fixed htons/htonl/ntohs/ntohl SDK macro clash in util.subproj/hton.c; warm 2/2 incl C126; promoted libsystem_info 73744c2e)
## 2026-12-15 - B73 gate PASS: Security breadth 28 (sec log scopes, SecIsInternalRelease, TLS/DTLS protocol defaults, sec_protocol_options_are_equal NULL cases, sec_* object wrappers; 51-line host golden x2, warm 15/15 incl B71/B70/B68/B66/B65/B64/B62/B61/B60/B59/B58/B57/B56/B31; promoted Security bfb1a0da)
## 2026-12-15 - D4 gate PASS: Denim CLT integration (clt-install stages strict-Denim xcrun/xcode-select at /usr/bin, shell proxies only as fallback; 26-check host golden x2, cold guest 7/7 incl --find clang in the CLT and Mach-O marker; promoted xcrun eee5128c, xcode-select 6615386f)
## 2026-12-15 - C145 gate PASS: libdispatch breadth 14 (13-check differential probe: data regions, queue labels/finalizers, source handlers, timers, IO, groups, notify; 17-area survey no divergence, no source change; host golden x2, warm 1/1; C145-dispatch 1abce9c4, golden 920e0cda)
## 2026-12-15 - C140 gate PASS: libxpc breadth 6 (typed getter defaults: double getters return NaN for missing/non-double; xpc_equal value equality with no pointer shortcut, NaN != NaN, -0.0 == 0.0, fd/error by identity; 7-check host golden, warm 4/4 incl C136/C125/C40; promoted libxpc b92245e6)
## 2026-12-15 - F121 gate PASS: Foundation breadth 15 (NSFileManager URL/directory/attribute interop, NSURL file helpers, filesystem representation; host-pinned st_dev/statfs numbers and error codes 262/516/260; 2-run host golden, warm 9/9 incl F118/F113/F98/F98b/F94/F93/F73/F53; promoted Foundation 430f97e7)
## 2026-12-15 - C139 gate PASS: libdispatch breadth 13 (31-check differential probe: data sources, timers, semaphores, groups, targets, barriers, IO water marks, main-queue drain; no divergence, no source change; warm 8/8 incl C135/C129/C127/C119/C117; C139-dispatch 95faee8a, golden c8a2a230)
## 2026-12-15 - B72 gate PASS: scutil --dns parity (macOS resolver shape from dns_configuration_copy + dnsinfo printer, --get/--set preferences.plist, --show configd-unavailable; 8/8 guest checks r3/r5; promoted scutil 9394fc1f, probe 6474825e, golden 62ee482f)
## 2026-12-15 - F120 gate PASS: ImageIO breadth 13 (incremental source semantics: statusAtIndex short-header range, properties empty until decodable, APNG frame-closed gate + decode fallback, destination add-after-finalize no-op; 70-check host golden x2, warm 9/9 incl F117/F110/F104/F101/F96/F92/F84; promoted ImageIO 32e24677)
## 2026-12-15 - F119 gate PASS: CoreGraphics/Onyx2D offscreen breadth 9 (CGFont PostScript/full names, table tags, glyph bboxes, variation axes/create-with-variations/type42 subset/encoding; 7-font host golden x2, warm 4/4 incl F111/F86/F116; promoted CoreGraphics db901d54, Onyx2D 39db8625)
## 2026-12-15 - B71 gate PASS: Security breadth 27 (SecCodeSigner surface: 32 parameter keys, type/identity/flags/platform-runtime/exemption checks, AddSignature argument checks; 98-line host golden x2, warm 14/14 incl B70/B68/B66/B65/B64/B62/B61/B60/B59/B58/B57/B56/B31; promoted Security aa65f67d)
## 2026-12-15 - C141 gate PASS: libsystem_malloc breadth 6 (szone_realloc large-block resolution via region hash, skips small/medium in-place paths for valloc/memalign blocks; 14-check host golden x2, warm 8/8 incl C138/C134/C130/C114; promoted libsystem_malloc 28874b2f)
## 2026-12-15 - C137 gate PASS: libsystem_trace/os_log breadth 2 (OS_ACTIVITY_MODE matrix, mode mask/sticky, type enablement, DT suppression, signpost disable/NULL zeros; 150-check host golden x2, cold 3/3 incl C132/C98/C91; promoted libsystem_trace 732b4a7b)
## 2026-12-15 - C138 gate PASS: libsystem_malloc breadth 5 (zero-on-free for small/tiny size classes up to the host-pinned 8 KiB limit incl magazine cache paths, MALLOC_DO_SCRIBBLE exempt; 13-check host golden x2, warm 7/7 incl C134/C130/C114; promoted dylib 869a2fb0)
## 2026-12-15 - D2 gate PASS: xcrun CLI in strict Denim (63 proved checks, 0 runtime; host-identical behavior, 48-line host golden x2; package at tools/clt/xcrun; cold 2/2 incl D1; promoted xcrun 259b47d5)
## 2026-12-15 - B69 gate PASS: guest DNS bring-up (DHCP resolver 10.0.2.3 from lease, atomic /etc/resolv.conf + dnsinfo, mDNSResponder on the NIC, bounded getaddrinfo example.com 24 ms, gethostbyname 19 ms; r1/r2/r3 cold PASS; promoted ipconfigd e5df52f4)
## 2026-12-15 - F115 gate PASS: CoreFoundation breadth (plist-style CFCopyDescription for CFArray/CFDictionary/CFDate, XML inline-DTD error wording; 226-line host golden x2, warm 2/2 incl F94; promoted CF 67fa2566)
## 2026-12-15 - C136 gate PASS: libxpc breadth 5 (fd dup+CLOEXEC/pointer equality/copy-survives-original; Mach send +1 mint, get borrowed, recv right moved, container ownership, error copy as plain dict; 18-check host golden x2, warm 3/3 incl C125/C40; promoted libxpc 5a907e9b)
## 2026-12-15 - C135 gate PASS: libdispatch breadth 12 (mach channel recv trailer is the 68-byte max trailer: DISPATCH_MACH_RCV_TRAILER AV + dispatch_mach_trailer_t = mach_msg_max_trailer_t; 10 host-probed areas, warm 7/7 incl C127/C129/C119/C117; promoted libdispatch 296653fe)
## 2026-12-15 - B70 gate PASS: Security breadth 26 (69 kSecAsn1* structural templates as host-pinned data, symbol superset of B68; 393/393 host lines x2, warm 13/13 incl B68/B66/B65/B64/B62/B61/B60/B59/B58/B57/B56/B31; promoted Security 69b1a8ba)
## 2026-12-15 - F118 gate PASS: Foundation breadth 14 (NSString line enumeration, filesystem representation, percent encoding, path appending/completion, precomposed/decomposed mapping; NSFileManager path representation NFD; 56-check host golden x2, warm 8/8 incl F113/F98/F98b/F94/F93/F73/F53)
## 2026-12-15 - C134 gate PASS: libsystem_malloc breadth 4 (valloc allocates whole kernel pages for every size 0..8MB+1, page-aligned; szone_free_definite_size consults the small/medium region hash before free_large so ambiguous page-multiple blocks are not mis-dispatched; 36-check host golden x2, warm 6/6 incl C130/C114)
## 2026-12-15 - F117 gate PASS: ImageIO breadth 12 (GIF animation surface: per-index canvas compositing, disposal 2/3, AlphaLast vs NoneSkipLast, 1/100 s delays; Onyx2D GIF transparent-index fix; 25-check host golden x2, warm 7/7 incl F110/F104/F101/F96/F92/F84; promoted ImageIO 66d3cb25 + Onyx2D 90ec6241)
## 2026-12-15 - D1 gate PASS: xcode-select CLI in strict Denim (24 proved checks, 0 runtime checks: -p/-s/-r/-v/-h/--install, DEVELOPER_DIR precedence, /var/db/xcode_select_link, CLT default; host-identical usage/messages; cold gate PASS, promoted usr/bin/xcode-select 1ca20f70)
## 2026-12-15 - B68 gate PASS: Security breadth 25 (SecPolicyCreate + policy properties/value/OID accessors, 84 kSecPolicyCheck* keys; 215-check host golden x2, warm 12/12 incl B31/B56-B62/B64/B65/B66; promoted Security 8992adce)
## 2026-12-15 - C132 gate PASS: libsystem_trace/os_log behavior breadth (93-check probe: DT mode by env presence, category bracket, public/private/mdns/errno/darwin.errno/BOOL annotations, %m, star width/precision incl. clang's extra %s precision arg, os_log_create caching, process-wide signpost counter, activity id relations; two identical host runs, cold 3/3 incl C98/C91; promoted libsystem_trace f7ba3409)
## 2026-12-15 - C133 gate PASS: libxpc breadth 4 (XML plist decoding parity: entities, integer/real prefix scan, self-closing rules, base64 quads, civil-days dates, dict key self-close, trailing-garbage rejection, depth guard 512, UTF-16 BOM; 113-case byte-equal host golden, C125 62/62 + C40 28/28 regressions green, warm 3/3; promoted libxpc 7b2c0003)
## 2026-12-15 - F116 gate PASS: QuartzCore breadth 3 (CALayer/CAShapeLayer/CAGradientLayer/CATransaction/CAMediaTiming, 146 host facts, 36 documented variants; warm 3/3 incl F86; promoted QuartzCore 811ecd18)
## 2026-12-15 - C131 gate PASS: libsystem_notify breadth 4 (159-check probe: 6 token kinds x self/daemon, fork/xproc state, suspend_pid; C83 regression gate via multiset comparator; no library change; warm 2/2 x4)
## 2026-12-15 - F114 gate PASS: IOSurface breadth 17 (28 artifacts, 9/9 warm probes incl F109/F106/F102/F97/F95/F91/F89/F87)
## 2026-12-15 - F112 gate PASS: CoreText breadth 12 (41-check host gate, exports=644, warm 7/7 incl F108/F103/F101/F96/F92/F84; promoted CoreText 496f5394)
## 2026-12-15 - B67 gate PASS: Homebrew/CLT breadth 7 (xcode-select + xcrun SDK resolution, host golden; cold req-run PASS)
## 2026-12-15 - F111 gate PASS: CG/Onyx2D offscreen breadth 8 (7 CGPath region ops: normalize/union/intersect/subtract/symmetric-difference, line variants, separate components; 61-check host golden x2, 38075 randomized membership checks 0 mismatches, warm 7/7 incl F70/F74/F81/F86/F105; promoted CoreGraphics dc2dbbd7)
## 2026-12-15 - C130 gate PASS: libsystem_malloc breadth 3 (63 host-pinned checks: zone queries/stats/check, realloc/dealloc edges, aligned alloc, zone create/name/unregister/destroy, batch, purgeable, fork, 4-thread stress, MallocScribble/NanoZone; malloc_set_zone_name now frees via its owning zone; warm 5/5 incl C114; promoted dylib 94eb0838)
## 2026-12-15 - F113 gate PASS: Foundation breadth 13 (block-based NSArray/NSDictionary enumeration, passing-test, comparator sort; host golden x2, warm 7/7 incl F98/F98b/F94/F93/F73/F53; promoted Foundation 6a572860)
## 2026-12-15 - B66 gate PASS: Security breadth 24 (80 oid* DERItems, 39 kSec*/kSSL* CFStrings, 4 Apple module GUIDs, cssmAlgToOid/cssmOidToAlg; host golden 138/138, warm 11/11 incl B65-B31; promoted Security a9007694)
## 2026-12-15 - C129 gate PASS: libdispatch breadth 11 (22 host-pinned behaviors: dispatch_io, semaphores/groups, apply, suspend/resume, QoS, blocks, dispatch_data, timers, pipes, dispatch_mach; no code change needed, 6/6 warm regressions)
## 2026-12-15 - F110 gate PASS: ImageIO breadth 11 (CGImageSourceCreateThumbnailAtIndex option matrix: maxpx absent/0/negative/non-number normalization, native-size rendering, half-even scaling, EXIF transform, 8/16bpc thumbnail formats; Onyx2D 16-bit RGBA premultiply fix; 72-check host golden x2, warm PASS incl F104 732/F101 35/F96 203/F92 450/F84 543; promoted ImageIO 4bd6b960 + Onyx2D cdbcd97c)
## 2026-12-15 - C125 gate PASS: libxpc breadth 3 (bplist00 decoder for xpc_create_from_plist replacing the NULL stub, xpc_pipe_routine _XPC_EXPECTS_REPLY fix; 62-case byte-equal host golden, C40 28/28; promoted libxpc e52b28a8)
## 2026-12-15 - C126 gate PASS: libsystem_info breadth 5 (471 checks: 431 SDK export presence + 40 behavior lines, getpwuuid/getgruuid, mbr_check_*, compat-uuid translation, getservent/getprotoent counts, AF_LINK relation; host golden 01835704, warm 3/3, C56/C50 regressions green; probe+golden promoted, no library change)
## 2026-12-15 - K18 kext KPI & pthread/xnu-12377 header alignment PASS: rvn.kext.mk orders usr/local/include/kernel + Kernel.framework + System.framework PrivateHeaders ahead of userspace SDK headers, adds -nostdinc++ and expands CXXFLAGS after KERNEL_PRIVATE/MACOS_VERSION_MIN; kbuild-arm64.sh stages Libsystem private/pthread/*.h into arm64 kernel SDK; pthread.kext + corecrypto.kext gate 12377 shims on XNU_TARGET_12377 without KDK hacks; all 20/20 arm64 kext Makefiles align on ARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT}; 20/20 clean source builds + coalesced kernelcache pass K12-kc-check/K16-gate (27 kexts, 7 libs, 0 unresolved)
## 2026-12-15 - C128 gate PASS: libcopyfile parity (self-copy/hardlink no-op with EEXIST+EXCL, COPYFILE_STATE_FORBID_CROSS_MOUNT get/set; 30-check host probe ab0f400a, warm 5/5 twice; C123 variants now empty)
## 2026-12-15 - K17 gate PASS: XNU arm64 config & SysV SHM / desktop plumbing (MASTER.arm64* drop embedded secure_kernel from BSD_RELEASE and enable sysv_sem/sysv_msg/sysv_shm/config_coredump in BSD_BASE; SETUP/config propagates op_header options as -D<OPT>=1 in CONFIG_DEFINES so BSDKernel compiles real sysv_shm/sem/msg TUs; kbuild-arm64.sh drops file_stat_matches ccache sloppiness and purges stale relocated-worktree Makefiles; cold R1-R9 + 13/13 T2-sysv-shm-probe checks PASS: shmget/shmat/fork/IPC_STAT/shmdt/IPC_RMID, sysconf _SC_XOPEN_SHM=1, kern.sysv.*, kern.coredump=1, kern.sugid_coredump=0; kernel 9856cd8c43a77102, kernelcache 2ca8a7549e4ad3ed promoted)
## 2026-12-15 - C127 gate PASS: libdispatch breadth 10 (serial executor surface, dispatch_allow_send_signals SDK signature fix in spi_shims.c; 5/5 probes warm twice incl xpc regressions; libdispatch b0e23b09 promoted)
## 2026-12-15 - F105 gate PASS: CoreGraphics/Onyx2D offscreen breadth 7 (PDF interpreter + writer: 1-based page numbers, re operator rect fields, page box defaults, /Rotate, GetDrawingTransform; 57 checks warm, F70/F74/F81/F86 green; Onyx2D ff5d8cbd + CoreGraphics 5e2ccadc promoted)
## 2026-12-15 - F109 gate PASS: IOSurface breadth 16 (Mach-port face: special-port rejection in Z2LookupFromMachPort, send-only right from IOSurfaceCreateMachPort, stored-value ownership; 17-line host golden x3, warm 8/8 incl F106/F102/F97/F95/F91/F89/F87)
## 2026-12-15 - B65 gate PASS: Security breadth 23 (126 Security CFString constants with exact values, cssmPerror matrix, SSLSetEncryptionCertificate, SSLSetDatagramHelloCookie; host golden x2, warm 10/10 incl B64/B62/B61/B60/B59/B58/B57/B56/B31; Security promoted)
## 2026-12-15 - B63 gate PASS: Homebrew breadth 6, the real CLT story (CommandLineTools + /usr/bin proxies + GNU make/install in the image, per-uid TMPDIR; brew install --build-from-source hello prints Hello, world!; B51 installer/bottle gate green; cold 25/25)
## 2026-12-15 - F108 gate PASS: CoreText breadth 11 (descriptor matching, available-font collections, exclusion matching, CreateMatchingFontDescriptorsForFamily replace semantics, register/unregister; 32-check host golden x2, warm 6/6 incl F103/F101/F96/F92/F84; CoreText 004fa036 promoted)
## 2026-12-15 - F98 gate PASS: Foundation breadth 12 (NSDate locale descriptions + calendar formats, collections descriptions with indent/locale, directory enumerator level/postorder/skip, lock descriptions, NSConditionLock recursion fix; 315+24-line host golden x2, warm 6/6 incl F94/F93/F73/F53; Foundation 54f527f4 promoted)
## 2026-12-15 - C123 gate PASS: libsystem_kernel named gaps (posix_spawnattr defaults/accepted sets/roundtrip/NULL getters/spawn effect, getattrlistbulk, copyfile data/meta/xattr/nofollow/move/clone-exists/same/check/copied/state/callback, F_GETPATH edges, proc_pidpath sizes/parent/zombie, clonefile validation; 63 host-pinned checks x2 host golden, warm 4/4 incl C35/C45/C99; C99 probe fd-hygiene fix; six copyfile variants accepted with reasons (older libcopyfile import, handed to coordinator); clonefile-on-HFS ENOTSUP handed to K5)
## 2026-12-15 - Phase 0 harness hardening: req-run.sh auto-reaps stale dead-PID/orphan claims in ../fleet/claims while preserving completed/historical claims; fleet.sh + coord.txt enforce atomic .env-before-.txt queueing, duplicate-launch guard, and mandatory LANE_WORKTREE=1 on writing lanes; clean.sh resolves ../fleet from either tools/fleet or ../fleet and protects active running/queued/claimed lane out/<LANE> scratch directories
## 2026-12-15 - C124 gate PASS: libdispatch breadth 9 (dispatch_io path/with_io/water/interval/barrier/descriptor, workloop inactive + autorelease frequency, proc/vnode/data sources, testcancel, block QoS/perform/cancel, queue finalizer/assert_queue family/current queue, barrier_async_and_wait(_f); 25 host-pinned checks byte-equal, warm 5/5 incl C119/C117 xpc probes; all 358 SDK C symbols present, no libdispatch change needed)
## 2026-12-15 - C121 gate PASS: libsystem_info breadth 4 (58 host-pinned checks: root-anchored pwd/grp relations, mbr uid/gid-0 uuid round-trips + string conversions, si_* dispatch on the file module, herror matrix, hstrerror/gai_strerror out-of-range, getipnodebyname/byaddr, getnameinfo NI_NOFQDN/unknown-flag, getaddrinfo AI_NUMERICSERV/NUMERICHOST edges, ether_line, getifmaddrs; host golden x2, warm 3/3 incl C56/C50; SDK 431 exports vs Eden 559, 0 missing; probe-only, no libsystem_info change)
## 2026-12-15 - F107 gate PASS: ImageIO breadth 10 (CGImageMetadata XMP bytes/enums + complete GPS property mapping: 22 more {GPS}->exif:GPS* entries, GPSVersion->GPSVersionID but not Version; CGImagePropertyOrientation/TGACompression enums + IMAGEIO_PNG_* macros; host golden 153 checks x2, warm PASS 6/6 incl F104 732/F101 35/F96 203/F92 450/F84 543 variants=51; promoted ImageIO 5188cb61)
## 2026-12-15 - K16 gate PASS: resource-limit sweep + K15 leftovers (host-pinned probe over every Darwin RLIMIT_*: 47 checks; arm64 STACK defaults fixed to host values 8MiB-16KiB cur / 64MiB max via __arm64__-guarded DFLSSIZ/MAXSSIZ; coredump sysctls registered; SysV shm consistency pinned; cold 18/18; kernel 450cdaf5/e7f0c769)
## 2026-12-15 - B64 gate PASS: Security breadth 22 (CSSM module bootstrap Init/Terminate + ModuleLoad/Unload/Attach/Detach + GetAPIMemoryFunctions/privilege/GUID handles, keychain item import/export with PKCS7+PEM cert export, SSLCopyRequestedPeerName; host golden 144 lines x2, warm PASS 9/9 incl B62/B61/B60/B59/B58/B57/B56/B31; promoted Security c81a92d7)
## 2026-12-15 - F106 gate PASS: IOSurface breadth 15 (ObjC/CF object face part 2: formattedDescription: flags indentation, initializer type edges, attachment types through both faces, full plane getter matrix, wiring assertion lifecycle; 75-line host golden x3, warm 7/7 incl F102+F97+F95+F91+F89+F87; promoted IOSurface 5f923b22)
## 2026-12-15 - C122 gate PASS: libc++ runtime breadth (locale facets, iostream, filesystem, regex, chrono, string/string_view, thread/exception edges; host golden 243 lines x3 identical + C122b complementary probe x3; warm PASS 4/4 incl C34/C15; no libc++ change needed: baseline LLVM 17 libc++ matches the macOS 26 host across the surveyed surface)
## 2026-12-15 - C120 gate PASS: libsystem_c breadth 12 (acl/filesec/statx, scandir_b/glob_b/fts/readdir_r, cgetcap/link_addr/sigvec/getsubopt/_NSGet*/rune locale, dbopen/statvfs/psort/utime/getpeereid/lockf/exec*/atexit order/mkdirx; host golden x2 + --check-host 332/332, warm 32/32 incl C118/C116/C115/C114/C112/C110; errlst.c +ENOTCAPABLE 107, _CurrentRuneLocale = &_DefaultRuneLocale host-fixed; promoted libsystem_c abce64ef)
## 2026-12-15 - F104 gate PASS: ImageIO breadth 9 (660 host-measured public constants: 626 kCGImageProperty*, 14 kCGImageDestination*, 13 kCGImageAuxiliary*, 5 kCGImageSource*, 2 kCGImageProvider*, so 732 of the 732 host-exported public kCGImage* symbols now exist; host golden 732 checks x2, warm PASS 5/5 incl F101 35/F96 203/F92 450/F84 543; promoted ImageIO 15e95659)
## 2026-12-15 - C119 gate PASS: libxpc/libdispatch breadth 8 (listener create anonymous/named/endpoint, incoming-session handler replacement + reject_peer, misuse traps, session self-retain lifetime fix, deferred Mach lookup on resume, XPC_SERVICE_NAME=0 not a service context; host golden byte-equal x3, warm 8/8 incl C117/C113/C103; promoted libxpc 6ef3f754)
## 2026-12-15 - F102 gate PASS: IOSurface breadth 14 (ObjC class face: properties/use/purge/lock/SPI init by ID and port/timestamps/categories/child/protection; CF copyFormatting+copyDebug description matching the host text; 39-line host golden x3, warm 6/6 incl F97+F95+F91+F89+F87; promoted IOSurface 22dddd22)
## 2026-12-15 - F86 gate PASS: CoreGraphics/Onyx2D offscreen breadth 6 (affine/geometry, colorspace conversion + ColorSync info, patterns/shadings/CGFunction, CGLayer/tiled draws, image mask/decode, path/context ops; host golden 132 lines x2 identical, warm PASS 5/5 checks=112 incl F70/F74/F81; promoted Onyx2D 09cbafae + CoreGraphics f195cc07)
## 2026-12-15 - B62 gate PASS: Security breadth 21 (SecTransform encrypt/decrypt/sign/verify + 23 attribute constants, AES ECB/CBC with PKCS7, RSA OAEP and PKCS1 DigestInfo, SecKeyDeriveFromPassword default PRF SHA1->HMAC-SHA256 host fix; host golden x2 identical 102/102, warm PASS x2 8/8 incl B61/B57/B31/B60/B59/B58/B56; promoted Security 876726b8)
## 2026-12-15 - F100 gate PASS: CoreText breadth 9 (251 host-measured constants incl kCTFontDefaultWeights[9], reverse-cmap glyph names, font metrics weight/width/text-style + UIUsage carry, symbolic traits, font manager enable/system-visible; host gate 288 checks exports=640, warm PASS 2/2 incl F99 68; promoted CoreText 8528b06d)
## 2026-12-15 - F101 gate PASS: ImageIO breadth 8 (MaxPixelSize upscales small images to the box, CGImageDestinationCopyImageSource append-after-finalize/repeat + JPEG count>1 fail semantics, AddImageFromSourceWithMetadata nil metadata keeps source orientation/DateTimeOriginal; host golden x2, warm PASS 4/4 checks=35 incl F96 203/F92 450/F84 543; promoted ImageIO 513839ed)
## 2026-12-15 - B51 gate PASS: Homebrew breadth 5 (brew install --build-from-source hello completes, Hello world; real nice(1) in BSD/usr.bin with host-pinned golden; official installer pinned + ripgrep bottle + 10 host-golden behaviors + doctor triage x2 + directcc all green; cold 851s 20 checks PASS; promoted usr/bin/nice 2aa4c090)
## 2026-12-15 - F97 gate PASS: IOSurface breadth 13 (sniff length thresholds CP15/TF17 signed-64 incl CFData, value storability gate: nested dict-key whitelist + depth<=62/63 at SetValue/SetValues two-pass/creation, dict-key pre-read serialization, kernel-meta bit-tagged NaN/inf/-0.0 round-trip; 80-line host golden x3, warm 5/5 incl F95+F91+F89+F87; promoted IOSurface 0abbe963)
## 2026-12-15 - B61 gate PASS: Security breadth 20 (CSSM cert/algid getters, SecKeyGetCSSMKey ref-blobs, PBKDF2 SecKeyDeriveFromPassword, Wrap/Unwrap shapes, CreatePair ordered codes, PKCS12 chain walk, B57 healthy-host re-golden; host goldens x2 identical, warm PASS x2 7/7 incl B57/B31/B60/B59/B58/B56; promoted Security e7d06e40)
## 2026-12-15 - F96 gate PASS: ImageIO breadth 7 (CGImageDestinationCopyImageSource MergeMetadata/ExcludeXMP/ExcludeGPS/DateTime/Orientation, incremental sources, SetAllowableTypes once-semantics, thumbnail recast, CGAnimateImage; host golden x2 identical, warm PASS 3/3 checks=203 incl F92 450/F84 543; promoted ImageIO 67df25a7)
## 2026-12-15 - F99 gate PASS: CoreText breadth 8 (52 host-measured constants, CTRunGetBaseAdvancesAndOrigins, CTRunDraw/CTFrameDraw, CTLineEnumerateCaretOffsets, CTFramesetterCreateWithTypesetter; host gate 68 checks exports=380, warm PASS 1/1; promoted CoreText cae05447)
## 2026-12-15 - C117 gate PASS: libxpc breadth 7 (basic_description, reply_with_format, codesign grammar/match-desc, activity extras, _xpc_session_create_from_connection_4SWIFT, xpc_main direct-run abort; host golden byte-equal, warm 7/7 incl C113/C103x3; promoted libxpc d8672d7f)
## 2026-12-15 - C118 gate PASS: libsystem_c breadth 11 (vis trunc/CSTYLE/forms, wide _l, rune helpers, rand48 data, devname_r, TZ=UTC0; host 235/235 x2, warm 28/28 incl C116/C115/C114/C112/C110; promoted libsystem_c 36700c81)
## 2026-12-15 - F90 gate PASS: CoreText breadth 7 (justified-line space/tab distribution, ruby inter-char pin, CTFontCopyFeatures OT->AAT derivation, 6 new exports; 166 checks vs host golden, warm PASS 1/1, exports=323)
## 2026-12-15 - C116 gate PASS: libsystem_c breadth 10 (rune/wide stdio, printf/scanf _l, regwncomp_l, vis/unvis VIS_DQ + SYN-BAD rule, strtofflags/setmode, drand48/rand seqs, setsgroups_np/setwgroups_np -1/EOPNOTSUPP; host --check 186/186 x2, warm 24/24 incl C115/C114/C112/C110; promoted libsystem_c d4f98561 + libsystem_info e9214110)
## 2026-12-15 - B60 gate PASS: Security breadth 19 (SecTrust lazy-eval getters: GetCssmResultCode lazy-evaluates, GetCssmResult NULL-out/-67585 shapes, GetResult real CSSM_TP_APPLE_EVIDENCE_INFO array; B31 healthy-host re-golden; 138-line host golden x2, warm PASS x2 6/6 incl B31/B59/B58/B57/B56 (B57 eden 1-line trust.getcssmcode fix); promoted Security 26774a46)
## 2026-12-15 - F94 gate PASS: Foundation breadth 11 (NSDate -description GMT, NSISO8601 host acceptance matrix incl. Julian cutover, NSBlockOperation -initWithBlock:, %z negative pad, NSArray descriptionWithLocale:nil; 193-line host golden x2, warm 4/4 incl F93+F73+F53; promoted Foundation 6a1bbd9b)
## 2026-12-15 - F95 gate PASS: IOSurface breadth 12 (HDA double-overflow saturation fcvtzs-style, ColorPrimaries/TransferFunction non-string NSInvalidArgumentException via SetValue/SetValues, kernel-meta tagged plist encoding so CFNull/date/set/uuid/url sync with no guest CFNull diagnostic and exact wrapper types, NULL property trap SIGTRAP; 62-line host golden x3, warm 4/4 incl F91+F89+F87; promoted IOSurface b529c9d3)
## 2026-12-15 - B59 gate PASS: Security breadth 18 (SecItemExport PKCS12 PBES2-AES256/SHA256-MAC export with localKeyID pairing, keychain-import registration, host error shapes; 54-line host golden x2, warm PASS x2 4/4 incl B58/B57/B56; promoted Security 44307a5f)
## 2026-12-15 - C113 gate PASS: libxpc/libdispatch breadth 6 (xpc_array rich accessors, rich errors, peer-requirement constructors, xpc_session_*/xpc_listener_* over existing connections, activation gating FIFO drain, dict_init count fix, shmem zero-length/page-rounded map; host golden byte-equal x3, warm 4/4 incl C103 xpc2/xpc3/dispatch; promoted libxpc 1b9b1eaf)
## 2026-12-15 - F91 gate PASS: IOSurface breadth 11 (CreationProperties serialized copy + name/cast normalization, pre-read serialization placeholder + materialization on CopyValue/CopyAllValues, HDA int16-trunc SInt32 coercion, codepoint sniff keys + TF canonicalization, child-of-protected rejection, purge Empty->Volatile re-discard, stale mach-port lookup rejection; 111-line host golden x3, warm 3/3 incl F89+F87; promoted IOSurface 9a6aa268)
## 2026-12-15 - F93 gate PASS: Foundation breadth 10 (NSISO8601DateFormatter getObjectValue x2/updateFormatter + prefix parse, NSDateInterval _NSConcreteDateInterval/+allocWithZone:, NSJSONSerialization stream variants, NSError Cocoa 2048 synthesis; host golden x2, warm 3/3 incl F73+F53; promoted Foundation 2bc099f3)
## 2026-12-15 - B58 gate PASS: Security breadth 17 (SecTrust temporal/anchor per-cert results, exceptions cookie Copy/Set host semantics byte-identical, cssmrc priority + error strings, lazy eval; 261-line host golden x2, warm PASS x2 4/4 incl B57/B56/B33; promoted Security aceeee77)
## 2026-12-15 - F88 gate PASS: Foundation breadth 9 (+parseMachMessage:localPort:remotePort:msgid:components: host all-outs wire + NULL exception, sendBeforeTime:streamData: both variants host semantics, NSPortMessage initWithMachMessage:/copyWithZone:/swapped-alias completion; host golden x2, warm 3/3 incl F73+F53 regressions; promoted Foundation 2e9b7423)
## 2026-12-15 - K15 gate PASS: kernel fd caps min(rlim_cur,maxfilesperproc) dup2/F_DUPFD/fdalloc/fdavail (arm64-guarded, x86_64 untouched; REQ-RUN cold 12/12 r2, kernel 78dec05d; kern/sysconf sweep clean, K14 INFO_NEEDED closed)
## 2026-12-15 - B57 gate PASS: Security breadth 16 (SecPKCS12Import + PBES2/legacy PBE, SecItemImport PKCS12 routing, CopyValues otherName/policy-qualifier/dict-order, StatusCodes order, cert preference store, CSSM legacy surface; 685-line host golden, warm PASS x2, B55/B56 regressions MATCH)
## 2026-12-15 - F84 gate PASS: ImageIO breadth 5 (APNG decode/dest, TIFF strings/GPS/IPTC multipage, PNG16 RGB48, subsample factor-block, embedded JPEG thumbnail, metadata object surface, dest ImageMaxPixelSize/EmbedThumbnail/BackgroundColor/color-sharing, GIF delay/loop, declared-count, CopyImageSource, CGImageAnimation; 543 checks vs host golden, warm PASS x2; promoted ImageIO 5ac34a74 + Onyx2D 7180c21f)
## 2026-12-15 - F89 gate PASS: IOSurface breadth 10 (real trace ID distinct from surface ID, byte-bounded element dims + explicit-negative creation rejects, YCbCrMatrix key protection/value mirror, extended-pixels Top=0 + plain fallback, SharedEvent/WiringAssertion GetTypeID, ObjC nil-attachment edges; 216-line host golden, warm PASS 2/2 incl F87-gate 149/149)
## 2026-12-15 - F78 gate PASS: CoreText breadth 6 (plural descriptor matching NULL, justified-line glyph distribution, hhea lineGap leading fallback; 210 checks vs host golden, warm PASS 1/1, exports=317)
## 2026-12-15 - F87 gate PASS: IOSurface breadth 9 (align 32-bit wrap, alloc/plane fit geometry, typed-value key, live wiring count, task-port lookup; 149-line host golden, warm PASS x2)
## 2026-12-15 - F73 gate PASS: Foundation breadth 8 (wss:// TLS NSURLSession stream secure connections + real Mach-backed NSMachPort; REQ-RUN cold r3 PASS + warm r4 2/2 incl F53-gate)
## 2026-12-15 - K14 gate PASS: kernel sysconf ARG_MAX=1048576 + getdtablesize min(cur,maxfilesperproc) (arm64-guarded, x86_64 untouched; REQ-RUN cold 8/8 x2, ladder R1-R9 PASS, kernel 95188a0f)
## 2026-12-15 - B56 gate PASS: Security breadth 15 (SecTrustCopyResult multi-failure collection, CopyValues extension tails, SecKeyGenerateSymmetric/CreateFromData symmetric keys, SecIdentity sentinel -25300; 1978-line host golden, warm PASS x2)
## 2026-12-15 - C115 gate PASS: libsystem_c breadth 9 (unlocked stdio, _l printf/scanf completions, plain wide regex, devname console synth, getsgroups_np/getwgroups_np EOPNOTSUPP; host 162/162, warm 20/20 incl C114/C112/C110 regressions)
## 2026-12-15 - F85 gate PASS: IOSurface breadth 8 (timestamps/YCbCr/subsample storage, boolean creation keys, base-key protections, component arrays, plane BitsPerElement, child surfaces, ownership validation, XPC mach-send; 118 host-golden checks, warm 1/1)
## 2026-12-15 - C114 gate PASS: libsystem_c breadth 8 (*_l surface, entropy/identity; arc4random_uniform(0)==0 fix; 596 host + warm 16/16 incl C112/C110 regressions)
## 2026-12-15 - K13 gate PASS: IOHIDFamily arm64 builds from tree (-F Frameworks in arm64 blocks, x86_64 untouched) + 17-kext sweep rebuilt/staged; K13-gate PASS, REQ-RUN cold 7/7 x2 (kernelcache 7df7ff16)
## 2026-12-15 - B55 gate PASS: Security breadth 14 (SecCertificateCopyValues full model + extension shapes, cert pubkey attrs, SecTrustCopyResult lazy-eval/StatusCodes, SecKeychainCreate/item round-trips, SecIdentity matched/pref store; 572-line host golden byte-equal, warm PASS x4)
## 2026-12-15 - C112 gate PASS: libsystem_c breadth 7 (passwd/grp, tty/pty, crypt/misc, wide-case under UTF-8 + built-in UTF-8 case-map fix; 378 C112 + 445 C110 checks, warm 12/12)
## 2026-12-15 - F81 gate PASS: CoreGraphics/Onyx2D offscreen breadth 5 (URL provider/consumer/source, all 28 blends exact, mask clip, interp/shadow/text/stroke/gradient/transparency; F70 170 + F74 123 + F81 57 strict checks, warm PASS)
## 2026-12-15 - F83 gate PASS: IOSurface breadth 7 (20-plane cap, ProtectionOptions 0..15 cumulative expansion, SysMemOnly/IsDisplayable echo, atomic seed/lock counts, NotifierTypeID; 41 host-golden checks, warm 1/1 twice)
## 2026-12-15 - F80 gate PASS: ImageIO breadth 4 (incremental status/properties, GIF/APNG frame metadata, PNG/TIFF/BMP destination matrix, direct provider; 349 host-golden checks, warm 1/1)
## 2026-12-15 - C111 gate PASS: libxpc breadth 5 (peer cancel-recreate, once-only reply + INTERRUPTED semantics, endpoint edges, exact xpc_hash/copy; host-golden byte-equal, warm 4/4)
## 2026-12-15 - B54 gate PASS: Security breadth 13 (SSL policy OID base, SecPolicyGetValue hostname/Name, SecTrustGetTrustResult evaluates, not-trusted property error; 59-line host golden line-identical, warm 1/1 twice)
## 2026-12-15 - K12 gate PASS: kernel rebuilt no export-filter, IONetworking/IOPCI arm64 header glue, kc-check/filter-noop gates; integration boot PASS 7/7 cold
## 2026-12-15 - C110 gate PASS: libsystem_c breadth 6 (getline/strfmon/fts/regex/ACL-text probes; 521 host-golden checks, warm 9/9, no source change needed)
## 2026-12-15 - F82 gate PASS: IOSurface breadth 6 (purgeable/use-count/lock semantics, 3-plane layout, lookup races, max/align 141 keys; 182 host-golden checks, warm 1/1)
## 2026-12-15 - C108 gate PASS: libxpc breadth 4 (peer connection destruction, cancel serialization, sync send-with-reply, endpoint transfer, activity CHECK_IN; host-golden xpc probe 4/4 warm)
## 2026-12-15 - F79 gate PASS: IOSurface breadth 5 (creation matrix, lock edges, lookup paths, purge states, property max/align 47 keys, compressed planes; 174 host-golden checks, warm 1/1)
## 2026-12-15 - F74 gate PASS: CoreGraphics/Onyx2D offscreen breadth 4 (context state/clip/CTM, CGPath build/apply/bounds/contains, consumers/providers, image decode arrays; 137-line host golden, warm 2/2)
## 2026-12-15 - B53 gate PASS: Security breadth 12 (SecCms content-info accessors, message copy/decode/encode, Enveloped/Encrypted/Digested wrappers, signer-info getters, certs-only verify path, status strings; 31-line host golden, warm 1/1)
## 2026-12-15 - C109 gate PASS: libsystem_c breadth 5 (strtod/strtol/printf/sscanf, fnmatch/glob/wordexp, mbrtowc/locale, mktime DST/strftime/strptime; 208+171+179+164 host-golden checks)
## 2026-12-15 - F76 gate PASS: ImageIO breadth 3 (16-bit gray/RGBA parity, Exif sub-IFD inline values, TIFF/BMP props, GIF canvas; 308 host-golden checks)
## 2026-12-15 - F77 gate PASS: IOSurface breadth 3 (shared/atomic use-category counts, kernel unlock via kext lock state, send-right lookup; 133 host-golden lines)
## 2026-12-15 - F75 gate PASS: CoreText breadth 5 (ruby annotation API, run delegate metrics, multi-run splitting, language extents, frame progression; 86 host-golden checks)
## 2026-12-15 - B52 gate PASS: Security breadth 11 (SecCms API slice, certs-only SignedData encoder + BER decoder + digest contexts, SecCertificateFindByEmail/SubjectKeyID; 35-line host golden, 2x warm gate)
## 2026-12-15 - C107 gate PASS: libsystem_c breadth 4 (ftell cookie streams, TZ default rules, UTF-8 wcwidth ranges; 508+247+135 host-golden checks)
## 2026-12-15 - C106 gate PASS: libxpc breadth 3 (connection finalizer callback + refcount teardown, global-queue error handlers, suspend/resume, send_barrier; host-golden xpc probe)
## 2026-12-15 - F71 gate PASS: IOSurface offscreen breadth 3 (156 host-golden checks: mach-port transfer, value dictionaries, plane layout, lock lifetime, use/purgeable; watcher fallback for kext port selectors)
## 2026-12-15 - F72 gate PASS: ImageIO offscreen breadth 2 (JPEG quality/sampling/orientation, incremental sources, thumbnails, GIF frames, destination metadata, provider edges; 242 host-golden checks, warm 1/1)
## 2026-12-15 - F69 gate PASS: CoreText breadth 4 (paragraph/descriptor/collection/type-setter/frame-setter semantics, font manager paths, Onyx2D table tags; warm 1/1, 186 host-golden checks)
## 2026-12-15 - B50 gate PASS: Security breadth 10 (SecAsn1 multi-byte tags + SAVE fork, PKCS7/PEM import-export, real SecItemImportExportKeyParameters; warm 1/1)
## 2026-12-15 - F70 gate PASS: CoreGraphics offscreen breadth 3 (16-bit/float bitmap contexts, colour-space conversion, gradient structure, Onyx2D export merge; 5/5 gates warm)
## 2026-12-15 - B44 gate PASS: Homebrew breadth 4 (official installer pinned end-to-end, ripgrep bottle + 10 host-golden behaviors, CLT substitute; 3 cold runs 1/1)
## 2026-12-15 - F63 gate PASS: Foundation breadth 7 (NSPredicate MATCHES/LIKE, NSFileCoordinator, URLSession metrics/resume/stream/WebSocket; 5 probes, warm 1/1)
## 2026-12-15 - K11 gate PASS: real iig kernel generator (7/7 symbolsets, no export filter, cold boot 5/5; kernel 6a0e89ae)
## 2026-12-15 - B48 gate PASS: Security breadth 9 (SecAsn1 coder/templates, ACL simple contents, import/export X.509/PEM; warm 1/1)
## 2026-12-15 - C105 gate PASS: libsystem_c breadth 3 (getopt optional arg, utf8 control ranges; warm 8/8)
## 2026-12-15 - B46 gate PASS: DNS/mDNS breadth 3 (resolver edge cases, dnsinfo, mDNS register/browse; gate PASS)
## 2026-12-15 - C104 gate PASS: libxpc breadth 2 (xpc_equal null, date ns, audit token, listener creds, description; warm 4/4)
## 2026-12-15 - B47 gate PASS: Security breadth 8 (base64/digest/encode/decode transforms, Transform engine fixes; warm 2/2)
## 2026-12-15 - F68 gate PASS: CoreData breadth 3 (constraints, parent/child contexts, merge policy, fetched properties; warm 3/3)
## 2026-12-15 - F67 gate PASS: CoreGraphics offscreen breadth 2 (bitmap formats, path fill/stroke, PNG round-trip; 84 checks warm 4/4)
## 2026-12-15 - F65 gate PASS: framework regression sweep (CF URL resource properties NULL keys dict; prefs diag; warm 4/4)
## 2026-12-15 - F64 gate PASS: CoreText breadth 3 (font tables, line bounds, run ptr accessors, font manager keys; 91 checks)
## 2026-12-15 - C102 gate PASS: libsystem_c breadth 2 (stdio, locale, regex, time, memstream; warm 5/5)
## 2026-12-15 - C103 gate PASS: libxpc/libdispatch parity (xpc2 67/67, xpc3 29/29, C14 29/29 vs host)
## 2026-12-15 - F66 gate PASS: CoreData breadth 2 (FRC, container queues, migration, batch requests, history)
## 2026-12-15 - B45 gate PASS: Security breadth 7 (SecItem_ios, SecIdentity, SecAccess, Authorization, SecTrustSettings, SecTrustStore; warm 1/1)
## 2026-12-15 - F62 gate PASS: IOSurface offscreen breadth 2 (cross-process metadata page, 133 checks; F60 regression green)
## 2026-12-15 - F59 gate PASS: CoreData breadth 1 (predicates, stores, migration families, FRC; 480 exports)
## 2026-12-15 - B43 gate PASS: DNS/mDNS breadth 2 (skip unreachable nameservers, timely negative answers; resolver breadth probe)
## 2026-12-15 - F61 gate PASS: landed F54/F58/F56/F48 framework sources (host gates + BULKTEST r3 6/6)
## 2026-12-15 - F57 gate PASS: CoreText breadth 2 (variation axes, symbolic traits, CTFontManager; 291 exports)
## 2026-12-15 - C101 gate PASS: libsystem_c breadth (stdio/string/regex/wchar/time probes, __sflush fix; warm 5/5)
## 2026-12-15 - F47 gate PASS: Foundation breadth 5/6 (block retain isa guard, predicate IN/NSExpression, 12/12 gates)
## 2026-12-14 - F60 gate PASS: IOSurface offscreen breadth 1 (99 checks vs host golden, warm 1/1)
## 2026-12-14 - B42 gate PASS: DNS resolver breadth 1 (resolver probe vs host, dnsinfo host-shaped defaults; warm 1/1)
## 2026-12-14 - H11 gate PASS: warm image audit skip for test probes (host-only probe)
## 2026-12-14 - C99 gate PASS: libsystem_kernel breadth (212 checks, 0 diffs)
## 2026-12-14 - C100 gate PASS: libsystem_m math breadth (5060 checks, 0 diffs; libsystem_m d69a9869 promoted)
## 2026-12-14 - K10 gate PASS: kernel symbolset kext filter (kernelcache 9badaeb5, REQ-RUN 5/5, 27 kexts/7 libs, unresolved none)
## 2026-12-14 — C96 gate PASS: libmacho/pthread/platform residual parity (116-check probe, 0 diffs; libmacho promoted)
## 2026-12-14 — C98 gate PASS: libSystem parity trace/sandbox/info/coreservices (86-check probe, 76 matched + 10 variants, 0 diffs)
## 2026-12-14 — C95 gate PASS: CORPUS-CLI-100 widened to 110 binaries/150 cases (xattr, getconf, which, mktemp, ksh, md5, du, pax, test, link; guest 150 diff=0)

## 2026-12-14 - PD6 gate PASS: kext/kernel ABI reconciliation (OSMetaClass _ptmf2ptf 2-arg arm64, IOPlatformExpert export restored; cold PASS 10/10 x2, kernel 2f07e81b promoted)
## 2026-12-14 — C97 gate PASS: libSystem residual (kernel/c/darwin/malloc; 95-check probe, 92 matched + 3 variants)
## 2026-12-14 — B39 gate PASS: Homebrew breadth 3 (git bottle, from-source needs, doctor triage; cold PASS 14/14)
## 2026-12-14 — F52 gate PASS (host+guest): CoreText breadth (descriptor/collection/typesetter/paragraph/tab/glyph info/run delegate/attributes; 269 exports; Onyx2D SFNT/glyph-name/charset fixes)
## 2026-12-14 — F42 gate PASS: Foundation breadth 3 (formatters/locale; Foundation promoted)
## 2026-12-14 — B35 gate PASS: Security breadth (SecTrust/X509/TLS surface; cold PASS)
## 2026-12-14 — C85 gate PASS: libsystem_m functional breadth (444/444 host exports; cold PASS 5711 lines 0 diffs)
## 2026-12-14 — C84 gate PASS: libresolv/libsystem_info lookup parity (146 checks vs host golden)
## 2026-12-14 — F41 gate PASS: CoreGraphics offscreen breadth (221/221 host-matched)
## 2026-12-14 — C88 gate PASS: libSystem residual districts (oslog/cache/sandbox/coreservices; cold PASS)
## 2026-12-14 — C81 gate PASS: libdyld parity (51 missing dyld3 APIs; host export set complete)
## 2026-12-14 — K7 gate PASS: retire patch16 pre-12377 kext bits (12377 2-arg _ptmf2ptf overlay, hfs off removed nspace upcalls; cold PASS r4 13:06 login:+A8-ALIVE-42, kernel 13760537 promoted)
## 2026-12-14 — C80 gate PASS: libSystem getgroups/id parity (passwd-known user base-gid grouplist; req PASS x2 12:33/12:45 C80-GATE PASS, promoted)
## 2026-12-14 — C83 gate PASS: libsystem_notify+configuration parity (real configagent, sysconf/getloadavg fixes; cold PASS 503 lines)
## 2026-12-14 — F43 gate PASS: IOSurface breadth 3 (154 kIOSurface keys, plane-size/HPC/GPU-policy getters; 306/365 syms; cold PASS checks=553)
## 2026-12-14 — C82 gate PASS: socket/netdb parity probe (getaddrinfo/ifaddrs/sockopt/poll/loopback+unix sockets vs host golden; cold PASS x2)
## 2026-12-14 — F39 gate PASS: IOSurface breadth 2 (23 property-key constants, query/compressed-tile/use-count getters, CreateChildSurface; cold PASS x2 checks=381)
## 2026-12-14 — F35 gate PASS: CFDateComponents/CFDateInterval/CFCalendar trio (28 syms, host-probed; warm PASS x2; committed late from lane wt)
## 2026-12-14 — C77 gate PASS: Libsystem residual district versions (platform/pthread/c/darwin/malloc LC_ID_DYLIB match Apple .tbd, 183/209/1293/75/118 exports present; cold PASS 11:50, 4 artifacts promoted)
## 2026-12-14 — C78 gate PASS: libdispatch serial-executor hierarchy (SDK dispatch headers + runtime class chain match the host, workgroup join EBUSY/TSD membership; PASS 11:46/11:56, libdispatch promoted)
## 2026-12-14 — C79 gate PASS: libSystem umbrella shadow cleanup (25->15 direct exports, 10 shadows resolved to their reexported sublibrary; cold PASS x2 11:52/11:57, umbrella promoted)
## 2026-12-14 — F37 gate PASS: Foundation breadth NSUnit/NSMeasurement + NSPointer* (25 unit classes, modern pointer API; PASS 11:48 2/2, Foundation fe2a465e promoted)
## 2026-12-14 — F36 gate PASS: offscreen CG/CoreText gaps (CG high-interpolation 24-bit fixed model, CT run/line/tab/RTL breadth; 63/63 + 60/60 host-identical, PASS x2 11:22/11:35)
## 2026-12-14 — K6 gate PASS: legacy kext bridges retired (XNU 12377 arm64; 3 patch files dropped, cckprng random group rebuilt; cold PASS r4 11:32, kernel 075761ec promoted)
## 2026-12-14 — B33 gate PASS: SecTrust evaluation semantics (chain/anchors/verify-date, Apple result+error codes, exceptions, policy OIDs; cold PASS 11:34, 5 artifacts promoted)
## 2026-12-14 — C71 gate PASS: CommonCrypto breadth (5 rounds, 260-line host golden, missing exports 90->17; GCM chunked-update fix, CRC/baseXX; warm/cold PASS x5, promoted)
## 2026-12-14 — F38 gate PASS: IOSurface breadth (295-check differential probe, 2 host-measured variants documented; PASS x2 11:04/11:30, IOSurface 5b71a913 promoted)
## 2026-12-14 — F34 gate PASS: Foundation formatter parity (NSNumberFormatter/NSDateFormatter/NSDateInterval(Formatter); 2 probes PASS 11:23, Foundation artifact 019ef2b6 promoted)
## 2026-12-14 — B32 gate PASS: Homebrew breadth (brew update, install/list/uninstall jq, Portable Ruby fiddle parity; cold net PASS 11:25)
## 2026-12-14 — C75 gate PASS: libSystem.B umbrella reexport parity (39 host reexports, current-version 1356, init_after_boot_tasks export; cold PASS x2 10:43/10:46, artifact 4dcced00 promoted)
## 2026-12-14 — C76 gate PASS: libdispatch breadth (10 missing ObjC class/metaclass exports closed, 15-check differential probe PASS r1 10:45, artifact bbf58911 promoted)

## 2026-12-14 — B31 gate PASS: Security breadth (SecCertificate/SecPolicy/SecTrust residual APIs; warm PASS x3 10:30/10:31/10:34)

## 2026-12-14 — C74 gate PASS: libsystem_oslog+sysctl functional breadth (warm PASS r3 10:25, 53-line golden, 46 matched + 7 variants)

## 2026-12-14 — B11 gate PASS: BREW-GATE (install.sh -> /opt/homebrew, Portable Ruby 4.0.10, brew version/config, ripgrep bottle)

## 2026-12-14 — C72 gate PASS: libsystem_featureflags functional breadth (warm PASS r2 10:14, 96-line golden, 88 matched + 8 declared fixture variants)

## 2026-12-14 — C70 gate PASS: libcache functional parity (warm PASS 09:32, 1/1)

## 2026-12-14 — B30 gate PASS: SecItem/SecKeychain functional breadth (warm PASS 09:26/09:28)

## 2026-12-14 — K5 gate PASS: XNU 12377.121.6 arm64 boots to login: (cold req-run PASS 09:27)

## 2026-12-14 — F33 gate PASS: CoreData breadth 4 (warm PASS 09:08, 69 checks + F31 regression)

## 2026-12-14 — F29 gate PASS: offscreen ImageIO (warm PASS 09:29, 392/392 golden)

## 2026-12-14 — C69 gate PASS: libsystem_trial functional breadth (warm PASS 08:56, 57/57 golden)

## 2026-12-14 — C68 gate PASS: libsystem_sandbox+libquarantine residual parity (warm PASS 09:15, 119-line golden, 115 matched + 4 FREEDOM variants)

## 2026-12-14 — C67 gate PASS: libsystem_trace/os_log breadth 2 (warm PASS r1 09:10, 32/32 golden lines, 195/195 tbd exports)

## 2026-12-14 — F20 gate PASS: offscreen CG/ImageIO/CoreText breadth 3 (warm PASS r12 08:59, 20/20 probes; BMP/TGA/PBM/GIF byte-exact vs host)

## 2026-12-14 — B29 gate PASS: SecKey crypto-operations breadth (warm+cold PASS 08:59, host-differential probe; FREEDOM: no enforcement)

## 2026-12-14 — C62 gate PASS: libsystem_kernel parity batch 2 (warm PASS 08:50/08:51, 1598 exports 0 missing vs host .tbd)

## 2026-12-14 — F32 gate PASS: CFURL bookmarks/resource-properties + CFBundle resources (warm PASS r2 08:51/08:57, probes match host goldens)

## 2026-12-14 — C66 gate PASS: SDK system-library presence audit 2 (warm PASS 08:46, n=123 matched=113 variants=10; nine libraries homed, every SDK system install name loads in guest)

## 2026-12-14 — C64 gate PASS: libsystem_c parity (warm PASS x2 08:45/08:46, 60 probe lines host-identical; audit 1325 SDK exports vs 1341 staged)

## 2026-12-14 — C63 gate PASS: libsystem_platform/darwin/malloc/coreservices parity (warm PASS 08:19, 461 checks; 0 missing exports vs host in all four libs)

## 2026-12-14 — F30 gate PASS: Foundation streams/defaults parity (warm PASS 08:36, 10 sections vs host golden; NSStream events, NSFileHandle handlers, NSBundle architectures, enumerator errorHandler, NSUserDefaults synchronize=NO; probe streams.m restore pending lane rewrite)

## 2026-12-14 — F31 gate PASS: CoreData breadth 3 parity (warm PASS 08:22+08:25, 183 checks diffs=0; tombstones, multi-store history routing/expiry, 57 constants)

## 2026-12-14 — C65 gate PASS: absent libsystem_sysctl/util/voucher/telemetry/trust presence audit (warm PASS 08:24, n=26; macOS 26 ships none, real homes verified)

## 2026-12-14 — B28 gate PASS: SecTrust/SecIdentity/SecAccessControl parity (cold guest PASS 08:13, host-differential probe; evaluation per SDK-documented semantics while host trustd is down, FREEDOM: no enforcement added)

## 2026-12-14 — F24 gate PASS: CoreFoundation breadth parity (warm guest PASS r7 08:17, all five host-differential probes match goldens; CFStream bound pair, ISO8601 formatter, ValidatedFormat)

## 2026-12-14 — C61 gate PASS: libsystem_m scalar math parity (4696-check host-differential probe, warm guest PASS 08:10, diffs=0; 497/444 exports vs SDK .tbd, 0 missing)

## 2026-12-14 — F27 gate PASS: CoreData breadth 2 parity (226-check host-differential probe, persistent history/batch/migration/merge/FRC; warm guest PASS 08:00)

## 2026-12-14 — C59 gate PASS: libsystem_pthread parity (209/209 exports vs host .tbd, warm PASS x3; main-stack size diff kernel-owned)

## 2026-12-14 — B27 gate PASS: SecCode/SecStaticCode/SecRequirement/SecTask parity (signing-info incl. entitlements/requirements/CodeDirectory, requirement text+binary fade0c00 byte-identical to host; FREEDOM validity-allowed variants, host-differential probe vs committed golden with host-signed fixtures, warm+cold guest PASS)

## 2026-12-14 — C60 gate PASS: libSystem permission-surface parity (sandbox 162/162, quarantine 78/78 incl. responsibility_*, eligibility/symptoms/secinit probed semantics, small system libs present; permissive/FREEDOM, host-differential 535-check probe vs committed golden, warm guest PASS)

## 2026-12-14 — C58 gate PASS: libsystem_trace/os_log/os_activity parity (195/195 SDK symbols, expanded os_log_pack_send, backtrace, os_trace_* host semantics; host-differential probe vs committed golden, warm guest PASS x2)

## 2026-12-14 — C57 gate PASS: libcompiler_rt (all 73 host exports differential: atomics, __int128 div/mod, float/half conversions, complex) + libsystem_configuration dns_configuration_copy/notify (host goldens committed, warm guest PASS)

## 2026-12-14 — F28 gate PASS: Foundation file/process classes (NSFileManager copy/move/symlink/attributes/enumerator, NSFileHandle error APIs, NSProcessInfo, NSBundle localizations/load, NSTask terminationReason/signal, NSFileWrapper symlinks, NSKeyedArchiver; host-differential probe vs committed golden, warm guest PASS)

## 2026-12-14 — B26 gate PASS: SecItem keychain store scoping (kSecUseKeychain/kSecMatchSearchList, dup/not-found errnos, key/cert items as ref), SecKey ES key-class parsing + 23-key attribute parity, SecPolicy OIDs/properties/revocation; cert/key/policy host diff empty, cold guest 2/2 PASS

## 2026-12-14 — F26 gate PASS: QuartzCore breadth 2 (CATextLayer, CAGradientLayer, CAReplicatorLayer, CAScrollLayer, CAKeyframeAnimation, animation groups/copy, CAMediaTiming, CAValueFunction, CATransaction completion blocks; 15/15 checks, 63-fact offscreen probe vs host golden, warm guest 3/3 PASS)

## 2026-12-14 — C56 gate PASS: libsystem_info identity/netdb parity (0 missing vs the arm64 .tbd, 102-line host-identical probe over pwd/grp, getaddrinfo/gai_strerror, services, getifaddrs and the nsswitch module registry; warm guest 3/3 PASS)

## 2026-12-14 — C55 gate PASS: libsystem_c parity (populated export surface +11 symbols, classic %n when vm_region_64 gives no answer, 215-line host golden covering stdio/printf/scanf/str/mem/regex/glob/ftw/wordexp/random; warm guest 2/2 PASS)

## 2026-12-14 — B25 gate PASS: CommonCrypto + SecureTransport/TLS trust (chunked CFB/OFB/CTR keystream continuity, CTR counter advance, Update-after-Final, host-matching CCCryptorCreate option handling; SSLSetTrustedRoots/SSLCopyTrustedRoots wired into SecTrust verification; host-vs-Eden CommonCrypto diff empty, warm guest 2/2 PASS)

## 2026-12-14 — F25 gate PASS: umbrella re-export topology (Cocoa/ApplicationServices/CoreServices install names, versions, re-export edges and own tries equal the host; 20 libSystem math symbols re-exported as the host trie does; 2/2/22 own symbols, 0 missing; warm guest probe PASS)

## 2026-12-14 — C54 gate PASS: libdispatch parity (401 exports, 26-check host-differential probe: queues, sources, blocks, semaphores, data, barriers, groups, os_workgroup; 5 private ObjC SPI classes remain INFO_NEEDED; dylib 3a297cbe promoted)

## 2026-12-14 — F22 gate PASS: Foundation value classes (26-check host-differential probe over NSString/NSArray/NSDictionary/NSData/NSNumber, NSURL/NSURLComponents, NSDate/NSNumberFormatter descriptions, NSUserDefaults, plist XML dates, JSON object validity; Foundation/CF fixes listed in Docs/compat/F22.md)

## 2026-12-14 — F20 gate PASS: offscreen CG/ImageIO/CoreText parity (CG high-quality resample kernel derived from host probes, 612/612 1D golden samples + 2D outer product, wired to kCGInterpolationHigh; PNG encoder sRGB+eXIf and decoder sRGB/eXIf/InterlaceType; CoreText framesetter formula host-derived for Menlo/Georgia/Avenir/Times sizes 10-72, Helvetica exception documented; CGFontCreateWithDataProvider, CGPathCreateWithRect, CTFontGetUnitsPerEm added)

## 2026-12-14 — C49 gate PASS: libresolv + resolver API (host-golden differential probe, 103 checks 103 matched 0 variants: res_init/res_query/res_mkquery/res_send packet roundtrip, ns_name/ns_parse wire-format edge cases, res_debug formatting, resolver-config parsing; resolv.h restored to the SDK surface)

## 2026-12-14 — F23 gate PASS: CoreData breadth (host-golden differential probe, 73 checks 0 diffs: model/entity/property descriptions with subentity inheritance, coordinator + in-memory and SQLite stores over vendored sqlite 3.46.0, context insert/fetch(predicate,sort,limit,offset)/save/rollback, fetch-request roundtrip, class metadata; arm64 isa and committed-values cache fixes; NSSQLitePersistentStore open/save/close/reopen verified)

## 2026-12-14 — C53 gate PASS: libsystem_m math parity (host SDK audit 444 exports, 0 missing after c53_libm.c: 94 __simd_* vector entry points, 13 _Float16 scalars (exhaustive 65536 inputs, host-identical), 9 __invert_* matrix inversions, matrix_identity_* constants, __cos_d2/__sin_d2/__cos_f4/__sin_f4, __Libm_version; guest differential gate 1/1 warm PASS)

## 2026-12-14 — F21 gate PASS: QuartzCore offscreen CoreAnimation parity (host-golden differential probe: CALayer geometry/anchorPoint/affine transforms, sublayer tree, renderInContext with contents/masks/cornerRadius/z-order/opacity groups, CAShapeLayer path fill/stroke/dash/join/cap, CATransform3D, CAMediaTimingFunction, CAAnimation/CAMediaTiming defaults, CATransaction stack; 13/13 warm-guest probes; opacity groups composited through offscreen RGBA bitmap since Onyx2D ignores CGContextSetAlpha; facts-only renders for Onyx2D resampling and corner AA)

## 2026-12-14 — C52 gate PASS: libsystem_kernel syscall surface parity (host-golden differential probe: preadv/pwritev, stat family + $INODE64 aliases, kernelVersion string/number, openat_dprotected_np, debug_syscall_reject, reclaim accounting trap, posix_spawnattr archpref/nosmt/csm, clonefile/copyfile/getattrlistbulk/F_GETPATH/proc_pidpath edges; dylib 1256 exports vs 1229 (+27/-0); 0 diffs, variants enumerated (clonefile ENOTSUP on HFS+ root, INFO_NEEDED for skywalk/exclaves/private spawn setters); FREEDOM: dprotected no-op)

## 2026-12-14 — B24 gate PASS: Security core slice + TLS trust (106-line host-golden probe: SecRandomCopyBytes, SecCertificate, SecPolicy SSL/BasicX509, SecTrust create/anchor/evaluate/result, SecItem generic-password CRUD, SecCode/SecStaticCode/SecRequirement, error strings, bad-arg codes; 0 diffs cold boot; cert.pem trust proven; Eden return-code fixes in SecEdenTrust.c/SecEdenCode.c; FREEDOM: no signing enforcement, allowed answers)

## 2026-12-14 — C48 gate PASS: CORPUS-CLI-100 (100 unmodified macOS arm64 CLI binaries, 139 deterministic cases LC_ALL=C, guest output matches the committed host golden case by case: SUMMARY pass=139 diff=0 missing=0 total=139; guest harness guest-run/extract/reqgen/guest-compare added; warmvm agent now resets SIGPIPE/SIGHUP in the exec child so pipelines such as yes|head behave)

## 2026-12-14 — C50 gate PASS: libsystem_info + libsystem_pthread parity (host arm64 .tbd: 0 missing in both; host-golden probe 98 lines, guest PASS on BULKTEST+BULKTEST2 05:48/05:49 warm; 1 variant: guest-only EDEN-UNIMPL diagnostic for pthread_jit_write_protect_np, behaviour matches, FREEDOM no-op)

## 2026-12-14 — B23 gate PASS: mDNSResponder + DNS-SD parity (54-check host-golden probe: all 61 libsystem_dnssd exports, TXT round-trip, error edges, Mach service + daemon socket, live Register→Browse→Resolve→TXT→GetAddrInfo; 0 diffs cold boot)

## 2026-12-14 — C51 gate PASS: dyld/Mach-O parity (27-case host-golden differential probe: chained fixups formats 1/2/6/12, LC_BUILD_VERSION minos 11-26, classic LC_DYLD_INFO_ONLY, weak present/missing, reexport, @loader_path/@rpath/@executable_path, ad-hoc/unsigned/modified signatures, 18 malformed variants; 0 diffs, 14 enumerated variants; no dyld change needed)

## 2026-12-14 — C40 gate PASS: libxpc breadth 2 (28-check host-golden probe: wire serialization of every type incl. 256 KiB and nested 1000-array/100-dict, launchd lookup lifecycle errors, peer credentials via audit token, xpc_pipe routine from a service name, transaction balance, sync/async reply ordering; 28/28 host-identical; string ownership unified on _XPC_OWNS_BYTES)

## 2026-12-14 — B21 gate PASS: small libSystem members (11 members staged with the host export surface; 744-check host-golden probe, 8 enumerated variants, 0 unexplained diffs; 4 host-absent members are empty compatibility dylibs with canonical install names)

## 2026-12-14 — C38 gate PASS: libsystem_trace/os_log parity (195/195 host arm64 .tbd exports defined; host-golden probe 0 hard diffs, 1 variant: os_log_create(NULL,NULL) host traps, Eden permissive; fixed _libtrace_expand non-NUL-terminated spec and %@ object printing)

## 2026-12-14 — B17 gate PASS: mDNSResponder/Bonjour + BSD networking parity (ravyn-ifnamer now attaches en0; probe: dnssd getaddrinfo via mDNS, mDNS-only record, multicast on en0; B17-SUMMARY pass=10 fail=0, golden diffs=0)

## 2026-12-14 — C43 gate PASS: dyld runtime surface parity (108-check host-golden probe: _dyld_* introspection, dlopen/dlsym/dlerror/dladdr/preflight, RTLD handles, image callbacks, DYLD_* env vars and DYLD_PRINT_*; 105 matched, 3 documented variants - no shared cache in ravynOS, DYLD_ROOT_PATH honored by dyld2; missing-dylib message now dyld4's "tried:" form)


## 2026-12-14 — B14 gate PASS: launchd/launchctl parity (host launchctl byte copy vs guest: LaunchAgent and LaunchDaemon bootstrap/print/list/enable/disable/kickstart/bootout/load/unload, duplicate and missing-plist error codes, KeepAlive restart; launchd XPC pipe front-end, libxpc strerror/ownership/audit-token/plist conversions; B14-PAR-SUMMARY diff=0)

## 2026-12-14 — C47 gate PASS: libsystem_info + netdb/ifaddrs parity (207-check host-golden probe: getaddrinfo matrix incl. flags and bad hints, gethostbyname, getserv/getproto, getifaddrs/if_nameindex, getpwnam/getgrnam with _r edges, getgroups, sysctlnametomib, /etc/resolv.conf; 207/207 host-identical, 0 variants; /etc/protocols now staged by mkimage.sh and xnu-boot.sh)

## 2026-12-14 — C44 gate PASS: libSystem members - pthread + small libs parity (303-check host-golden probe: pthread attrs/stack/guard page rounding, mutex/cond/rwlock edges, TSD, cancel, QoS; libmacho get_etext/edata/end; libremovefile removefileat; libsystem_sandbox sandbox_init; 254 matched, 49 enumerated variants with reasons)

## 2026-12-14 — C46 gate PASS: libc++/libc++abi/libunwind runtime parity (one host-differential arm64 probe: exceptions across frames, rethrow, nested, exception_ptr, foreign _Unwind exception, noexcept terminate, throw-in-dtor, personality; RTTI dynamic_cast cross-casts and typeid names; terminate_handler; __cxa_* incl. atexit LIFO; sized/aligned/nothrow new and OOM handler; containers, iostream, ranges, threads, _Unwind_Backtrace; 89/89 lines host-identical, 0 variants; libunwind now exports the 2 host .tbd symbols via libunwind-glue.c, export audit missing=0)
## 2026-12-14 — F19 gate PASS: CF/Foundation breadth 3 (f19-cf differential probes 4/4 against committed host goldens: CF re-exports the 88 ObjC classes Foundation defines, so binaries binding NSDictionary/NSArray to the CF ordinal launch; CF weighted missing 2083 -> 70; +[NSLocale localeWithLocaleIdentifier:] implemented from NSLocale.h; hyphenation symbols exist and report unavailable via EDEN_UNIMPL_LOG, en_US pattern data remains a documented divergence)

## 2026-12-14 — C45 gate PASS: deep libsystem_kernel/libc surface (83-check host-golden probe: posix_spawn flag/port/action matrix, clonefile family, getattrlistbulk, copyfile callbacks/state, F_GETPATH variants, proc_pidpath sizes; host-identical except the HFS-root clonefile gap reproduced on host HFS+ and already owned by K5; no library change was needed)

## 2026-12-14 — C42 gate PASS: libsystem_notify/launchd-client parity (127-check host-vs-guest probe: notify self/daemon suites, fd and dispatch variants, tokens, state, cancel, post; launch_data encode/decode and cross-type getters; launch_msg GetJobs; bootstrap_look_up; xpc lookup error path; 126 exact matches, 3 documented set_integer variants where the host traps and the guest succeeds; liblaunch type guards, dict_remove absent key, new_fd dup; libvproc 3-arg strcpy compile fix)

## 2026-12-14 — C39 gate PASS: libdispatch host-identical behavior (30-check host-vs-guest differential probe: queues, sync/async, timers, apply, semaphores, groups, sources, dispatch_data, QoS, lifecycle; exports are a superset of the host arm64 tbd, 361 host symbols covered, 0 missing)

## 2026-12-14 — B20 gate PASS: ApplicationServices/Cocoa umbrella topology (11 re-exported libraries in host order, ATSUI placeholder added, ATS 236.0/HIServices 815.0/PrintCore 601.0 versions, QD re-exports ATSUI; probe links only the umbrellas and matches 9 host golden image version lines)

## 2026-12-14 — C41 gate PASS: libsystem_malloc/blocks/platform parity (219-line host-vs-guest probe: malloc classes/good_size, memalign, zone APIs, Blocks ABI, os_unfair_lock, os_once, workgroup basics; 206 lines exact, 15 enumerated variants - older guest libmalloc import and a kernel workgroup port, no Eden glue defect)

## 2026-12-14 — C37 gate PASS: dyld Mach-O load-command parity (platform 0 or >18 is refused with the host message "unknown platform in <path>"; the LC_ID_DYLIB string-offset error is byte-identical to dyld4; 30 crafted Mach-O variants exercised, chained fixups and LC_DYLD_INFO accepted)

## 2026-12-14 — B19 gate PASS: CoreServices umbrella re-exports (11 subframework install names and LC_ID_DYLIB versions match the host runtime; FSEvents real framework version 1407; probe links only -framework CoreServices)

## 2026-12-14 — F17 gate PASS: offscreen CG/CT/ImageIO/IOSurface parity (5/5 probe markers; CTLine truncation, framesetter sizing, O2 shadow, PNG properties, ImageIO UTI list)

## 2026-12-14 — F15 gate PASS: CF/Foundation host-vs-guest parity (106/106 probe lines; framework Info.plist install fix, libxpc owned-string copy)

## 2026-12-14 — C35 gate PASS: libsystem_kernel/info/copyfile surface (132 host-golden lines; all 13 diffs are the HFS clonefile gap enumerated as variants and handed to K5)

## 2026-12-14 — C33 gate PASS: cross-process XPC parity (libxpc Mach transport sized from the message, owned data buffers, endpoint transfer; 9/9 host-golden checks in a warm guest)

## 2026-12-14 — B18 gate PASS: codesign/sw_vers/otool CLI parity (Eden codesign ad-hoc sign/display/verify, install_name_tool, otool -L/-l; 12 checks match the host golden; unsigned code allowed = FREEDOM)

## 2026-12-14 — C32 gate PASS: ObjC runtime parity (arm64 MSB tagged-pointer config; no fatal-signal handlers by default like Apple; probe 15/15 sections, 2/2 warm guest probes, hard-diffs=0)

## 2026-12-14 — C34 gate PASS: libc++ arm64 export parity (every arm64 symbol the macOS 26 host libc++.tbd exports, incl. the 11 F1-listed ones, plus all 384 libc++abi re-exports; host-differential probe 33/33 lines host-identical, warm guest PASS)

## 2026-12-14 — B16 gate PASS: Security.framework breadth (owner keychain SecItem, RSA/ECDSA SecKey sign/verify/encrypt, certificate/trust anchor chain, SecCode/SecStaticCode always valid FREEDOM; 6 warm guest runs)

## 2026-12-14 — C31 gate PASS: libc/libm behavioral parity corpus (240 host-differential checks: printf/strtod/strtol/qsort/locale/strerror/iconv/fnmatch/glob/regex, diff=0; 4 xfail on the vm_region_64 kernel issue reported to K5)

## 2026-12-14 — H10 gate PASS: EDEN_UNIMPL_LOG + crash diagnostics (fatal-signal backtrace and default ObjC uncaught-exception handler on fd2/serial, 4/4 warm probes; host gate PASS)

## 2026-12-14 — F16 gate PASS: cfprefsd + distnoted parity (CFPreferences set/read and distributed-center post/observe across processes, 5/5 probes; libxpc resume/send ownership fixes are B14's)

## 2026-12-14 — C30 gate PASS: libcompiler_rt arm64 builtins (73/73 Apple exports, host-identical probe); fix __udivmodti4 ABI and __clear_cache

## 2026-12-14 — B15 gate PASS: BSD sockets + resolver parity (76-line host-vs-guest probe; /etc/services staged in image/boot paths; IP_DONTFRAG gap handed to K5)

## 2026-12-14 — F18 gate PASS: framework re-export topology (AppKit -> Foundation/ApplicationServices, QuartzCore -> libobjc); compat_audit weighted gaps AppKit 33771->11244, Cocoa absent->11323

## 2026-12-13 — Fleet wrap-up: notes single store + protocol, STATE handoff for Mac mini, lane branches folded and removed

## 2026-12-13 — Fleet wrap: gates PASS C29 (libSystem exports 28/28), F14 (offscreen 31/31), W7 (SkyLight display/window/events 41/41), W8 (IOSurface cross-process); WIP folded: B11, B14, F15, F16, K5 (guest runs pending)

## 2026-12-13 — NEON: CANON 4D CGDirectDisplay on SkyLight runtime queries; minimal QuartzCore CARenderServer (IOSurface compositor, /dev/fb present); host probes 11/11, REQ-RUN DRY-PASS, guest run pending

## 2026-12-13 — H9 gate PASS: per-lane isolation on by default (lane.sh worktree default, probe verified)

## 2026-12-13 — H8 commit-debt wave 3 (archived docs, tracked .o, PASS records, B1 NET re-proved); K4 probe SPDX headers

## 2026-12-13 — C28 gate PASS: dyld/Mach-O differential parity (72/72 lines vs host, 2 FREEDOM, 1 dlerror-body VARIANT); upward deps left out of dlsym handle scope, dlopen mode printed as host

## 2026-12-13 — K3 gate PASS (R4 marker): XNU 12377.121.6 arm64 (RELEASE_ARM64_QEMU_VIRT) prints its banner and reaches vm_page_bootstrap; not yet the live kernel

## 2026-12-13 — C24 gate PASS: HFS /private/tmp 1777, df, wait4path, diff -y, pax AppleDouble (guest 20/20)

## 2026-12-13 — C27 gate PASS: corpus set runs from macOS system paths on the arm64 guest (139/139 CLI + 36/36 interpreter cases match host; macbuild stages the set)

## 2026-12-13 — C26 gate PASS: CORPUS-CLI-100 (Phase 1 exit) 139/139 CLI + 33/33 interpreter cases identical host vs arm64 guest (baseline + overlay; libperl and magic.mgc still overlay-only)

## 2026-12-13 — C25 gate PASS: libSystem differential probe 9/9 markers in guest (open diffs: neon_fp16, x86 hw.optional errno for K3; clonefile ENOTSUP on HFS+)

## 2026-12-13 — H7 gate PASS: commit debt wave 2 (mkimage --dtb and minimal-root fixes, ended-lane tests)

## 2026-12-13 — C23 gate PASS: unmodified zsh/bash/awk/perl/sqlite3/bsdtar/vim match the host 33/33; rootless_check_trusted_fd added (query only)

## 2026-12-13 — C22 gate PASS: cp/dd/stty/pax/diff/cmp/libmd/sync/link/unlink base tools match the host (BULKTEST r4 10/10; /tmp sticky-bit diff open)

## 2026-12-13 — B13 gate PASS: unmodified curl/git HTTPS verdicts match the host; tls-ec relay deadlock fixed

## 2026-12-13 — H6 gate PASS: commit debt wave 1 (arm64 loader, XHCI/PCIe ECAM/fbdev portability, X6-X14)

## 2026-12-13 — C20 gate PASS: loader matrix; no codesign kills or rejects (freedom policy); libicudata re-signed

## 2026-12-13 — C21 gate PASS: startup U-state hang fixed (vm_pageout.c wakes the shadow object after UPL commit/abort)

## 2026-12-13 — H5 gate PASS: boot reliability 10/10 (arm64 start.s DSB/ISB after IC invalidate; H5-health probe)

## 2026-12-13 — C9 gate PASS: CORPUS-CLI-100 (100 unmodified macOS arm64 CLI binaries, 139 cases); libxo, pcre, libedit, ncurses, libutil

## 2026-12-13 — B5 gate PASS: brew prerequisites (otool, install_name_tool, sw_vers, codesign, /opt/homebrew, Portable Ruby)

## 2026-12-13 — B12 gate PASS: Security.framework parity for brew tools (SecItem file keychain, SecKey, kSec constants; 16/16)

## 2026-12-13 — Freedom policy: no macOS lockdown (signing, Gatekeeper, SIP, TCC enforcement); APIs answer allowed/valid

## 2026-12-13 — C18 gate PASS: libxpc/libdispatch parity (C18-xpc 10/10), os_workgroup, libdns_services

## 2026-12-13 — C19 gate PASS: arm64 ad-hoc codesign parity (CS_SIGNED/CS_KILL); 3 enumerated diffs

## 2026-12-13 — License: Eden-original files under MPL-2.0 (LICENSES/MPL-2.0.txt); SPDX header rule for new files

## 2026-12-13 — C17 gate PASS: VFS syscall parity (C17-vfs 62/62 vs HFS+ host); clonefile modern flags and CLONE_ACL gating

## 2026-12-13 — C16 gate PASS: arm64 user VA max matches macOS (C8-vm 17/17, C8-mach 39/39, ladder R1-R9)

## 2026-12-13 — K4 gate PASS 5/5: sh builtin kill no longer SIGTERMs probed children via stale getopt state (arm64)

## 2026-12-13 — B10 mDNSResponder/DNS-SD gate PASS: 12/12 on net boot, per-question UDP sockets, /etc/hosts records (arm64)

## 2026-12-13 — F13 umbrella re-exports gate PASS: ApplicationServices 11 subs, Cocoa, ColorSync match SDK topology (arm64)

## 2026-12-13 — F12 CF constants + Foundation classes gate PASS: NSProgress, NSUserActivity, NSDateComponentsFormatter, NSFileWrapper, ~110 keys (arm64)

## 2026-12-13 — F11 offscreen CG drawing + ImageIO parity gate PASS: clip masks, glyph clip modes, clipBoundingBox, PNG/JPEG roundtrip (arm64)

## 2026-12-13 — C13 libSystem umbrella + v2 atfork gate PASS: relink with secinit/containermanager reexports, vfork skips user atfork handlers (arm64)

## 2026-12-13 — C15 libc++/libc++abi parity gate PASS: from_chars floating point, typed new/delete, RTTI name exports; export audit missing=0 (arm64)

## 2026-12-13 — F10 Foundation ObjC exports gate PASS: NSOrderedSet, NSCache, NSBlockOperation, NSURLComponents, byte-count and ISO8601 formatters; diff-cf 39/39 (arm64)

## 2026-12-13 — C14 libxpc/libdispatch parity gate PASS: host-identical dispatch and XPC probe; real connection cancel, errors and object lifetimes (arm64)

## 2026-12-13 — F9 offscreen CG/CT text gate PASS: matches host advances and layout, SSIM 0.9946 (arm64)

## 2026-12-13 — C12 syscall parity gate PASS: 94 checks match host; dyld opens /dev/console only for pid 1; ATTR_VOL_FSTYPENAME (arm64)

## 2026-12-13 — F8 CFStringTransform, CFStringTokenizer, CFFileDescriptor gate PASS: 32/32 differential probes (22-dateformatter excluded, known ICU data) (arm64)

## 2026-12-13 — F5 libobjc +initialize gate PASS: objcinitprobe matches host; CF instances get Foundation faces (arm64)

## 2026-12-13 — B8 git/curl HTTPS gate PASS: req-run 7/7 (FSEvents.framework, libexpat, SecureTransport short I/O, os_log/os_crash SPIs) (arm64)

## 2026-12-13 — F8 CFAttributedString + CFNotificationCenter gate PASS: 29/29 differential probes (22-dateformatter excluded, known ICU data) (arm64)

## 2026-12-13 — F7 CF libobjc reexport + NS constants gate PASS: 26/27 differential probes host-identical (22-dateformatter ICU glue) (arm64)

## 2026-12-13 — B9 plain-boot DHCP/resolver/getaddrinfo/curl gate PASS (arm64)

## 2026-12-13 — F6 CF/Foundation batch 2 gate PASS: 24/25 differential probes host-identical (22-dateformatter differs in ICU date/time glue) (arm64)

## 2026-12-13 — H3 warm-VM gate PASS: virtio-console transport (new RavynVirtIOConsole kext), 16 MiB put/get with sha match, 20 warm runs <2s (arm64)

## 2026-12-13 — F2 CF/Foundation gate PASS: 17/17 differential probes host-identical (arm64)

## 2026-12-12 — B1 NET gate PASS: virtio-net + IONetworkingFamily (Apple OSS) + ifnamer + edenresolv; guest DHCP, ping, DNS, TCP/80 all pass (arm64)

## 2026-12-12 — W6 gate PASS: SkyLight window lifecycle over Apple MIG ids (create/move/shape/order/release, per-connection cleanup); 32/32 host-identical, W4/W5 regressions PASS (arm64)

## 2026-12-12 — B7 BREW-GATE curl gate PASS: Apple OSS curl/libcurl.4 (93/93 SDK exports); probe matches host, unmodified Apple arm64e curl agrees; git still blocked (FSEvents, libsystem_trace, libexpat)

## 2026-12-12 — B6 BREW-GATE trust/umbrella/closure gate PASS: Security TLS + SecTrust on the baseline (tls-rsa/ec, 8/8 trust probes host-identical), CoreServices reexports and libcurl imports resolve (arm64)

## 2026-12-12 — C10 gate PASS: libsystem_c vfork (fork semantics, as macOS 26); differential probe matches host except user_atfork handlers (known)

## 2026-12-12 — C11 gate PASS: Darwin 25.3.0 identity and exact sysctls/uname (13/13 guest checks, arm64)

## 2026-12-12 — W2 IOHID event stream gate PASS (arm64 guest keyboard+pointer via com.apple.iohideventsystem; host run lists services and delivers events, key/pointer comparison blocked: no host input injection)

## 2026-12-12 — C8 Mach IPC gate PASS: port/msg, mach_vm and launchd on-demand differential probes (known variants: XNU 19.6 release, 63 GiB user VA)

## 2026-12-12 — H4 req-run PASS: one-command test request runner (2/2 probes, 40s boot on baseline clone; needs pending mkimage --root and gate-boot changes)

## 2026-12-12 — C5 XNU/libSystem parity probes PASS (7 differential probes; 3 known XNU 19.6 variances)

## 2026-12-12 — B3 corpus-cli CORPUS gate PASS (27/38 unmodified macOS arm64 cases; arm64e exec grading, macOS 26.3.1 identity)

## 2026-12-12 — C7 dyld parity DYLDP PASS (arm64e/USERLAND24, $INODE64, silent weak-missing)

## 2026-12-12 — H2 warm-VM runner WARMVM-GATE PASS (20 warm runs <2s)
- tools/warmvm: persistent arm64 HVF guest, serial exec agent, host Mach-O and dylib runs; 9p pending a driver.

## 2026-12-12 — F4 libc++/libc++abi split PASS (guest f4cxxprobe fails=0)
- Standalone libc++abi.dylib re-exported by libc++.1 (host structure); 9 missing arm64 symbols from upstream LLVM 19; 2 from_chars float/double remain INFO_NEEDED.

## 2026-12-12 — C4 libSystem parity probe PASS (guest vs host, enumerated diffs)
- Apple <spawn.h> replaces the FreeBSD one (POSIX_SPAWN_* values matched to Darwin); AvailabilityInternal.h gains Apple's __API_AVAILABLE_GET_MACRO fallback.

## 2026-12-12 — W5 SkyLight client connects to the guest server PASS
- MIG connect/session/event-port sequence over com.apple.CARenderServer; 19/19 checks equal host, W4 probe 35/35.

## 2026-12-12 — F4 libxpc cross-process endpoint transfer and dispatch PASS (guest)
- libxpc sends endpoints and Mach send rights between processes; C3 symbol set (fails=0). libc++/libc++abi split follows after its guest proof.

## 2026-12-12 — W4 guest SkyLight server endpoints PASS (35/35, R1-R9 green)
- SkyLightServer daemon checks in the SkyLight Mach services and answers 40202/40208/40254/40273; other ids log and error. Host file is a host pair-test against this server.

## 2026-12-12 — F1 observability and B2 CoreServices umbrella PASS (guest, R1-R9 green)
- EDEN_UNIMPL_LOG, uncaught-exception/fatal-signal printer, logged Libsystem stubs; libxpc fixes land with F4.
- CoreServices re-exports and install name match the SDK; Security lands with B4.

## 2026-12-12 — H1 lane isolation PASS (CANON Phase 0, host-only)
- Per-lane worktrees + APFS sysroot clones (tools/fleet/wt.sh), -MMD -MP header deps.

## 2026-12-12 — SkyLight host probes PASS (CANON 4C, host-only)
- skylight-probe 13/13 and skylight-probe2 15/15 with bootstrap/MIG specs; no guest parity yet.

## 2026-12-12 — bare-minimum desktop gate PASS (single live boot, c405)
- arm64 guest: desktop drawn, NSButton QMP click feedback, AppKit menu Shell>Terminal opened Cocoa terminal, typed "echo hi" visible; COMPAT21 PASS rc0, checkshots PASS (A21 r3, AppKit 48fd8a4b).
- Portability: PCI INTmap=128 from firmware _PRT (X5 r6 PASS, ladder R1-R9).

## 2026-12-12 — arm64 desktop behaviour milestone

- Desktop: ravyndesk /dev/fb desktop (800x600) draws the background, menu bar and
  a button; a QMP click shows feedback; the menu's "Terminal" item opens a pty
  shell window and typed `echo hi` is visible (4 screendumps PASS, A13 r5b).
- Input: virtioinput kernel driver drives virtio-keyboard + virtio-tablet,
  buses discovered from the device tree / ECAM.
- Framebuffer: UEFI GOP handed to /dev/fb on ramfb; CoreGraphics draw reaches
  the scanout (D14 PASS: D14-FB-OK / D14-DRAW-FB-OK 800x600).
- launchd/daemons/XPC: D9a/D9b/D10/D11 PASS on arm64 (cftest, launchctl load,
  syslogd+notifyd from plists and staying up, xpctest).
- Kernel: generic-firmware pmap fix (no `/defaults`), SMP1/SMP4 to login.
- Compat: host-SDK-built C binary passes in the guest; C++/Foundation gaps open.
- Scope: this is the first-milestone /dev/fb desktop the user approved; the
  Apple-exact WindowServer/AppKit path (A14/A16) remains the binary-compat target.
