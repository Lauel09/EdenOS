# Research Track #29: `AuthenticationServices.framework`, `LocalAuthentication.framework` (`coreauthd`), & `CryptoTokenKit.framework` (FIDO2 / Passkeys / Smart Cards) — Upstream-First Dual-Arch Architecture

- **Status:** Research & Architecture Proposal (READ-ONLY — pending Director review for `Docs/fleet/ROADMAP.md` promotion)
- **Date:** 2026-12-21
- **Architectures:** Dual-arch `arm64` (Apple Silicon / QEMU HVF) + `amd64` (x86_64 / QEMU TCG, `-mno-avx -mno-avx2`)
- **Policy Constraints:** Upstream-First (zero re-invention of commodity crypto/CBOR/CTAP2 stacks), Strictly Zero GPL/AGPL in-tree (`MIT`, `BSD-2/3-Clause`, `Apache-2.0`, `ISC`, `MPL-2.0`, `APSL-2.0`), Zero Duplicate Vendoring, **FREEDOM Policy** (real cryptographic & UNIX UID security without Apple Developer ID, Associated Domains, TCC, or code-signing gatekeeping)

---

## Executive Summary

Modern macOS desktop applications — GitHub Desktop, VS Code, Slack, Linear, Raycast, 1Password, Bitwarden, Tailscale GUI, browsers, and enterprise OpenSSH/VPN clients — depend on a tightly coupled three-framework authentication plane:

1. **`LocalAuthentication.framework` + `LocalAuthenticationEmbeddedUI.framework` + `coreauthd`**: Interactive user-presence verification (`LAContext`), reusable authentication tokens (`externalizedContext`), embedded AppKit/SwiftUI auth controls (`LAAuthenticationView`), and Keychain `SecAccessControl` enforcement (`kSecUseAuthenticationContext`).
2. **`AuthenticationServices.framework`**: System OAuth2/OIDC browser sign-in (`ASWebAuthenticationSession` with custom URL-scheme and HTTPS callback capture), WebAuthn/CTAP2 Passkeys (`ASAuthorizationPlatformPublicKeyCredentialProvider`) and roaming USB FIDO2 security keys (`ASAuthorizationSecurityKeyPublicKeyCredentialProvider`), plus third-party password-manager / autofill extensions (`ASCredentialProviderExtension`, `ASAccountAuthenticationModificationExtension`).
3. **`CryptoTokenKit.framework` + `ctkd` + `PCSC.framework` (legacy compat)**: USB CCID smart-card slot management (`TKSmartCardSlotManager`, `TKSmartCard`), hardware token Keychain identity surfacing (`TKToken`/`TKTokenDriver`/`TKTokenSession` for YubiKey PIV & OpenPGP cards), PC/SC `winscard.h` binary compatibility (`PCSC.framework`), and OpenSSH `ssh-keygen -D` / `ed25519-sk` integration.

An audit of `/Users/ariya/eden-os/EdenOS` shows that **none of these five frameworks currently exist** in `Frameworks/`, `SecEdenKeychain.c` currently strips `kSecUseAuthenticationContext` and `kSecAttrAccessControl` as ignored metadata keys, and `EdenXHCIPort` lacks both **Interrupt-OUT** (required by FIDO2/CTAP2 HID) and **per-DCI transfer rings** (preventing concurrent Bulk-IN/OUT + Interrupt-IN required by USB CCID smart-card readers).

This memo specifies a clean, **100% permissive (`MIT`/`BSD-2-Clause`/`Apache-2.0`/`MPL-2.0`, zero GPL/AGPL, zero LGPL required in core OS)** dual-arch architecture organized into **4 file-disjoint work packages (`P8-AUTH-1`..`P8-AUTH-4`)** that reuse EdenOS's existing `OpenSSL 3.5.10 LTS`, `SQLite 3`, `NSJSONSerialization`, `libxpc`, `OpenPAM`/`authd`/`SecurityAgent`, `WPE WebKit`/`WKWebView`, and `LSURLSchemes`/`appleeventsd` with zero duplicate daemons or vendored libraries.

---

## 1. Current EdenOS Codebase & Dependency Audit (`file:line` Inventory)

### 1.1 Target Frameworks Inventory

Inspection of `Frameworks/` (48 directories) and `Frameworks/Makefile:9-30` confirms that all five target frameworks are currently **absent**:

| Framework | In-Tree Status | Existing References |
| :--- | :--- | :--- |
| `AuthenticationServices.framework` | **Missing** | None in `Frameworks/`, `Libraries/`, `Services/`, `CoreServices/`. |
| `LocalAuthentication.framework` | **Missing** | Tentatively listed as an ABI stub bucket in `Docs/fleet/ROADMAP.md:421` (`P8-APP-6`). Superseded by `P8-AUTH-1`. |
| `LocalAuthenticationEmbeddedUI.framework` | **Missing** | None. |
| `CryptoTokenKit.framework` | **Missing** | None. |
| `PCSC.framework` | **Missing** | None. |

### 1.2 Cross-Stage `ROADMAP.md` Dependency Mapping

The five frameworks build directly on four already-specified Phase 8 stages in `Docs/fleet/ROADMAP.md` (note exact stage numbers in `ROADMAP.md`):

- **Stage 6 — Real `WebKit.framework` (`WKWebView`) (`Docs/fleet/ROADMAP.md:357-362`):**
  - `P8-WEB-1..3` (`Frameworks/WebKit/**`, `Libraries/WebKitEngine/**`) provides `WKWebView`, `WKHTTPCookieStore`, `WKWebsiteDataStore` (including `.nonPersistentDataStore` for ephemeral sessions), `WKURLSchemeHandler`, and `WKNavigationDelegate` backed by `WPE WebKit 2.54+` + `WPEPlatform-Eden` `2x` Retina `IOSurface` compositing. `ASWebAuthenticationSession` reuses this directly for embedded OAuth2 sheets.
- **Stage 8 — Unified Networking & `Security.framework` (`Docs/fleet/ROADMAP.md:369-371`):**
  - `P8-NET-1` (`tools/build-net-crypto-upstream.sh:1-29`, `Frameworks/Security/**`, `Services/securityd/**`) stages shared **OpenSSL 3.5.10 LTS** (`Apache-2.0`: `/usr/lib/libcrypto.3.dylib`, `/usr/lib/libssl.3.dylib`) dual-arch and replaces plaintext Keychain storage with encrypted `securityd` over `contrib/sqlite3/sqlite3.c` (`AES-256-GCM`/`PBKDF2`).
