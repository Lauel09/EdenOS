# EdenOS `/usr/libexec/lsd` (LaunchServices Daemon) Specification

- **Status**: Clean-room implementation (`SPDX-License-Identifier: BSD-2-Clause`)
- **Binary path**: `/usr/libexec/lsd`
- **LaunchDaemon**: `/System/Library/LaunchDaemons/com.apple.lsd.plist` (`ProgramArguments: ["/usr/libexec/lsd", "runAsRoot"]`)
- **LaunchAgent**: `/System/Library/LaunchAgents/com.apple.lsd.plist` (`ProgramArguments: ["/usr/libexec/lsd"]`, `LimitLoadToSessionType: Background`)

## 1. Mach Services & Event Publishing

Matches macOS 26.3.1 `com.apple.lsd.plist`:

- `com.apple.lsd.mapdb` (read-only mapped database queries)
- `com.apple.lsd.modifydb` (bundle registration & user handler overrides)
- `com.apple.lsd.open` / `com.apple.lsd.openurl` (application & URL launch resolution)
- `com.apple.lsd.extensions` / `com.apple.lsd.plugin`
- `com.apple.lsd.diagnostics` / `com.apple.lsd.personaobserver` / `com.apple.lsd.trustedsignatures` / `com.apple.lsd.advertisingidentifiers`
- `com.apple.security.translocation`
- Daemon-only: `com.apple.lsd.dissemination`, `com.apple.lsd.encryption`
- `PublishesEvents`: `com.apple.launchservices.LSObserver`

## 2. UTI Conformance DAG (`uti.{h,c}`)

- **Case-insensitivity**: UTI identifiers compare ASCII case-insensitively (`UTTypeEqual`).
- **DAG Traversal**: Cycle-safe BFS over `conforms_to` edges; reflexive (`ls_uti_conforms_to(db, X, X) == true`).
- **Tag Resolution**: Bidirectional mapping for `public.filename-extension` (case-insensitive, leading `.` stripped) and `public.mime-type` (case-insensitive).
- **Dynamic UTIs (`dyn.a...`)**: Unregistered tags synthesize a deterministic Apple-compatible dynamic UTI (`dyn.a` + custom 32-char base32 alphabet `abcdefghkmnpqrstuvwxyz0123456789` omitting `i, j, l, o`) encoding the tag class, tag value, and optional conforming parent UTI, enabling lossless decoding and conformance queries.

## 3. Handler Ranking & Resolution (`lsdb.{h,c}`)

For `ls_db_copy_default_handler_for_uti` and `ls_db_copy_default_handler_for_url_scheme`, candidates are ranked strictly in macOS precedence order:

1. Explicit per-user handler override (`LSHandlers`).
2. UTI specificity (direct match beats inherited ancestor conformance; shallower DAG distance wins).
3. `LSHandlerRank`: `Owner` (3) > `Default` (2) > `Alternate` (1); `None` (0) is never selected as a default.
4. `CFBundleTypeRole` match (`Editor` > `Viewer` > `Shell` when querying `LS_ROLE_ALL`).
5. Bundle version (`CFBundleVersion` numeric dot-tuple comparison, highest wins).
6. Install-domain priority (`/Applications` > `/System/Applications` > `~/Applications` > other).

## 4. Persistence & Concurrency

- Protected by `pthread_rwlock_t` (lock-free concurrent readers, serialized writers) with a monotonic `uint64_t generation` counter.
- Atomic binary snapshot (`LSDB` v1 header + CRC32) written via temp file + `fsync` + `rename`.