- **Stage 15 — Multi-Process App Compatibility & XPC (`Docs/fleet/ROADMAP.md:414-421`):**
  - `P8-APP-2` (`Libraries/Libsystem/libxpc/**`, `BSD/sbin/launchd/b14xpc.c`, `Frameworks/Foundation/{NSXPCConnection.m,NSXPCListener.m}`) delivers out-of-band Mach port descriptors (`XPC_TYPE_ENDPOINT`/`MACH_SEND`), `NSXPCListener`/`NSXPCConnection` proxy marshaling, and `.xpc` service discovery/spawning. Required by `coreauthd`, `ctkd`, and `ASCredentialProviderExtension` / `TKTokenDriver` `.appex` hosts.
  - `P8-APP-6` (`Docs/fleet/ROADMAP.md:421`) currently includes `Frameworks/LocalAuthentication/**` in its 7-framework stub bucket; once `P8-AUTH-1` is promoted, `LocalAuthentication` should be removed from `P8-APP-6` (and `P8-APP-6` can link real `LocalAuthentication.framework`).
- **Stage 16 — Multi-User Auth (`OpenPAM`/`opendirectoryd`/`authd`/`SecurityAgent`) & OpenSSH (`Docs/fleet/ROADMAP.md:422-429`):**
  - `P8-SEC-1` (`ROADMAP.md:424`): `OpenPAM` (`BSD-3-Clause` `/usr/lib/libpam.2.dylib`) + `opendirectoryd` (`Argon2id`/`PBKDF2-SHA512`).
  - `P8-SEC-3` (`ROADMAP.md:426`): `Services/authd/**`, `CoreServices/SecurityAgent/**`, `Frameworks/Security/eden/SecEdenAuthorization.c` — provides the Harmony `SecurityAgent.app` modal PAM password elevation sheet and 256-bit `AuthorizationExternalForm`. `coreauthd` delegates device-owner password verification to `OpenPAM` + `SecurityAgent.app` (zero duplicate password UI or auth daemon).
  - `P8-SEC-6` (`ROADMAP.md:429`): `tools/build-openssh.sh` retargets OpenSSH 9.9p2 to shared `OpenSSL 3.5` + `OpenPAM` + `libbsm`. `P8-AUTH-4` enables `ENABLE_PKCS11` and `ENABLE_SK_INTERNAL` (`libfido2`) against this build.
- **Stage 25 — Inter-App Automation & URL-Scheme Deep-Linking (`Docs/fleet/ROADMAP.md:482-486`):**
  - `P8-AUTO-1` (`ROADMAP.md:484`): `Frameworks/CoreServices/LaunchServices/LSURLSchemes.{h,c}`, `Services/appleeventsd/**`, `Frameworks/AppKit/NSApplication+AppleEvents.m` — provides `LSCopy/SetDefaultHandlerForURLScheme`, `LSOpenURLsWithRole`, and `kAEGetURL` routing. Used by `ASWebAuthenticationSession` when handing off to the user's default external browser and capturing custom-scheme callbacks.

### 1.3 `Security.framework` & `securityd` Audit (`SecAccessControl` Gap)

- **What already exists:**
  - `Frameworks/Security/eden/Security.h:320-341` defines `SecAccessControlCreateFlags` (`kSecAccessControlUserPresence = 1<<0`, `BiometryAny = 1<<1`, `BiometryCurrentSet = 1<<3`, `DevicePasscode = 1<<4`, `Companion = 1<<5`, `Or = 1<<14`, `And = 1<<15`, `PrivateKeyUsage = 1<<30`, `ApplicationPassword = 1<<31`) and `SecAccessControlCreateWithFlags`.
  - `Frameworks/Security/eden/SecEdenTrust.c:108,148,163,2460-2645` implements `SecAccessControlRef` as a proper CFType (`accesscontrol_new`, protection-class validation, conflicting-flag validation at `SecEdenTrust.c:2491-2493`, constraint getters/setters, and `SecAccessControlCopyData`/`CreateFromData` serialization).
  - `Frameworks/Security/eden/SecEdenStubs.c:674-679` and `Security.h:939` export `kSecUseAuthenticationContext` (`CFSTR("u_AuthCtx")`), `kSecUseAuthenticationUI` (`u_AuthUI`), `kSecUseAuthenticationUIAllow` (`u_AuthUIA`), `kSecUseAuthenticationUIFail` (`u_AuthUIF`), and `kSecUseAuthenticationUISkip` (`u_AuthUIS`).
  - `Services/securityd/securityd_proto.h:7-29` defines the `EDSD` v1 UNIX-socket RPC protocol (`SECD_OP_PING`..`SECD_OP_REPLACE_ALL`) over `~/Library/Keychains/.securityd.sock` (`Frameworks/Security/eden/SecEdenKeychain.c:175`).
- **Concrete gaps:**
  1. **`SecEdenKeychain.c:606` (`is_match_opt_key`)** and **`SecEdenKeychain.c:1112`** strip `kSecUseAuthenticationContext`, `kSecUseAuthenticationUI*`, and `kSecAttrAccessControl` without enforcing them. Items created with `kSecAttrAccessControl` (e.g., `kSecAccessControlUserPresence` or `kSecAccessControlDevicePasscode`) are currently returned by `SecItemCopyMatching` without consulting `LAContext` or `coreauthd`.
  2. **`Services/securityd/securityd_proto.h:10-21`** has no opcode or wire field to pass an `LAContext` `externalizedContext` token or persist serialized `SecAccessControlCopyData()` ACL blobs per Keychain row.
  3. **`Security.framework`** has no `TKToken` bridge yet (`SecKeyCreateSignature` / `SecItemCopyMatching` with `kSecAttrTokenID` do not yet dispatch to `ctkd` / `TKTokenSession`).

### 1.4 Kernel USB HID & USB CCID Transport Audit (`arm64` + `amd64`)

Both `arm64` and `amd64` build `IOHIDFamily`, `EdenVirtIOHID`, `EdenXHCIPort`, and `IOUSBFamily` (`Kernel/Extensions/Makefile:10-11,18-19`). Deep inspection reveals **three specific kernel/IOKit transport gaps** that must be closed for real hardware FIDO2 keys and USB CCID smart-card readers:

1. **Missing Interrupt-OUT Pipe Support in `EdenXHCIPort` (Blocks USB FIDO2 / CTAP2):**
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.cpp:56` explicitly fails Interrupt-OUT pipe creation:
     `return kIOReturnUnsupported; /* no interrupt-OUT support in the UIM */`
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.h:225,302-303` only tracks `InterruptInEndpoint fIntrIn[64][16]` and `configureInterruptInEndpoint()`.
   - FIDO2 / CTAP2 (`CTAPHID`, USB HID Usage Page `0xF1D0`, Usage `0x01`) communicates via 64-byte framed packets over **Interrupt-IN + Interrupt-OUT** endpoints (most YubiKey 5 / SoloKey / Nitrokey devices require Interrupt-OUT).
2. **Transfer Ring Aliasing Between Bulk-IN and Interrupt-IN (Blocks USB CCID Readers):**
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.cpp:1475-1525,1664-1740` and `EdenXHCIUSBBus.cpp:43-50,110-138` already implement `configureBulkEndpoints()` and `bulkTransfer()` (used by USB Mass Storage `bInterfaceClass == 0x08` at `EdenXHCIPort.cpp:2099-2160`).
   - However, `EdenXHCIPort.cpp:1542` notes: `/* A keyboard slot has no bulk endpoints, so reuse the bulk-IN ring fields */` and overwrites `sr.bulkInRing` inside `configureInterruptInEndpoint()`!
   - A standard USB CCID smart-card reader (`bInterfaceClass == 0x0B`, `bInterfaceSubClass == 0x00`, `bInterfaceProtocol == 0x00`) uses **Bulk-IN + Bulk-OUT + Interrupt-IN (card insert/remove slot-change notifications)** concurrently on the same USB slot. Opening all three endpoints today corrupts `sr.bulkInRing`.
   - **Fix:** Replace per-slot `bulkInRing`/`bulkOutRing` aliasing with a clean per-endpoint DCI table (`fEpRings[64][32]`) in `EdenXHCIPort`, add `configureInterruptOutEndpoint()` / `interruptOutTransfer()`, and support `UIMCreateInterruptTransfer` for both `kUSBIn` and `kUSBOut` in `EdenXHCIUSBBus.cpp`.
3. **Raw Generic HID (`0xF1D0`) & Userspace USB Interface Plumbing:**
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIHID.cpp:11-12,346-492` matches all `bInterfaceClass == 3` interfaces, parses the HID Report Descriptor, and only publishes `EdenXHCIKeyboardService` or `EdenXHCIPointingService` (`kHIDPage_GenericDesktop`). Any HID interface with `UsagePage == 0xF1D0` (FIDO Alliance) is silently ignored.
   - Upstream Apple OSS `Kernel/IOKitUser/hid.subproj/IOHIDManager.cpp` and `Kernel/Extensions/IOUSBFamily/src/IOUSBInterfaceUserClient.h` are **already in-tree**, and `Frameworks/IOKit/usb/` already provides `IOUSBLib.h` / `USBSpec.h`.
   - **Fix:** In `EdenXHCIHID.cpp`, publish a generic `IOHIDDevice` nub (with `kIOHIDPrimaryUsagePageKey = 0xF1D0`, `kIOHIDPrimaryUsageKey = 0x01`, `kIOHIDMaxInputReportSizeKey = 64`, `kIOHIDMaxOutputReportSizeKey = 64`) for non-keyboard/pointer HID interfaces and expose `IOHIDLibUserClient` report read/write so `IOHIDManager` / `IOHIDDeviceSetReport` / `IOHIDDeviceRegisterInputReportCallback` work identically to macOS (allowing `libfido2`'s native macOS `hid_osx.c` backend to run unmodified!). For USB CCID (`bInterfaceClass == 0x0B`), ensure `EdenXHCIPort` does not swallow class `0x0B` so `IOUSBCompositeDriver` publishes `IOUSBInterface` + `IOUSBInterfaceUserClient` for userspace `ctkd`.

### 1.5 Existing In-Tree Libraries (Zero Duplicate Vendoring Audit)

| Capability | In-Tree Source | License | Reuse Strategy |
| :--- | :--- | :--- | :--- |
| Symmetric/Asymmetric Crypto, X.509, SHA-256, ECDSA/Ed25519/RSA, HKDF, PBKDF2, Argon2id | `tools/build-net-crypto-upstream.sh:5,25` → OpenSSL 3.5.10 LTS (`/usr/lib/libcrypto.3.dylib`) | `Apache-2.0` | Link directly from `libfido2`, `AuthenticationServices`, `CryptoTokenKit`, `ctkd`, `coreauthd`. **Zero second crypto lib.** |
| Encrypted Persistence | `contrib/sqlite3/sqlite3.c` + `Services/securityd/` | Public Domain / `MPL-2.0` | Store platform passkeys & `TKToken` metadata in `securityd` Keychain (`kSecClassKey` / `kSecClassGenericPassword`). |
| JSON (`clientDataJSON`, JWK, `.appex` plists) | `Frameworks/Foundation/NSJSONSerialization.m` | `MPL-2.0` / `MIT` | Reuse Foundation `NSJSONSerialization` + `NSData` base64url helper. **Zero extra JSON lib.** |
| Compression | `Libraries/zlib/` | `Zlib` | Link directly from `libfido2`. |
| IPC / Service Lifecycle | `Libraries/Libsystem/libxpc/` + `NSXPCConnection.m` (`P8-APP-2`) | `APSL-2.0` / `MPL-2.0` | Use for `coreauthd` and `ctkd` Mach/XPC services. |
| CBOR (RFC 8949) | **Not in tree** | — | Vendor `PJK/libcbor` (`v0.14.1+`, `MIT`) as `/usr/lib/libcbor.0.14.dylib`. |
| FIDO2 / CTAP2 | **Not in tree** | — | Vendor `Yubico/libfido2` (`v1.17.0`, `BSD-2-Clause`) as `/usr/lib/libfido2.1.dylib`. |

---

## 2. Host macOS SDK `.tbd` & Closed-Source Architecture Analysis

Direct inspection of `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/System/Library/Frameworks/` yields the exact binary compatibility contract:

### 2.1 Framework Metadata, Versions, & Exported Surfaces

| Framework | Install Name | `current-version` | `compat-version` | `swift-abi` | ObjC Classes | C Symbols | Public Headers |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `AuthenticationServices` | `/System/Library/Frameworks/AuthenticationServices.framework/Versions/A/AuthenticationServices` | `622.1.22` | `1.0.0` (default) | `7` | 135 | Swift + ObjC error domains & constants | 100 |
| `LocalAuthentication` | `/System/Library/Frameworks/LocalAuthentication.framework/Versions/A/LocalAuthentication` | `2005.0.61` | `1.0.0` (default) | `7` | 57 | 22 (`_LAErrorDomain`, `_LACopyExternalizedContext`, `_LATouchIDAuthenticationMaximumAllowableReuseDuration`, ...) | 22 |
| `LocalAuthenticationEmbeddedUI` | `/System/Library/Frameworks/LocalAuthenticationEmbeddedUI.framework/Versions/A/LocalAuthenticationEmbeddedUI` | `2005.0.61` | `1.0.0` (default) | — | 4 (`LAAuthenticationView`, `LAAuthenticationSheetController`, `LAAuthenticationSheetControllerPAMConfiguration`, `LAContextUITrampoline`) | 8 (`_LAAuthenticationMechanism*`) | 4 |
| `CryptoTokenKit` | `/System/Library/Frameworks/CryptoTokenKit.framework/Versions/A/CryptoTokenKit` | `805.0.21` | `0` | `7` | 57 | 44 (`_TKErrorDomain`, `_TKClientTokenServerPortName`, `_TKSlotTypeSmartCard`, ...) | 14 |
| `PCSC` | `/System/Library/Frameworks/PCSC.framework/Versions/A/PCSC` | `805.0.21` | `0` | — | 0 | 70 (`_SCard*` PC/SC + legacy `_MSC*` MuscleCard) | 6 |

- **No umbrella sub-framework re-exports** are used across these five `.tbd` files; each is a standalone top-level framework in `/System/Library/Frameworks/`.
- **Critical ABI detail:** `PCSC.framework` shares the exact same `current-version: 805.0.21` and `compatibility-version: 0` as `CryptoTokenKit.framework`, confirming that macOS implements `PCSC.framework` directly as a thin client over `CryptoTokenKit` / `ctkd` (not a separate `pcscd` daemon).

### 2.2 End-to-End `ASWebAuthenticationSession` Architecture

From `ASWebAuthenticationSession.h:18-123` and `ASWebAuthenticationSessionCallback.h:11-29`:

- **Initialization:** Supports both legacy `initWithURL:callbackURLScheme:completionHandler:` and modern macOS 14.4+ `initWithURL:callback:completionHandler:` (`ASWebAuthenticationSessionCallback` supporting `callbackWithCustomScheme:` and `callbackWithHTTPSHost:path:`).
- **Presentation Context:** Caller sets `presentationContextProvider` (`ASWebAuthenticationPresentationContextProviding`), returning an `ASPresentationAnchor` (`NSWindow *` on macOS). Missing provider returns `ASWebAuthenticationSessionErrorCodePresentationContextNotProvided = 2`; invalid/non-window anchor returns `ASWebAuthenticationSessionErrorCodePresentationContextInvalid = 3`.
- **Cookie Jar Isolation (`prefersEphemeralWebBrowserSession`):**
  - When `YES`: creates an isolated `WKWebsiteDataStore.nonPersistentDataStore` inside an embedded Harmony `WKWebView` sheet attached to the presentation anchor window (zero shared cookies/cache, wiped on dismiss).
  - When `NO` (default): uses either (a) a shared persistent `WKWebsiteDataStore` owned by the system auth-broker helper (`ASWebAuthenticationSession` Harmony sheet, matching macOS's shared Safari-cookie behavior for SSO across apps) OR (b) handoff to the user's registered default browser via `P8-AUTO-1` (`LSOpenURLsWithRole` + temporary scheme listener in `appleeventsd`) if the user opts into "Open in Default Browser" from the sheet toolbar.
- **Callback Interception & Cancellation:**
  - Embedded `WKWebView` intercepts `webView:decidePolicyForNavigationAction:decisionHandler:` on every redirect. As soon as `navigationAction.request.URL` matches the registered `ASWebAuthenticationSessionCallback` (custom scheme or HTTPS host+path), the session cancels the navigation, closes the sheet, and invokes `completionHandler(callbackURL, nil)` on the main queue.
  - User pressing `Esc`, clicking Cancel, or app calling `-[ASWebAuthenticationSession cancel]` closes the sheet and invokes `completionHandler(nil, NSError(ASWebAuthenticationSessionErrorDomain, ASWebAuthenticationSessionErrorCodeCanceledLogin = 1))`.
  - `start` is strictly one-shot (`ASWebAuthenticationSession.h:95`): a second call on the same instance returns `NO`.
- **Harmony Visual Standard:** The embedded auth sheet uses shared AppKit + SkyLight semantic tokens (`NSAppearance` Light/Dark), displays the verified TLS host/origin pill + lock icon + Cancel/Reload/Open-in-Browser toolbar controls, and keeps **backdrop blur OFF by default** (opt-in via System Settings).

### 2.3 `LAContext` + `coreauthd` + Keychain `SecAccessControl` Interaction

From `LAContext.h:15-367`, `LAError.h:12-80`, `LAPublicDefines.h:12-66`, and `LAAuthenticationView.h:22-63`:

- **Policy Evaluation Matrix (Hardware-Graceful Fallback):**
  - `LAPolicyDeviceOwnerAuthenticationWithBiometrics` (`1`) and `LAPolicyDeviceOwnerAuthenticationWithBiometricsOrWatch` (`4`) / `WithCompanion` (`3`): On VMs or bare-metal machines without enrolled Touch ID/biometric hardware, `canEvaluatePolicy:error:` returns `NO` with `LAErrorDomain` (`"com.apple.LocalAuthentication"`), `LAErrorBiometryNotAvailable = -6` (and `biometryType == LABiometryTypeNone = 0`, `LAErrorCompanionNotAvailable = -11` for Watch/Companion-only). If a future USB fingerprint sensor (`libfprint` / HID biometric) is present and enrolled, `biometryType` reports `LABiometryTypeTouchID` (`1`).
  - `LAPolicyDeviceOwnerAuthentication` (`2`): Always evaluates cleanly on EdenOS (`canEvaluatePolicy:` returns `YES` for any user with a PAM password). `evaluatePolicy:localizedReason:reply:` sends an XPC request to `coreauthd` (`com.apple.CoreAuthentication.daemon`), which checks the `touchIDAuthenticationAllowableReuseDuration` window (capped at `LATouchIDAuthenticationMaximumAllowableReuseDuration = 300.0` seconds) and, if unauthenticated, invokes `SecurityAgent.app` (`P8-SEC-3`) with `localizedReason` + caller app icon/name to verify the user's password via `OpenPAM` (`pam_opendirectory`).
  - Cancellation maps deterministically: user Cancel → `LAErrorUserCancel (-2)`, app `-[LAContext invalidate]` → `LAErrorAppCancel (-9)`, invalid/already-invalidated context → `LAErrorInvalidContext (-10)`, `interactionNotAllowed = YES` when UI is required → `LAErrorNotInteractive (-1004)`, wrong password after max retries → `LAErrorAuthenticationFailed (-1)`.
- **`externalizedContext` & Keychain `SecAccessControl` Wire Protocol:**
  - Each `LAContext` holds a 32-byte cryptographically random token (`externalizedContext`, also exposed via C symbol `LACopyExternalizedContext`) registered in `coreauthd` and bound to `(caller_euid, caller_pid, granted_policies, evaluated_at, reuse_deadline, acl_constraints)`.
  - When an app calls `SecItemCopyMatching` / `SecItemUpdate` / `SecKeyCreateSignature` passing `kSecUseAuthenticationContext: laContext` on an item protected by `SecAccessControlRef`:
    1. `SecEdenKeychain.c` extracts `[laContext externalizedContext]` (via weak-linked `LACopyExternalizedContext` to avoid circular framework linkage) and forwards it to `securityd` in a new `SECD_OP_AUTH_ITEM` / header extension.
    2. `securityd` verifies the token with `coreauthd` over XPC (checking `euid`, validity, and that satisfied policies cover the item's `SecAccessControlCreateFlags`: `UserPresence`, `DevicePasscode`, `BiometryAny`, `ApplicationPassword`).
    3. If the caller omitted `kSecUseAuthenticationContext` and `kSecUseAuthenticationUI` is not `kSecUseAuthenticationUIFail`/`kSecUseAuthenticationUISkip`, `Security.framework` creates an ephemeral `LAContext`, evaluates `evaluateAccessControl:operation:localizedReason:reply:`, and retries the `securityd` request; if `kSecUseAuthenticationUIFail` is set, `securityd` returns `errSecInteractionNotAllowed (-25308)`.
- **`LAAuthenticationView` (`LocalAuthenticationEmbeddedUI.framework`):**
  - Embeds an inline Harmony password/auth field directly inside an `NSView` bound to an `LAContext` (`initWithContext:controlSize:`). When `evaluatePolicy:` is called on that context, `coreauthd` routes the prompt to the embedded `LAAuthenticationView` instead of spawning a modal `SecurityAgent` sheet.

### 2.4 WebAuthn / Passkeys (`CTAP2` / `FIDO2`) & `CryptoTokenKit` Architecture

- **WebAuthn / Passkeys (`ASAuthorizationController`):**
  - **Platform Passkeys (`ASAuthorizationPlatformPublicKeyCredentialProvider`):**
    - Generates an ECDSA P-256 (`COSE alg = -7`, ES256) or Ed25519 (`COSE alg = -8`, EdDSA) keypair via OpenSSL 3.5, stored in EdenOS `securityd` Keychain under a dedicated access group (`com.edenos.passkeys`) protected by `SecAccessControlCreateWithFlags(..., kSecAttrAccessibleWhenUnlockedThisDeviceOnly, kSecAccessControlUserPresence, ...)`.
    - Constructs standard W3C WebAuthn Level 2/3 payloads:
      - `clientDataJSON` (via `NSJSONSerialization`): `{"type":"webauthn.create"|"webauthn.get","challenge":"<base64url>","origin":"https://<rpID>","crossOrigin":false}`.
      - `authenticatorData`: `SHA256(rpId)` (32B) || `flags` (1B: `UP=0x01`, `UV=0x04`, `BE=0x08`, `BS=0x10`, `AT=0x40`) || `signCount` (4B BE) || attestedCredentialData (`aaguid` 16B + `credIdLen` 2B + `credId` + COSE_Key CBOR via `libcbor`).
      - `attestationObject`: CBOR map `{"fmt":"none","attStmt":{},"authData":<bytes>}` encoded via `libcbor`.
      - Assertion signature: `Sign(privateKey, authenticatorData || SHA256(clientDataJSON))` (DER-encoded ECDSA for ES256, raw 64B for Ed25519).
    - Requires `LAContext` user verification (`LAPolicyDeviceOwnerAuthentication`) before signing or creating a credential, surfaced via a native Harmony Passkey consent sheet.
  - **Roaming Security Keys (`ASAuthorizationSecurityKeyPublicKeyCredentialProvider`):**
    - Delegates directly to `Yubico/libfido2` over EdenOS's `IOHIDManager` USB HID transport (or virtual loopback FIDO2 transport in CI).
    - Supports `fido_dev_make_cred()` (registration) and `fido_dev_get_assert()` (assertion), PIN entry (`CTAP2_ERR_PIN_REQUIRED` → Harmony PIN prompt), `credProtect`, `hmac-secret`/`PRF`, `largeBlob`, and ES256/EdDSA/RS256 (`COSE -7, -8, -257`).
  - **Third-Party Credential Providers (`ASCredentialIdentityStore` / `.appex`):**
    - Discovers installed `NSExtensionPointIdentifier == com.apple.authentication-services-credential-provider-ui` (and `account-authentication-modification-ui`) `.appex` bundles inside `/Applications/*.app/Contents/PlugIns/` and `~/Applications/*.app/Contents/PlugIns/`, launches them via `P8-APP-2` `NSXPCConnection`, and lets users enable/disable providers in System Settings.
- **`CryptoTokenKit.framework` + `ctkd` + `PCSC.framework`:**
  - `ctkd` (`Services/ctkd/`, launched by `launchd` at `com.apple.ctkd`) owns:
    1. **Slot Registry (`TKSmartCardSlotManager`):** Manages USB CCID readers (via native `MPL-2.0` USB-CCID transport over `IOUSBInterfaceUserClient`) and virtual test slots (`EDEN_CTK_VIRTUAL_CARD_SOCK` for CI). Handles ATR parsing (`TKSmartCardATR`), T=0/T=1 protocol negotiation, `beginSessionWithReply:` exclusive locks, `transmitRequest:reply:` raw APDUs, `sendIns:p1:p2:data:le:reply:` ISO-7816-4 short & extended-length APDUs + `61xx`/`6Cxx` automatic chaining.
    2. **Token Driver Host (`TKTokenDriver` / `TKToken` / `TKTokenSession`):** Hosts both built-in `MPL-2.0` PIV (NIST SP 800-73-4: AID `A0 00 00 03 08 00 00 10 00 01 00`, slots `9A`/`9C`/`9D`/`9E`) & OpenPGP card drivers and third-party `.appex` `com.apple.ctk-tokens` extensions.
    3. **Keychain Identity Bridge:** Publishes `TKTokenKeychainCertificate` and `TKTokenKeychainKey` objects into `Security.framework` (`SecItemCopyMatching` with `kSecAttrTokenID`, `SecKeyCreateSignature` → XPC to `ctkd` → `TKTokenSession` → APDU `GENERAL AUTHENTICATE` on the smart card).
    4. **Legacy `PCSC.framework` (`winscard.h`):** Implements `SCardEstablishContext`, `SCardReleaseContext`, `SCardListReaders`, `SCardConnect`, `SCardDisconnect`, `SCardBeginTransaction`, `SCardEndTransaction`, `SCardTransmit`, `SCardStatus`, `SCardGetStatusChange`, `SCardControl`, `SCardCancel`, `SCardIsValidContext` as a thin XPC client of `ctkd`'s slot registry — identical to macOS 10.10+, with zero duplicate `pcscd` daemon.

### 2.5 FREEDOM Policy Alignment (Non-Negotiable)

EdenOS preserves **real cryptographic and UNIX UID security** while eliminating every Apple ecosystem lock-in:

| macOS Lockdown Mechanism | EdenOS FREEDOM Behavior | Real Security Preserved |
| :--- | :--- | :--- |
| Apple Developer ID / Associated Domains (`apple-app-site-association` server check + `com.apple.developer.associated-domains` entitlement) blocking Passkeys & HTTPS `ASWebAuthenticationSession` callbacks | **Zero Apple server or entitlement gatekeeping.** Verify WebAuthn RP ID against actual HTTPS origin (effective TLD+1 suffix match) or `localhost` / user-approved RP in the Harmony consent sheet. | Full WebAuthn origin/RP-ID cryptographic binding (`SHA256(rpId)` in `authenticatorData`), TLS 1.3 cert verification via OpenSSL 3.5 + Mozilla `cacert.pem`, anti-phishing origin display. |
| Code-signing / App Store / entitlement denials for third-party `ASCredentialProviderExtension` & `TKTokenDriver` `.appex` plugins | **Zero code-signing or notarization blocks.** Any `.appex` in `/Applications` or `~/Applications` with a valid `Info.plist` extension point is discoverable and user-togglable. | Explicit user opt-in in Settings, process isolation per `.appex`, normal UNIX UID permissions (`xpc_connection_get_euid()`). |
| Mandatory Apple Secure Enclave (SEP) attestation / iCloud Keychain sync lock-in for Passkeys | Local encrypted `securityd` Keychain (`AES-256-GCM`) with user-owned export/backup (`ASImportableItem` / standard FIDO Credential Exchange format). | `LAContext` PAM/biometric user verification before every assertion, hardware FIDO2 keys for hardware-bound credentials. |
| TCC prompts blocking the machine owner from using `IOHIDManager` / USB FIDO2 / Smart Cards | **Zero TCC nags.** Normal UNIX group/device permissions for the active console user (`UID >= 501`). | Per-UID session isolation in `coreauthd`, `securityd`, and `ctkd`; cross-UID `externalizedContext` tokens are strictly rejected. |

---

## 3. Permissive Upstream-First Evaluation (STRICTLY ZERO GPL / AGPL)

Every upstream candidate was verified for exact license, active release status, and dual-arch (`arm64` + `amd64`, `-mno-avx -mno-avx2` TCG-safe) cross-compilation compatibility:

| Component | Recommended Upstream | Version | License | Role in EdenOS | Alternatives Evaluated & Verdict |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **CBOR (RFC 8949)** | [`PJK/libcbor`](https://github.com/PJK/libcbor) | `0.14.1` (or `0.15.1`) | **`MIT`** | CBOR encode/decode for WebAuthn attestation, COSE keys, and `libfido2`. Pure C99, zero deps, builds cleanly on `arm64`+`amd64`. | Hand-rolled CBOR (**REJECT** — violates upstream-first). |
| **FIDO2 / CTAP2** | [`Yubico/libfido2`](https://github.com/Yubico/libfido2) | `1.17.0` | **`BSD-2-Clause`** | USB HID CTAP1/CTAP2.0/2.1, PIN, resident keys, `hmac-secret`/PRF, `largeBlob`, OpenSSH `ed25519-sk`. Links in-tree `OpenSSL 3.5.10` + `libcbor` + `zlib` + native macOS `IOHIDManager` (`hid_osx.c`). | `mozilla/authenticator-rs` (`MPL-2.0`, Rust): **REJECT** for core OS — adds Rust/Cargo cross-compile dependency and cannot be linked directly by C OpenSSH `ssh-sk-helper`. |
| **USB HID Abstraction** | Native EdenOS `IOHIDManager` (`Kernel/IOKitUser/hid.subproj/IOHIDManager.cpp`) | In-tree | **`APSL-2.0`** | Direct backend for `libfido2`'s `src/hid_osx.c` (plus optional `libusb/hidapi` `0.15.0` under `BSD-3-Clause` if needed by third-party apps). | `libusb` (`LGPL-2.1`) — unnecessary for HID since `IOHIDManager` is native Darwin ABI. |
| **PC/SC (`PCSC.framework`)** | Native `MPL-2.0` thin XPC shim over `ctkd` (matching macOS 10.10+) | Native | **`MPL-2.0`** | Implements `winscard.h` (`SCard*`) over `ctkd` slot registry; zero duplicate daemon, 100% permissive. | `LudovicRousseau/PCSC` (`pcsc-lite` `2.5.5`): `pcscd`/`libpcsclite` are `BSD-3-Clause`, **WARNING: `pcsc-spy`/`libpcscspy` are `GPL-3.0-or-later`** (must never be imported). Even `BSD-3-Clause` `pcscd` would duplicate `ctkd` and fight over USB CCID interfaces — **REJECT** running `pcscd` alongside `ctkd`; optionally reference only `BSD-3-Clause` header constants (`pcsclite.h`/`winscard.h`). |
| **USB CCID Transport** | Native `MPL-2.0` USB-CCID Rev 1.1 transport inside `ctkd` over `IOUSBInterfaceUserClient` | Native (~400 LoC) | **`MPL-2.0`** | Standard USB CCID bulk-IN/OUT framing (`PC_to_RDR_IccPowerOn`, `IccPowerOff`, `XfrBlock`, `GetSlotStatus`, `RDR_to_PC_DataBlock`, `SlotStatus`, T=0/T=1 TPDU/APDU) directly over EdenOS `IOUSBInterface`. Zero LGPL in core OS! | `LudovicRousseau/CCID` (`1.5.x`/`1.8.x`) is **`LGPL-2.1`** and depends on `libusb` (**`LGPL-2.1`**). **DEFER/OPTIONAL ONLY:** If exotic non-standard readers ever require `ifd-ccid`, it may only be loaded as an optional out-of-tree dynamic `IFDHandler` `.bundle` (`LGPL-2.1` dynamic boundary), never statically linked into `ctkd`. |
| **PIV / OpenPGP Smart-Card Driver** | Native `MPL-2.0` `TKSmartCardTokenDriver` (NIST SP 800-73-4 PIV + OpenPGP v3.4) over OpenSSL 3.5 | Native (~700 LoC) | **`MPL-2.0`** | Covers YubiKey PIV (`9A`/`9C`/`9D`/`9E`), CAC/PIV, and OpenPGP cards for `CryptoTokenKit`, Keychain, and OpenSSH `ssh-keygen -D` (via thin `MPL-2.0` PKCS#11 bridge `/usr/lib/eden-ctk-pkcs11.dylib` → `ctkd`). | `OpenSC/OpenSC` is **`LGPL-2.1`**: **DO NOT vendor into core OS** (users remain free to install OpenSC via Homebrew and load `opensc-pkcs11.dylib` dynamically with `ssh -I` / `ssh-keygen -D`). |
| **OAuth2 Browser Sheet** | In-tree `WPE WebKit` / `WKWebView` (`P8-WEB-3`) + `LSURLSchemes` (`P8-AUTO-1`) + Harmony `NSWindow` | In-tree | **`BSD-2`/`LGPL-2.1` dyn / `MPL-2.0`** | Zero new browser engine; reuses `WKWebView` + `WKWebsiteDataStore` + `appleeventsd`. | Custom HTTP/HTML view (**REJECT**). |
| **`coreauthd` Auth Backend** | In-tree `OpenPAM` (`P8-SEC-1`) + `SecurityAgent.app` (`P8-SEC-3`) + `libxpc` (`P8-APP-2`) + `securityd` (`P8-NET-1`) | In-tree | **`BSD-3`/`MPL-2.0`** | Zero duplicate auth daemon or password prompt. | Standalone auth stack (**REJECT**). |

**Dual-Arch Build Hygiene (`arm64` + `amd64`):**
- Both `libcbor` and `libfido2` build via CMake cross-toolchains (`-DCMAKE_OSX_ARCHITECTURES=arm64` / `x86_64`) with `-march=x86-64 -mno-avx -mno-avx2` on `amd64` so QEMU TCG executes cleanly with zero `SIGILL`.
- `libfido2` CMake flags: `-DBUILD_EXAMPLES=OFF -DBUILD_MANPAGES=OFF -DBUILD_TOOLS=OFF -DNFC_LINUX=OFF -DUSE_HIDAPI=OFF -DUSE_PCSC=OFF -DUSE_WINHELLO=OFF -DBUILD_SHARED_LIBS=ON -DBUILD_STATIC_LIBS=OFF`.

---

## 4. Concrete Staged Work Packages & Dual-Arch Verification Gates

All four work packages are **strictly file-disjoint** from each other and from Stage 6 (`P8-WEB-*`), Stage 8 (`P8-NET-*`), Stage 15 (`P8-APP-*`), Stage 16 (`P8-SEC-*`), and Stage 25 (`P8-AUTO-*`).

> **Note for `Frameworks/Security` & `Services/securityd`:** `P8-AUTH-1` extends `SecEdenKeychain.c` / `securityd` *only after* `P8-NET-1` has landed, via a dedicated `SecEdenAuthContext.c` helper + minimal opcode addition in `securityd_proto.h`, avoiding any concurrent edit conflict.
> **Note for `P8-APP-6`:** Director may remove `Frameworks/LocalAuthentication/**` from `P8-APP-6` once `P8-AUTH-1` is scheduled.

### `P8-AUTH-1` — `LocalAuthentication.framework`, `LocalAuthenticationEmbeddedUI.framework`, `coreauthd` & Keychain `SecAccessControl` Binding
- **Depends on:** `P8-NET-1`, `P8-APP-2`, `P8-SEC-1`, `P8-SEC-3` (parallel with `P8-AUTH-2`)
- **Owned Paths:**
  - `Frameworks/LocalAuthentication/**` (`LAContext`, `LAError`, `LAPublicDefines`, `LARight`, `LAEnvironment`, `LACopyExternalizedContext`, `Makefile`, `module.modulemap`)
  - `Frameworks/LocalAuthenticationEmbeddedUI/**` (`LAAuthenticationView`, `LAAuthenticationSheetController`, `Makefile`)
  - `Services/coreauthd/**` (XPC daemon `com.apple.CoreAuthentication.daemon`, token table, reuse timer, `OpenPAM` + `SecurityAgent.app` delegation, `launchd` plist)
  - `Frameworks/Security/eden/SecEdenAuthContext.c` + minimal hook in `Frameworks/Security/eden/SecEdenKeychain.c` & `Services/securityd/` (`SECD_OP_SET_ACL` / `externalizedContext` verification)
  - `tools/tests/HB-P8-AUTH-1-localauth-keychain-gate.sh`
- **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. `symaudit` verifies install names, `current-version: 2005.0.61`, and exported symbols against host `LocalAuthentication.tbd` & `LocalAuthenticationEmbeddedUI.tbd`.
  2. `canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics` returns `NO` with `LAErrorBiometryNotAvailable (-6)` and `biometryType == LABiometryTypeNone` on non-biometric VM; `LAPolicyDeviceOwnerAuthentication` returns `YES`.
  3. Non-interactive PAM test + `LAContext` evaluation mints a 32-byte `externalizedContext`; passing it via `kSecUseAuthenticationContext` unlocks a `kSecAccessControlUserPresence` Keychain item in `securityd`, while omitting it with `kSecUseAuthenticationUIFail` fails with `errSecInteractionNotAllowed (-25308)`, and cross-UID replay is rejected.
  4. `touchIDAuthenticationAllowableReuseDuration` caches verification within window and expires after `invalidate` (`LAErrorInvalidContext = -10`).
  5. `LAAuthenticationView` renders inline in a Harmony test window; **mandatory `>= 2`-pass `2x` Retina Light + Dark QMP PNG visual critique** against `/Users/ariya/eden-os/desktop-mockup.jpeg` (shared semantic tokens, backdrop blur OFF by default).

### `P8-AUTH-2` — Kernel xHCI Per-DCI Rings & Interrupt-OUT, Raw HID `0xF1D0` (`IOHIDManager`), `libcbor` + `libfido2` Dual-Arch Port
- **Depends on:** `P8-NET-1` (parallel with `P8-AUTH-1`)
- **Owned Paths:**
  - `Kernel/Extensions/EdenXHCIPort/{EdenXHCIPort.h,EdenXHCIPort.cpp,EdenXHCIUSBBus.h,EdenXHCIUSBBus.cpp,EdenXHCIHID.h,EdenXHCIHID.cpp}` (per-DCI `fEpRings[64][32]` removing `bulkInRing` aliasing, `configureInterruptOutEndpoint()` / `interruptOutTransfer()`, raw `IOHIDDevice` nub for `UsagePage == 0xF1D0`)
  - `Kernel/IOKitUser/hid.subproj/IOHIDManager.cpp` (wire `IOHIDDeviceSetReport` / input report callback to EdenOS `IOHIDLibUserClient`)
  - `contrib/libcbor/**` (`MIT` v0.14.1+), `contrib/libfido2/**` (`BSD-2-Clause` v1.17.0 + EdenOS virtual loopback transport for CI)
  - `tools/build-fido2-upstream.sh` (reproducible dual-arch builder, `-mno-avx -mno-avx2` on `amd64`)
  - `tools/tests/HB-P8-AUTH-2-fido2-hid-gate.sh`
- **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. Zero GPL/AGPL/LGPL license scan on `contrib/libcbor` & `contrib/libfido2`; `otool -L` confirms `libfido2.1.dylib` links only in-tree `libcrypto.3.dylib`, `libcbor.0.14.dylib`, `libz.1.dylib`, and `IOKit`/`CoreFoundation`.
  2. Kernel xHCI regression check: USB keyboard + mouse + mass-storage remain 100% functional on both `arm64` and `amd64` with per-DCI rings; QEMU virtual USB-HID FIDO2 device (`0xF1D0`) enumerates in `IOHIDManager` and exchanges 64-byte Interrupt-OUT/IN `CTAPHID_INIT` ping/pong packets.
  3. Virtual/loopback CTAP2 software authenticator harness runs full `fido_dev_make_cred()` + `fido_dev_get_assert()` (ES256 & EdDSA, resident key + PIN) and verifies signatures with OpenSSL 3.5 on both arches.

### `P8-AUTH-3` — `AuthenticationServices.framework` (`ASWebAuthenticationSession`, Passkeys, Security Keys, `.appex` Providers & Harmony Auth UI)
- **Depends on:** `P8-AUTH-1`, `P8-AUTH-2`, `P8-WEB-3`, `P8-AUTO-1`, `P8-HARM-4` (parallel with `P8-AUTH-4`)
- **Owned Paths:**
  - `Frameworks/AuthenticationServices/**` (`ASWebAuthenticationSession`, `ASWebAuthenticationSessionCallback`, `ASAuthorizationController`, `ASAuthorizationPlatformPublicKeyCredential*`, `ASAuthorizationSecurityKeyPublicKeyCredential*`, `ASAuthorizationPassword*`, `ASCredentialIdentityStore`, `ASCredentialProviderExtensionContext`, `ASAccountAuthenticationModification*`, Harmony OAuth2 & Passkey/PIN sheet controllers, `Makefile`, `module.modulemap`)
  - `tools/tests/HB-P8-AUTH-3-authservices-oauth-passkey-gate.sh`
- **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. `symaudit` verifies install name, `current-version: 622.1.22`, and core ObjC/Swift ABI exports against host `AuthenticationServices.tbd`.
  2. **Loopback OAuth2 Round-Trip:** Local test OIDC server on `127.0.0.1` triggers `ASWebAuthenticationSession` (both custom scheme `edenoauth://cb?code=XYZ` and HTTPS callback, ephemeral `YES` vs shared `NO` cookie jar verification, plus `cancel` → `ASWebAuthenticationSessionErrorCodeCanceledLogin = 1`).
  3. **Platform Passkey Round-Trip:** `ASAuthorizationPlatformPublicKeyCredentialProvider` creates an ES256 passkey in `securityd` Keychain (gated by `LAContext`), returns valid CBOR `attestationObject` + `clientDataJSON`, and completes an assertion verified by an independent OpenSSL 3.5 WebAuthn verifier — with **zero** Associated Domains / Developer ID entitlements (FREEDOM check).
  4. **Roaming FIDO2 Security Key Round-Trip:** `ASAuthorizationSecurityKeyPublicKeyCredentialProvider` completes registration + assertion against the `P8-AUTH-2` virtual CTAP2 authenticator.
  5. **Third-Party `.appex` Discovery:** Unsigned mock `ASCredentialProviderExtension` `.appex` registers in `ASCredentialIdentityStore` and responds over `NSXPCConnection`.
  6. **Mandatory `>= 2`-pass `2x` Retina Light + Dark QMP PNG visual critique** of the Harmony OAuth2 sheet and Passkey/SecurityKey consent sheet against `/Users/ariya/eden-os/desktop-mockup.jpeg` (backdrop blur OFF by default / opt-in).

### `P8-AUTH-4` — `CryptoTokenKit.framework`, `ctkd`, Native `MPL-2.0` USB-CCID + PIV/OpenPGP Driver, `PCSC.framework` & OpenSSH Integration
- **Depends on:** `P8-AUTH-1`, `P8-AUTH-2`, `P8-SEC-6` (parallel with `P8-AUTH-3`)
- **Owned Paths:**
  - `Frameworks/CryptoTokenKit/**` (`TKSmartCardSlotManager`, `TKSmartCardSlot`, `TKSmartCard`, `TKSmartCardATR`, `TKTLVRecord`/`TKBERTLVRecord`, `TKToken`, `TKTokenDriver`, `TKTokenSession`, `TKTokenKeychain*`, `TKTokenWatcher`, `TKError`, `Makefile`)
  - `Services/ctkd/**` (XPC daemon `com.apple.ctkd`, native `MPL-2.0` USB-CCID Rev 1.1 bulk-IN/OUT/interrupt-IN engine over `IOUSBInterfaceUserClient`, virtual ISO-7816-4 smart-card socket transport for CI, built-in `MPL-2.0` PIV NIST SP 800-73-4 & OpenPGP `TKSmartCardTokenDriver`, `launchd` plist)
  - `Frameworks/PCSC/**` (thin `MPL-2.0` `winscard.h` `SCard*` C ABI shim over `ctkd`, `current-version: 805.0.21`)
  - `Libraries/eden-ctk-pkcs11/**` (thin `MPL-2.0` PKCS#11 v2.40 module bridging `C_GetSlotList`/`C_FindObjects`/`C_Sign` → `ctkd` for `ssh-keygen -D` & `ssh -I`)
  - `BSD/usr.bin/ssh*/Makefile` / `tools/build-openssh.sh` (enable `ENABLE_PKCS11` + `ENABLE_SK_INTERNAL` linking `libfido2.1.dylib`)
  - `tools/tests/HB-P8-AUTH-4-ctk-pcsc-ssh-gate.sh`
- **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. `symaudit` verifies `CryptoTokenKit.framework` & `PCSC.framework` install names, `current-version: 805.0.21`, and exported symbols against host SDK `.tbd`s.
  2. **Virtual ISO-7816-4 PIV Smart-Card Harness:** Virtual card responds to `SELECT AID (A000000308000010000100)`, `VERIFY PIN`, `GET DATA (9A X.509 cert)`, and `GENERAL AUTHENTICATE` (ECDSA P-256 sign) over `ctkd`; verified through (a) `TKSmartCard` `sendIns:`/`transmitRequest:`, (b) `PCSC.framework` `SCardEstablishContext` → `SCardConnect` → `SCardTransmit`, (c) `SecItemCopyMatching` (`kSecAttrTokenID`) + `SecKeyCreateSignature`, and (d) `ssh-keygen -D /usr/lib/eden-ctk-pkcs11.dylib` returning the exact `ecdsa-sha2-nistp256` public key.
  3. **OpenSSH FIDO2-SK:** `ssh-keygen -t ed25519-sk` succeeds against the `P8-AUTH-2` virtual CTAP2 authenticator on both `arm64` and `amd64`.
  4. **Zero GPL/AGPL/LGPL in Core OS:** Automated SPDX/license audit confirms 0 GPL/AGPL/LGPL binaries linked into `ctkd`, `CryptoTokenKit`, `PCSC`, or `eden-ctk-pkcs11`.

---

## 5. Recommended Execution Order & Parallelism

```text
Existing Prerequisites:
  P8-NET-1 (OpenSSL 3.5 + securityd) ──┬──► P8-AUTH-2 (xHCI/HID + libcbor + libfido2) ──┬──► P8-AUTH-3 (AuthenticationServices + Harmony UI)
  P8-APP-2 (XPC) + P8-SEC-1/3 (PAM/authd) ─► P8-AUTH-1 (LocalAuth + coreauthd + ACL) ───┼──► P8-AUTH-4 (CryptoTokenKit + ctkd + PCSC + SSH)
  P8-WEB-3 (WKWebView) + P8-AUTO-1 (URLs) ──────────────────────────────────────────────┘
```

- **Wave A (2 parallel slots):** `P8-AUTH-1` and `P8-AUTH-2` have zero file overlap and can run concurrently as soon as `P8-NET-1`, `P8-APP-2`, and `P8-SEC-1/3` land.
- **Wave B (2 parallel slots):** `P8-AUTH-3` and `P8-AUTH-4` have zero file overlap and can run concurrently once Wave A (plus `P8-WEB-3`/`P8-AUTO-1` for `P8-AUTH-3`, and `P8-SEC-6` for `P8-AUTH-4`) completes.
