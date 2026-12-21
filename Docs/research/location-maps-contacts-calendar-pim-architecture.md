# EdenOS Location, Maps, Contacts & Calendar/PIM Architecture Specification (`arm64` + `amd64`)

**Track:** #31 — `CoreLocation` (`locationd`), `MapKit` (Metal / Vector & Raster Tiles), `Contacts` / `ContactsUI` (vCard / CardDAV), & `EventKit` (iCalendar / CalDAV)  
**Target Stage:** Proposed Phase 8 Stage 28 (`P8-PIM-1`..`P8-PIM-4`)  
**Policy Compliance:** Upstream-First, Strictly Permissive Licenses (**0 GPL / AGPL / LGPL**), Zero Duplicate Vendoring, EdenOS FREEDOM Policy (User-Owned Privacy, Zero TCC Lockdown), Harmony Modern + Classic Design System (`2x` Retina, Blur OFF by Default)  
**Date:** 2026-12-21  

---

## Executive Summary

Unmodified macOS browsers (WebKit, Chromium/Electron HTML5 Geolocation), system services (automatic timezone, weather, clock), and native macOS productivity/PIM applications (Mail, Calendar, Contacts, Notes, Travel, SwiftUI/AppKit apps) depend on four tightly coupled Apple frameworks that currently have **zero** implementation and **zero** architectural specification in EdenOS:

1. **`CoreLocation.framework` (+ `_LocationEssentials.framework`) & `locationd`** — Geodesy, multi-source location fusion, heading, geofencing (`CLCircularRegion`), geocoding (`CLGeocoder`), and Swift/ObjC location updates (`CLLocationUpdate`).
2. **`MapKit.framework`** — Interactive map canvas (`MKMapView`), Web Mercator projection (`MKMapPoint`/`MKMapRect`), annotations, overlays (`MKPolyline`/`MKPolygon`/`MKTileOverlay`), local search (`MKLocalSearch`), directions (`MKDirections`), and offscreen snapshots (`MKMapSnapshotter`).
3. **`Contacts.framework` + `ContactsUI.framework` & `contactsd`** — Unified contact store (`CNContactStore`), change-history tokens (`CNChangeHistoryFetchRequest`), vCard 3.0/4.0 serialization (`CNContactVCardSerialization`), CardDAV sync, and Harmony-styled picker/viewer sheets (`CNContactPicker`, `CNContactViewController`).
4. **`EventKit.framework` & `calaccessd`** — Events, reminders, recurrence rules (`EKRecurrenceRule`), alarms (`EKAlarm` → `usernoted`), attendees (`EKParticipant`), iCalendar (RFC 5545/7986) parsing/expansion, and CalDAV sync.

EdenOS already has nearly every foundational building block in-tree (`SQLite 3.46.0`, `libcurl 8.7.1`, `libxml2 2.9.13`, `ICU 78.3`, `Security`/`securityd`, `CoreWLAN`/`airportd`, `Metal`/`Indium`, `PlutoSVG`/`PlutoVG`, `NSXPCConnection`, `distnoted`, `usernoted`, `cfprefsd`, and `HarmonyTheme.car`). This specification composes strictly over those in-tree libraries, selects minimal, permissively licensed upstream engines (`geographiclib-c` `MIT`, `minmea` `WTFPL-2.0`, `PMTiles` `BSD-3-Clause`, `vtzero`/`protozero` `BSD-2-Clause`, `earcut.hpp` `ISC`, `libical v3.0.20` elected under `MPL-2.0`), and decomposes delivery into four **strictly file-disjoint work packages (`P8-PIM-1`..`P8-PIM-4`)** with deterministic offline CI harnesses and dual-arch (`arm64` HVF + `amd64` TCG) verification gates.

---

## 1. Current EdenOS Baseline & Gap Audit

### 1.1 Existing In-Tree Integration Points (Zero Duplicate Vendoring)

Every component below is already present in `/Users/ariya/eden-os/EdenOS` and **must** be reused directly rather than re-vendored:

| Subsystem | Verified EdenOS Path (`file:line`) | Version / Capability | PIM / Location Role |
|---|---|---|---|
| **SQLite3** | `contrib/sqlite3/sqlite3.h:149` | `SQLite 3.46.0` (Public Domain) | WAL persistence for `contactsd` (`Contacts.sqlite`), `calaccessd` (`Calendar.sqlite`), `locationd` geofence/last-fix cache, and offline `MapKit` `MBTiles` tile cache. |
| **HTTP/TLS (`CFNetwork` + `libcurl`)** | `contrib/curl/include/curl/curlver.h:35`, `Frameworks/CFNetwork/eden/CFNetworkEden.c:23-833`, `Frameworks/Foundation/NSURLSession.m`, `Frameworks/Foundation/NSURL/NSURLCache.m` | `libcurl 8.7.1` (`MIT`/`curl`), proxy/PAC support (`CFNetworkCopySystemProxySettings` at `L774`), `NSURLSession` + `NSURLCache` | Tile/PMTiles HTTP Range fetches, Nominatim/Photon geocoding, Valhalla/OSRM routing, BeaconDB Wi-Fi lookup, and CardDAV/CalDAV HTTP/WebDAV transport (depends on `P8-NET-4` header/auth fixes). |
| **XML Parser (`libxml2`)** | `Libraries/libxml2/include/libxml/xmlversion.h:37,51` | `libxml2 2.9.13` (`MIT`) | Streaming XML parsing and serialization for WebDAV (`DAV:`), CalDAV (`urn:ietf:params:xml:ns:caldav`), CardDAV (`urn:ietf:params:xml:ns:carddav`), and GPX 1.1 mock tracks (`locationd`). |
| **Unicode & Timezones (`ICU`)** | `Libraries/ICU/source/common/unicode/uvernum.h:135` | `ICU 78.3` (`Unicode-3.0`) | Locale-aware contact collation/sorting (`CNContactSortOrder`), phonetic name transliteration, and IANA timezone transitions backing `libical` (`VTIMEZONE`) + `NSTimeZone`. |
| **Keychain (`Security` / `securityd`)** | `Frameworks/Security/eden/SecEdenKeychain.c:1425-1758`, `Frameworks/Security/eden/Security.h:480-485`, `Services/securityd/com.apple.securityd.plist:7` | `SecItemAdd` (`L1425`), `SecItemCopyMatching` (`L1569`), `SecItemUpdate` (`L1638`), `SecItemDelete` (`L1758`), `com.apple.securityd` | Encrypted storage of CardDAV/CalDAV OAuth2 refresh/access tokens, app-specific passwords, and Basic/Digest credentials (`kSecClassInternetPassword`). |
| **Wi-Fi Scanning (`CoreWLAN` / `airportd`)** | `Frameworks/CoreWLAN/CoreWLAN.m:223-251,390-396,492-505`, `Frameworks/CoreWLAN/CWNetwork.h:18-20`, `CoreServices/airportd/airportd_proto.h:64-65` | `CWInterface -scanForNetworksWithSSID:error:` (`L396`), `CWNetwork.bssid` (`L223,247`), `rssiValue` (`L225,251`) | Feeds opt-in Wi-Fi BSSID + RSSI scan tuples into `locationd` for BeaconDB geolocation (filtering `_nomap` SSIDs). |
| **GPU / Metal (`Metal` / `Indium` / `VulkanMetal`)** | `Frameworks/Metal/Metal.m:6-12,1848-1890`, `Frameworks/Metal/MTLDevice.h:55`, `Libraries/VulkanMetal/{eden_vkmetal.h,indium_bridge.cpp,msl_to_spirv.cpp}`, `contrib/indium/` | `MTLCreateSystemDefaultDevice` (`L1848`), 3-surface `CAMetalLayer` `IOSurface` swapchain ring (`L1873-1890`), Darling `Indium`/`Iridium` (`0BSD`) | Optional GPU-accelerated `MKMapView` tile compositing & vector triangle rendering when `P8-GPU-3` is active; graceful fallback to `CALayer`/CPU on TCG. |
| **2D Vector / Raster (`PlutoSVG` / `ImageIO` / `CoreGraphics`)** | `Libraries/PlutoSVG/{Makefile,plutovg,plutosvg}`, `Frameworks/ImageIO/CGImageSource.m`, `Frameworks/AppKit/NSVisualEffectView.m:4-17` | `PlutoVG` + `PlutoSVG` (`MIT`, C99), `CGImageSourceCreateWithData` (PNG/JPEG/WebP), `Onyx2D` | Decoding raster map tiles (`PNG`/`JPEG`/`WebP`), rasterizing MVT vector tiles into 256/512px tile bitmaps via `PlutoVG` + `CoreText`, and rendering `CNContact` avatar thumbnails. |
| **XPC & System Daemons** | `Frameworks/Foundation/NSXPCConnection.m:2-31,155-743`, `CoreServices/distnoted/com.apple.distnoted.xpc.daemon.plist:19-24`, `CoreServices/usernoted/com.apple.usernoted.plist:7-16`, `CoreServices/cfprefsd/com.apple.cfprefsd.xpc.daemon.plist:15-18` | `NSXPCConnection`, `distnoted` (`com.apple.distributed_notifications@0v3`, `@1v3`), `usernoted` (`com.apple.usernoted.client`, `com.apple.UNCUserNotification`), `cfprefsd` (`com.apple.cfprefsd.daemon`) | IPC transport for `locationd`, `contactsd`, `calaccessd`; coalesced cross-process store change broadcasts; `EKAlarm` → `usernoted` banner/alert scheduling; FREEDOM privacy prefs in `cfprefsd`. |
| **Harmony Design System** | `PrivateFrameworks/CoreUI/HarmonyTheme.h:3-60`, `CoreServices/SkyLightServer/SLBackdropBlur.c:2-259`, `Docs/research/harmony-design-system-theming-icons-brand-architecture.md:20-23` | `HarmonyTheme.car` (`CUIHarmonyThemeFamilyModern=0`, `Classic=1`, Light/Dark/High-Contrast, 6 accents), `@phosphor-icons/core@2.1.1` (`MIT`), opt-in blur (`org.edenos.Harmony.EnableBackdropBlur` OFF by default) | Native chrome for `MKMapView` HUD controls/callouts and `ContactsUI` (`CNContactPicker`, `CNContactViewController`). |

### 1.2 Gap Audit

A repository-wide search across `Frameworks/`, `CoreServices/`, `Services/`, and `Docs/fleet/ROADMAP.md` confirms **zero** existing code or build targets for `CoreLocation`, `_LocationEssentials`, `MapKit`, `Contacts`, `ContactsUI`, `EventKit`, `locationd`, `contactsd`, or `calaccessd` (the sole mention is a header comment in `Frameworks/SystemConfiguration/CaptiveNetwork.h:149`).

### 1.3 Host macOS SDK ABI Verification (`MacOSX.sdk`)

Verified directly against `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk` `.tbd` stubs, headers, and a compiled host runtime probe (`clang -fobjc-arc`):

#### Framework Install Names, Versions & Re-Exports

| Framework | Install Name | `current-version` | `compatibility-version` | `swift-abi-version` | Re-Exported Libraries |
|---|---|---|---|---|---|
| `CoreLocation` | `/System/Library/Frameworks/CoreLocation.framework/Versions/A/CoreLocation` | `3056.0.25` | `1.0.0` (default) | — | `/System/Library/Frameworks/_LocationEssentials.framework/Versions/A/_LocationEssentials` |
| `MapKit` | `/System/Library/Frameworks/MapKit.framework/Versions/A/MapKit` | `0` | `1.0.0` (default) | — | *(none)* |
| `Contacts` | `/System/Library/Frameworks/Contacts.framework/Versions/A/Contacts` | `3804.100.1` | `0` | `7` | *(none)* |
| `ContactsUI` | `/System/Library/Frameworks/ContactsUI.framework/Versions/A/ContactsUI` | `2732.100.1` | `1.0.0` (default) | `7` | *(none)* |
| `EventKit` | `/System/Library/Frameworks/EventKit.framework/Versions/A/EventKit` | `1934` | `1.0.0` (default) | `7` | *(none)* |

> **Critical ABI Note:** On modern macOS SDKs, `CoreLocation.framework/Headers/CLLocation.h` simply imports `<_LocationEssentials/CLLocationEssentials.h>`, and `CoreLocation.tbd` re-exports `_LocationEssentials.framework`. EdenOS **must** ship both `CoreLocation.framework` and a thin `_LocationEssentials.framework` (re-exported via `-Wl,-reexport_framework,_LocationEssentials`) so unmodified binaries linked against modern macOS SDKs resolve `CLLocationCoordinate2D` symbols and `kCL*` constants cleanly.

#### Exact C/ObjC Struct Layouts (`arm64` & `x86_64`)

Verified via host `sizeof`, `_Alignof`, and `offsetof` probe (identical on LP64 `arm64` and `x86_64`):

| Struct | `sizeof` | `alignof` | Fields & Byte Offsets |
|---|---:|---:|---|
| `CLLocationCoordinate2D` | `16` | `8` | `double latitude` (`0`), `double longitude` (`8`) |
| `MKCoordinateSpan` | `16` | `8` | `double latitudeDelta` (`0`), `double longitudeDelta` (`8`) |
| `MKCoordinateRegion` | `32` | `8` | `CLLocationCoordinate2D center` (`0`), `MKCoordinateSpan span` (`16`) |
| `MKMapPoint` | `16` | `8` | `double x` (`0`), `double y` (`8`) |
| `MKMapSize` | `16` | `8` | `double width` (`0`), `double height` (`8`) |
| `MKMapRect` | `32` | `8` | `MKMapPoint origin` (`0`), `MKMapSize size` (`16`) |

#### Exact Error Domains, Notification Names & Numeric Constants

- **Error Domains (verified runtime `NSString` values):**
  - `kCLErrorDomain` = `@"kCLErrorDomain"` (`CLError`: `kCLErrorLocationUnknown = 0`, `kCLErrorDenied = 1`, `kCLErrorNetwork = 2`, `kCLErrorHeadingFailure = 3`, `kCLErrorRegionMonitoringDenied = 4`, `kCLErrorRegionMonitoringFailure = 5`, `kCLErrorGeocodeFoundNoResult = 8`, `kCLErrorGeocodeFoundPartialResult = 9`, `kCLErrorGeocodeCanceled = 10`, through `kCLErrorHistoricalLocationError = 19`)
  - `MKErrorDomain` = `@"MKErrorDomain"` (`MKErrorCode`: `MKErrorUnknown = 1`, `MKErrorServerFailure = 2`, `MKErrorLoadingThrottled = 3`, `MKErrorPlacemarkNotFound = 4`, `MKErrorDirectionsNotFound = 5`, `MKErrorDecodingFailed = 6`)
  - `CNErrorDomain` = `@"CNErrorDomain"` (`CNErrorCode`: `CNErrorCodeCommunicationError = 1`, `CNErrorCodeAuthorizationDenied = 100`, `CNErrorCodeRecordDoesNotExist = 200`, etc.)
  - `EKErrorDomain` = `@"EKErrorDomain"` (`EKErrorCode`: `EKErrorEventNotMutable = 0`, `EKErrorNoCalendar = 1`, `EKErrorCalendarReadOnly = 6`, etc.)
- **Notification Names (verified runtime `NSString` values):**
  - `CNContactStoreDidChangeNotification` = `@"CNContactStoreDidChangeNotification"`
  - `EKEventStoreChangedNotification` = `@"EKEventStoreChangedNotification"`
- **CoreLocation & MapKit Geometry Constants (verified runtime `double` values):**
  - `kCLLocationCoordinate2DInvalid` = `(-180.0, -180.0)`
  - `kCLDistanceFilterNone` = `-1.0`
  - `kCLLocationAccuracyBestForNavigation` = `-2.0`, `Best` = `-1.0`, `NearestTenMeters` = `10.0`, `HundredMeters` = `100.0`, `Kilometer` = `1000.0`, `ThreeKilometers` = `3000.0`, `Reduced` = `6380000.0`
  - `MKMapSizeWorld` = `(268435456.0, 268435456.0)` ($2^{28} \times 2^{28}$, Web Mercator EPSG:3857 at zoom 20 × 256px)
  - `MKMapRectWorld` = `((0.0, 0.0), (268435456.0, 268435456.0))`
  - `MKMapRectNull` = `((INFINITY, INFINITY), (0.0, 0.0))`
  - `MKMapPointForCoordinate((0.0, 0.0))` = `(134217728.0, 134217728.0)` ($2^{27}, 2^{27}$); `MKMetersPerMapPointAtLatitude(0.0)` = `0.148289773`
- **Authorization Status Enums (verified runtime integer values):**
  - `CLAuthorizationStatus` (`int`): `NotDetermined = 0`, `Restricted = 1`, `Denied = 2`, `AuthorizedAlways = 3`, `Authorized = 3` (synonym on macOS; `AuthorizedWhenInUse = 4` is iOS-only).
  - `CNAuthorizationStatus` (`NSInteger`): `NotDetermined = 0`, `Restricted = 1`, `Denied = 2`, `Authorized = 3`.
  - `EKAuthorizationStatus` (`NSInteger`): `NotDetermined = 0`, `Restricted = 1`, `Denied = 2`, `FullAccess = 3` (`Authorized` deprecated alias = `3`), `WriteOnly = 4`.

#### How macOS Daemons Work Under the Hood (Verified from `/System/Library/Launch{Daemons,Agents}`)

1. **`locationd` (`/System/Library/LaunchDaemons/com.apple.locationd.plist`):** Runs as `_locationd`, publishes Mach XPC services `com.apple.locationd.desktop.registration`, `com.apple.locationd.desktop.agent`, `com.apple.locationd.desktop.synchronous`, `com.apple.locationd.desktop.spi`, and `com.apple.locationd.simulation`. Clients register a session with accuracy/distance filter; `locationd` multiplexes hardware/Wi-Fi/simulated fixes, runs geofence checks, and pushes filtered updates back over XPC.
2. **`contactsd` + `AddressBookSourceSync` (`com.apple.contactsd.plist`, `com.apple.AddressBook.SourceSync.plist`):** Runs per-user, exposes `com.apple.contactsd.persistence`, `com.apple.contactsd.support`, `com.apple.AddressBook.ContactsAccountsService`, and `com.apple.AddressBook.SourceSync`. Persists records in SQLite WAL with a monotonic change-history log (serialized as opaque `NSData` tokens for `CNChangeHistoryFetchRequest`), coalesces writes, and broadcasts `ABDatabaseChangedExternallyNotification` / `CNContactStoreDidChangeNotification` via `distnoted`. Background CardDAV sync runs via `xpc_activity` (`Interval = 3600s` or manual trigger).
3. **`calaccessd` (`com.apple.calaccessd.plist`):** Runs per-user, exposes `com.apple.calaccessd.xpc` and `com.apple.CalendarAgent`. Persists calendars/events/reminders/alarms in SQLite WAL, coalesces saves via `CalSyncClientBeginningMultiSave`/`CalSyncClientFinishedMultiSave` and `_CalDatabaseChangedNotification` over `notifyd` → `EKEventStoreChangedNotification`, schedules alarms into `usernoted` (`com.apple.usernoted.client`), and performs CalDAV background sync.

---

## 2. Upstream-First Evaluation & Strict License Audit (ZERO GPL / AGPL / LGPL)

### 2.1 Selected Permissive Upstream Components

| Domain | Upstream Project & Repo | Pinned Tag / Version | SPDX License | Build System & Dual-Arch (`arm64` + `amd64`) Feasibility | Role in EdenOS |
|---|---|---|---|---|---|
| **WGS-84 Geodesy** | `geographiclib/geographiclib-c` (`https://github.com/geographiclib/geographiclib-c`) | `v2.2` (2025-08-19) | **MIT** | Pure ISO C99 (`geodesic.c` + `geodesic.h`), zero external deps. Cross-compiles cleanly with `-mno-avx -mno-avx2` on `amd64` and standard `arm64` clang. | Exact Karney ellipsoid distance, azimuth, and destination calculations for `CLLocation -distanceFromLocation:`, `MKMetersBetweenMapPoints`, and `CLCircularRegion` geofences. |
| **NMEA 0183 Parser** | `kosma/minmea` (`https://github.com/kosma/minmea`) | Pinned `master` commit (single `.c/.h`) | **WTFPL-2.0** (ultra-permissive) | Single ISO C99 `minmea.c` + `minmea.h`, zero heap allocation, fixed-point coordinates (`±2 cm` LSB). Trivial dual-arch build. | Parses USB/serial GPS NMEA sentences (`GGA`, `RMC`, `GSA`, `GSV`, `GLL`, `VTG`) inside `locationd`. |
| **Single-File Tile Archive** | `protomaps/PMTiles` (`https://github.com/protomaps/PMTiles`) | Spec v3 (`cpp/pmtiles.hpp` pinned commit) | **BSD-3-Clause** (spec CC0) | Single-header C++17 (`cpp/pmtiles.hpp`), uses in-tree `zlib` (`Libraries/zlib`) for gzip decompression. Zero extra deps, trivial dual-arch build. | Offline & HTTP Range-request vector/raster tile archive reader for `MapKit` (`MKMapView` + offline CI test tiles). |
| **MVT Vector Tile Decoding** | `mapbox/vtzero` + `mapbox/protozero` (`https://github.com/mapbox/vtzero`, `https://github.com/mapbox/protozero`) | `protozero v1.8.2` (`af2f6e2`), `vtzero` latest tag (`v1.1.0`+) | **BSD-2-Clause** | Header-only C++14, zero-copy protobuf/MVT decoding, zero external deps (no `libprotobuf` needed). Clean dual-arch `-mno-avx -mno-avx2`. | Decodes Mapbox Vector Tiles (`.mvt`/`.pbf` v2.1) from PMTiles/MBTiles/HTTP tile servers into polylines, polygons, and POI labels. |
| **Polygon Triangulation** | `mapbox/earcut.hpp` (`https://github.com/mapbox/earcut.hpp`) | `v3.2.5` | **ISC** | Single-header C++14 (`include/mapbox/earcut.hpp`), zero deps, `-ffp-contract=off` for cross-arch determinism. | Fast, robust triangulation of MVT building/water/landuse polygons and `MKPolygon` overlays (with interior holes) for Metal/PlutoVG rendering. |
| **iCalendar & RRULE Engine** | `libical/libical` (`https://github.com/libical/libical`) | **`v3.0.20`** (stable ABI; `v4.0.9` evaluated as future upgrade once `libicalvcard` stabilizes) | **MPL-2.0** *(elected from dual `MPL-2.0 / LGPL-2.1`)* | CMake C99 library. Build with `-DICAL_BUILD_DOCS=OFF -DENABLE_GTK_DOC=OFF -DICAL_GLIB=OFF -DWITH_CXX_BINDINGS=OFF -DUSE_BUILTIN_TZDATA=OFF` linking in-tree `Libraries/ICU` (`78.3`). Clean dual-arch cross-compile (`arm64` + `amd64`). | Full RFC 5545/7986 iCalendar parser/serializer, `VTIMEZONE` resolution against `/var/db/timezone/zoneinfo` + `ICU`, and `RRULE`/`RDATE`/`EXDATE`/`RECURRENCE-ID` recurrence expansion in `EventKit`/`calaccessd`. |
| **Geocoding / Search Protocol** | **Photon** (`komoot/photon`, `v1.3.0`, **Apache-2.0**) & **Nominatim** HTTP JSON API | Protocol-level client (no server vendored) | **Apache-2.0** (protocol client in EdenOS `MPL-2.0`) | Native `NSURLSession` JSON client in `CoreLocation`/`MapKit` (zero Java/OpenSearch runtime in EdenOS). | Configurable endpoint for `CLGeocoder` & `MKLocalSearch` (defaults to user-configured or loopback mock in CI). |
| **Routing Protocol** | **Valhalla** (`valhalla/valhalla`, **MIT**) / **OSRM** (**BSD-2-Clause**) HTTP JSON API | Protocol-level client (no server vendored) | **MIT** / **BSD-2-Clause** (client in EdenOS `MPL-2.0`) | Native `NSURLSession` JSON client decoding polyline6/GeoJSON routes and turn-by-turn maneuvers. | Powers `MKDirections` (`MKRoute`, `MKRouteStep`, ETA) with deterministic offline mock router for CI. |
| **Wi-Fi Geolocation Protocol** | **BeaconDB** (`https://beacondb.net/`, drop-in Mozilla Location Service / Ichnaea v1 successor) | Ichnaea v1 JSON POST (`wifiAccessPoints`) | Open API (client in EdenOS `MPL-2.0`) | Native `NSURLSession` client over in-tree `CoreWLAN` scan results; **opt-in OFF by default**. | Replaces retired Mozilla Location Service (retired 2024) for Wi-Fi BSSID positioning when user opts in. |

### 2.2 Brutally Honest Evaluation: `MapLibre Native` vs. Layered Tile/Vector Pipeline

**`maplibre/maplibre-native`** (`https://github.com/maplibre/maplibre-native`, `BSD-2-Clause`) is the gold-standard open-source GPU vector map renderer, with both Metal (`MLN_WITH_METAL`) and Vulkan (`MLN_WITH_VULKAN`) backends plus a new C FFI (`maplibre-native-ffi`, `v0.202611.0`). However, attempting to cross-build `maplibre-native` directly into EdenOS **right now** carries severe engineering hazards:

1. **Massive Dependency & Build-System Weight:** `maplibre-native` requires recursive git submodules (`maplibre-native-base`, `wagyu`, `rapidjson`, `earcut`, `geojson-vt`, `supercluster`, `icu`, `sqlite`, `libcurl`, `libpng`, `libjpeg-turbo`, `webp`, `Metal-cpp`/`Vulkan-Hpp`) and builds via Bazel or complex CMake presets. Vendoring it directly risks duplicating `SQLite`, `libcurl`, `ICU`, and image codecs that EdenOS already owns in-tree.
2. **Metal / Indium Readiness Coupling:** `P8-GPU-3` (`Indium` + `Iridium` `.metallib` AIR → SPIR-V) is still in-flight on `ROADMAP.md` (`L300`). `maplibre-native`'s Metal backend relies on advanced Metal argument buffers, instanced symbol buffers, SDF glyph atlases, and dynamic uniform buffers; coupling `P8-PIM-2` directly to `maplibre-native` would block MapKit behind full Metal parity and fail or crawl on `amd64` TCG software CI.
3. **Recommended Layered Strategy:**
   - **Layer 1 (`P8-PIM-2`, Ship Now — Lean, Dual-Arch, Zero-Risk):** Build `MKMapView` around a clean internal `MKTileRenderer` abstraction supporting:
     - **Raster tiles** (`MKTileOverlay`, XYZ/TMS PNG/JPEG/WebP decoded via in-tree `ImageIO`, cached in `NSURLCache` + SQLite `MBTiles`), AND
     - **MVT Vector tiles** (read from `protomaps/PMTiles` `BSD-3-Clause` or SQLite `MBTiles`, decoded via `vtzero` + `protozero` `BSD-2-Clause`, triangulated via `earcut.hpp` `ISC`, rasterized into `2x` Retina `512×512` tile bitmaps via in-tree `PlutoVG` `MIT` + `CoreText` road/POI labels with collision suppression, then composited as GPU textures on `CAMetalLayer` when `P8-GPU-3` is active or `CALayer` on TCG).
   - **Layer 2 (Post-`P8-GPU-3` Optional Upgrade):** Once `P8-GPU-3` and `Mesa Venus` stabilize, plug `maplibre-native` (`MLN_WITH_VULKAN` via `maplibre-native-ffi` C ABI, linked against EdenOS's in-tree `SQLite`/`libcurl`/`ICU`) directly behind `MKTileRenderer` to unlock 3D tilted buildings, globe projection, and 60 fps continuous zoom without altering a single public `MapKit` header or ABI symbol.

### 2.3 Why a Thin Native `MPL-2.0` vCard + CardDAV/CalDAV Engine Beats Heavy Sync Frameworks

- **iCalendar (`EventKit`):** RFC 5545 recurrence expansion (`RRULE`, `BYSETPOS`, `WKST`, `EXDATE`, `RDATE`, `VTIMEZONE` DST transitions, `RECURRENCE-ID` detached overrides) is notoriously subtle and error-prone. **`libical v3.0.20` (elected under `MPL-2.0`)** is battle-tested across Cyrus, Fantastical, and KDE/GNOME and must be used rather than hand-rolling recurrence math.
- **vCard 3.0/4.0 (`Contacts`):** RFC 6350/2426 line folding (`CRLF + WSP`), parameter escaping, `ITEMn.` property grouping, and base64 `PHOTO` values are structurally simple (~1,200 LoC in clean C11/ObjC), whereas `libical`'s `libicalvcard` (in v4.0+) is explicitly flagged by upstream as API-unstable and permissive standalone C vCard libraries are largely unmaintained.
- **CardDAV (RFC 6352) & CalDAV (RFC 4791) over WebDAV (RFC 4918 / 6578):** Every permissive C WebDAV library is either `LGPL` (`libneon`) or unmaintained. EdenOS already ships `libcurl 8.7.1` (`NSURLSession`), `libxml2 2.9.13` (DOM/XPath for `PROPFIND`, `REPORT`, `calendar-multiget`, `addressbook-multiget`, `sync-collection`), `libical`, and `Security.framework` Keychain. A shared ~1,500 LoC `MPL-2.0` `EdenDAVClient` library over those in-tree primitives handles `/.well-known/{caldav,carddav}` + DNS SRV discovery (`_caldavs._tcp`, `_carddavs._tcp`), `ETag` optimistic locking (`If-Match` / `412 Precondition Failed`), RFC 6578 incremental `sync-token` polling, and OAuth2/Basic/Digest auth with zero duplicate dependencies.

### 2.4 Explicitly Rejected GPL / AGPL / LGPL Projects (Strict Ban List)

| Project | Verified License | Verdict & Reason |
|---|---|---|
| `geoclue` / `geoclue2` | `LGPL-2.1+` / `GPL-2.0+` | **REJECTED** — Copyleft license violates EdenOS zero-GPL/LGPL policy; also coupled to D-Bus/GLib. |
| `evolution-data-server` (EDS) | `LGPL-2.1+` | **REJECTED** — LGPL copyleft + heavy GLib/D-Bus/GTK stack. |
| `KDE Akonadi` / `KCalendarCore` / `KContacts` | `LGPL-2.0+` | **REJECTED** — LGPL copyleft + Qt dependency. |
| `libneon` (WebDAV C library) | `LGPL-2.0+` | **REJECTED** — LGPL copyleft; replaced by thin `MPL-2.0` client over in-tree `libcurl` + `libxml2`. |
| `libvformat` | `LGPL-2.1` | **REJECTED** — LGPL copyleft. |
| `qgis-pmtiles` / `QGIS` | `GPL-2.0+` / `GPL-3.0` | **REJECTED** — GPL copyleft. |
| *(Clarification)* **`gpsd`** (`gitlab.com/gpsd/gpsd`) | **`BSD-2-Clause`** *(with minor MIT/ISC files)* | **PERMITTED (NOT GPL)** — Verified `BSD-2-Clause`. However, EdenOS does not need to bundle the full `gpsd` daemon; `locationd` uses `minmea` (`WTFPL-2.0`) directly on serial/USB GPS devices and supports an optional TCP client (`127.0.0.1:2947`) for users who run `gpsd` externally. |

---

## 3. First-Principles Architecture & FREEDOM / Harmony Alignment

### 3.1 FREEDOM Policy: User-Owned Privacy, Zero Lockdown

In accordance with EdenOS's FREEDOM policy (mirroring `Docs/research/networking-bonjour-security-keychain-architecture.md` and `Docs/research/security-auth-pam-fde-firewall-architecture.md`):

- **Zero Blocking TCC Prompts or Entitlement Denials:** EdenOS never hard-blocks unsigned, ad-hoc signed, CLI, or third-party apps with modal TCC walls or missing-entitlement crashes (`com.apple.security.personal-information.*` entitlements are not required).
- **Default Authorized + Owner-Controlled Settings:** All four services default to authorized (`kCLAuthorizationStatusAuthorizedAlways = 3`, `CNAuthorizationStatusAuthorized = 3`, `EKAuthorizationStatusFullAccess = 3`) so unmodified macOS apps and CLI tools work out of the box.
- **Per-App & Global Owner Toggles (`cfprefsd`):** Stored in `org.edenos.Privacy.{Location,Contacts,Calendars,Reminders}` via `com.apple.cfprefsd.daemon` and exposed in `System Settings → Privacy`. If the owner explicitly disables access globally or for a specific bundle ID, the framework cleanly returns `Denied` (`2`) / `kCLErrorDenied` / `CNErrorCodeAuthorizationDenied` and fires the standard delegate/notification callbacks without crashing.
- **Usage Description Metadata:** `Info.plist` keys (`NSLocationUsageDescription`, `NSLocationWhenInUseUsageDescription`, `NSContactsUsageDescription`, `NSCalendarsUsageDescription`, `NSCalendarsFullAccessUsageDescription`, `NSRemindersUsageDescription`) are parsed and displayed in System Settings for transparency, never used to abort processes on missing keys.
- **Network Privacy Default:** Online Wi-Fi BSSID geolocation (BeaconDB) and third-party geocoding/tile endpoints are **opt-in / user-configurable** in System Settings and strictly disabled during offline/CI runs. SSIDs ending in `_nomap` are stripped before any BeaconDB query.

### 3.2 Daemon, IPC & SQLite WAL Architecture

```
┌──────────────────────────────────────────────────────────────────────────────┐
│  App Processes (WebKit, Chromium/Electron, Mail, Calendar, Contacts, Maps)   │
│  ┌──────────────────┐ ┌──────────────────┐ ┌────────────────┐ ┌────────────┐ │
│  │  CoreLocation    │ │  MapKit          │ │ Contacts / UI  │ │  EventKit  │ │
│  │ (+ _LocationEss) │ │ (PMTiles/MVT/CG) │ │ (vCard/Harmony)│ │ (libical)  │ │
│  └────────┬─────────┘ └───────┬──────────┘ └───────┬────────┘ └─────┬──────┘ │
└───────────┼───────────────────┼────────────────────┼────────────────┼────────┘
            │ NSXPCConnection   │ NSURLSession/Metal │ NSXPCConnection│ NSXPCConnection
            ▼                   ▼                    ▼                ▼
┌─────────────────────┐ ┌──────────────────┐ ┌──────────────┐ ┌────────────────┐
│  locationd (Daemon) │ │ Tile/MBTiles/    │ │ contactsd    │ │ calaccessd     │
│  - Mock GPX / CLI   │ │ PMTiles Cache    │ │ (User Agent) │ │ (User Agent)   │
│  - minmea NMEA USB  │ │ + Photon/Valhalla│ │ - SQLite WAL │ │ - SQLite WAL   │
│  - CoreWLAN+BeaconDB│ │   HTTP Client    │ │ - ChangeLog  │ │ - libical RRULE│
│  - geographiclib-c  │ │ - PlutoVG/Metal  │ │ - CardDAV    │ │ - CalDAV Sync  │
│  - Geofence Engine  │ └──────────────────┘ └──────┬───────┘ └───────┬────────┘
└──────────┬──────────┘                             │                 │
           └──────────────► distnoted / notifyd ◄───┴─────────────────┘
                            (Coalesced Change Notifications)  └──► usernoted (EKAlarm)
```

#### 1. `locationd` (`Services/locationd`, LaunchDaemon `com.apple.locationd`)
- **Mach Services:** `com.apple.locationd.desktop.registration`, `com.apple.locationd.desktop.synchronous`, `com.apple.locationd.simulation`.
- **Multi-Source Fusion Pipeline (Priority Order):**
  1. **Simulation / CLI Override (`eden-location-ctl set --lat X --lon Y --acc Z` or `--gpx track.gpx`):** Highest priority when active; deterministic for QEMU/CI and developer testing.
  2. **USB/Serial NMEA 0183 (`/dev/cu.usbserial*` / `/dev/tty.*`) + optional `gpsd` TCP (`127.0.0.1:2947`):** Parsed via `minmea` (`WTFPL-2.0`); provides latitude, longitude, altitude, speed, course, and HDOP-derived `horizontalAccuracy`.
  3. **Opt-In Wi-Fi BSSID (BeaconDB) / GeoIP:** Queries `CoreWLAN` `CWInterface -scanForNetworksWithSSID:error:` (`Frameworks/CoreWLAN/CoreWLAN.m:396`), filters `_nomap` SSIDs, posts `{wifiAccessPoints: [{macAddress, signalStrength}]}` to configured BeaconDB endpoint over `NSURLSession`.
- **Geodesy & Geofencing:** Uses `geographiclib-c` (`geod_inverse` / `geod_direct` on WGS-84 $a = 6378137\text{ m}, f = 1/298.257223563$) for exact distance/bearing. `CLCircularRegion` entry/exit state machine applies hysteresis ($\text{margin} = \max(20\text{ m}, 0.5 \cdot \text{horizontalAccuracy})$ + 2-fix dwell) to prevent boundary jitter.

#### 2. `contactsd` (`Services/contactsd`, LaunchAgent `com.apple.contactsd`)
- **Mach Services:** `com.apple.contactsd.persistence`, `com.apple.contactsd.support`, `com.apple.AddressBook.SourceSync`.
- **SQLite WAL Store (`~/Library/Application Support/AddressBook/Contacts.sqlite`, `PRAGMA journal_mode=WAL; PRAGMA foreign_keys=ON;`):**
  - Core tables: `containers` (`id`, `name`, `type`, `account_id`, `sync_token`, `ctag`), `contacts` (`id`, `container_id`, `etag`, `href`, `given_name`, `family_name`, `org_name`, `vcard_blob`, `image_data`, `deleted`, `updated_at`), `labeled_values` (`contact_id`, `property_key`, `label`, `value_json`, `sort_order`), `groups` (`id`, `container_id`, `name`), `group_members` (`group_id`, `contact_id`), and `change_history` (`seq INTEGER PRIMARY KEY AUTOINCREMENT`, `entity_type`, `entity_id`, `change_type`, `timestamp`).
  - **Change History Tokens:** `CNContactStore.currentHistoryToken` encodes `{db_uuid, seq}` as `NSData`; `enumeratorForChangeHistoryFetchRequest:` replays `change_history WHERE seq > token.seq` atomically.
  - **Notifications:** Coalesces batch `CNSaveRequest` commits (50 ms debounce) and posts `CNContactStoreDidChangeNotification` via `distnoted`.

#### 3. `calaccessd` (`Services/calaccessd`, LaunchAgent `com.apple.calaccessd`)
- **Mach Services:** `com.apple.calaccessd.xpc`, `com.apple.CalendarAgent`.
- **SQLite WAL Store (`~/Library/Calendars/Calendar.sqlite`, `PRAGMA journal_mode=WAL; PRAGMA foreign_keys=ON;`):**
  - Core tables: `sources` (`id`, `title`, `type`, `account_id`), `calendars` (`id`, `source_id`, `title`, `entity_type` [event/reminder], `color_rgba`, `read_only`, `href`, `ctag`, `sync_token`), `items` (`id`, `calendar_id`, `uid`, `etag`, `href`, `entity_type`, `title`, `location`, `notes`, `start_ts`, `end_ts`, `all_day`, `tzid`, `rrule`, `ical_blob`, `completed`, `completion_ts`, `priority`, `updated_at`), `alarms` (`id`, `item_id`, `relative_offset`, `absolute_ts`, `fired`), `participants` (`id`, `item_id`, `email`, `name`, `role`, `status`), and `change_log` (`seq INTEGER PRIMARY KEY AUTOINCREMENT`, `calendar_id`, `item_id`, `change_type`).
  - **Recurrence & Timezone Expansion:** `EKEventStore -eventsMatchingPredicate:` loads candidate master + detached `RECURRENCE-ID` `VEVENT`s, passes them to `libical` (`icalrecur_iterator_new` + `icaltimezone` backed by in-tree `ICU 78.3` / `/var/db/timezone/zoneinfo`), applies `EXDATE`/`RDATE`, and handles DST spring-forward/fall-back transitions identically to macOS.
  - **Alarm Delivery:** `calaccessd` maintains a single `dispatch_source` timer for the next due `EKAlarm` and dispatches notifications to `usernoted` (`com.apple.usernoted.client`) using `UNMutableNotificationContent` semantics.

### 3.3 Harmony Design System UI (`MapKit` + `ContactsUI`)

All UI surfaces in `MapKit` and `ContactsUI` **must** pull semantic colors, radii, stroke widths, and typography directly from `CoreUI` (`HarmonyTheme.car`, `PrivateFrameworks/CoreUI/HarmonyTheme.h:33-60`) and vector glyphs from `@phosphor-icons/core@2.1.1` (`MIT`) rendered via `PlutoSVG` at `2x` Retina:

- **Default Blur OFF / Opt-In Blur ON:** Map HUD controls (zoom `+/-` pill, compass rose, tracking button, scale bar, attribution pill), annotation callout popovers, and `CNContactPicker` popovers render with crisp, warm Harmony Modern (default) or tactile Harmony Classic surfaces and `0.5pt` hairline rims with **zero Gaussian backdrop blur by default**. When the user enables `org.edenos.Harmony.EnableBackdropBlur` in System Settings, `NSVisualEffectView` transparently activates SkyLight's 2-pass GPU Dual-Kawase blur.
- **`MKMapView` Chrome:**
  - Floating top-right segmented zoom pill (`plus`, `minus` Phosphor icons) + compass button (`compass` icon, auto-hides when heading == 0°) + user-location button (`navigation-arrow` icon) with `8pt` corner radius in Harmony Modern (`4pt` subtle bevel in Classic).
  - Bottom-left dynamic metric/imperial scale bar (`InterVariable` 11pt tabular numerals) and bottom-right subtle attribution badge (`OpenStreetMap / Protomaps` — zero Apple trademarks).
  - Annotation pins (`MKMarkerAnnotationView` / `MKPinAnnotationView`) rendered as crisp Retina vector glyphs with Harmony accent defaults (`#0F766E` Teal default or active `CUIHarmonyAccent`), plus `NSPopover`-backed callouts supporting title, subtitle, and left/right accessory views.
- **`ContactsUI` (`CNContactPicker` & `CNContactViewController`):**
  - `CNContactPicker`: `NSPopover` with live search field (`magnifying-glass` icon), Harmony-styled `NSTableView` rows (`36pt` height, `24pt` circular monogram/photo avatar, primary name + secondary email/phone in `secondaryLabelColor`), full keyboard navigation (`Up`/`Down`/`Return`/`Escape`), and `displayedKeys` drill-down.
  - `CNContactViewController`: Structured detail card with `64pt` circular avatar/monogram header, quick-action pill row (`envelope`, `phone`, `chat-circle`, `map-pin`), grouped semantic key-value rows (`phoneNumbers`, `emailAddresses`, `postalAddresses`, `birthday`, `note`), and inline edit mode (`CNMutableContact` → `CNSaveRequest`).

---

## 4. Proposed File-Disjoint Work-Package Breakdown (`P8-PIM-1`..`P8-PIM-4`) & Verification Plan

### 4.1 Work-Package Matrix (Proposed Stage 28)

| WP ID | Owned Paths (Strictly File-Disjoint) | Dependencies | Core Deliverables |
|---|---|---|---|
| **`P8-PIM-1`** | `Frameworks/_LocationEssentials/**`, `Frameworks/CoreLocation/**`, `Services/locationd/**`, `BSD/usr.bin/eden-location-ctl/**`, `contrib/geographiclib-c/**`, `contrib/minmea/**`, `tools/tests/HB-P8-PIM-1-corelocation-gate.sh`, `tools/tests/HB-P8-PIM-1-corelocation-probe.m` | `P8-NET-4` *(for optional BeaconDB HTTP)*; `CoreWLAN` *(landed)* | `_LocationEssentials.framework` + `CoreLocation.framework` (`CLLocationManager`, `CLLocation`, `CLHeading`, `CLCircularRegion`, `CLGeocoder`, `CLPlacemark`, `CLLocationUpdate`), `locationd` LaunchDaemon, `eden-location-ctl` GPX/mock CLI, `geographiclib-c` (`MIT`), `minmea` (`WTFPL-2.0`), FREEDOM privacy toggles. |
| **`P8-PIM-2`** | `Frameworks/MapKit/**`, `contrib/pmtiles/**`, `contrib/vtzero/**`, `contrib/protozero/**`, `contrib/earcut/**`, `tools/tests/HB-P8-PIM-2-mapkit-gate.sh`, `tools/tests/HB-P8-PIM-2-mapkit-probe.m`, `tools/tests/fixtures/pim-offline-tiles/` | `P8-PIM-1`, `P8-HARM-1..4` *(DONE)*; `P8-GPU-3` *(optional Metal accel)* | `MapKit.framework` (`MKMapView`, `MKGeometry`, `MKAnnotation`/`MKMarkerAnnotationView`, `MKOverlay`/`MKPolyline`/`MKPolygon`/`MKTileOverlay`, `MKLocalSearch`, `MKDirections`, `MKMapSnapshotter`), `PMTiles`+`MBTiles`+`vtzero`/`earcut`+`PlutoVG` tile renderer, Harmony Modern+Classic Light/Dark map chrome. |
| **`P8-PIM-3`** | `Libraries/EdenDAV/**`, `Frameworks/Contacts/**`, `Frameworks/ContactsUI/**`, `Services/contactsd/**`, `tools/tests/HB-P8-PIM-3-contacts-gate.sh`, `tools/tests/HB-P8-PIM-3-contacts-probe.m` | `P8-NET-4` *(HTTP headers/auth)*, `P8-HARM-1..4` *(DONE)* | Shared `EdenDAV` (`MPL-2.0` WebDAV/CardDAV/CalDAV client over `libcurl`+`libxml2`+`Security`), `contactsd` SQLite WAL + `CNChangeHistory`, `Contacts.framework` (`CNContactStore`, `CNContactVCardSerialization` RFC 6350/2426), `ContactsUI.framework` (`CNContactPicker`, `CNContactViewController`) in Harmony Light/Dark. |
| **`P8-PIM-4`** | `contrib/libical/**`, `Frameworks/EventKit/**`, `Services/calaccessd/**`, `tools/tests/HB-P8-PIM-4-eventkit-gate.sh`, `tools/tests/HB-P8-PIM-4-eventkit-probe.m` | `P8-PIM-3` *(shares `Libraries/EdenDAV`)*, `P8-DSK-2` *(`usernoted` DONE)* | Vendored `libical v3.0.20` (`MPL-2.0`, ICU-backed), `calaccessd` SQLite WAL + `usernoted` alarm scheduler, `EventKit.framework` (`EKEventStore`, `EKCalendar`, `EKEvent`, `EKReminder`, `EKRecurrenceRule`, `EKAlarm`, `EKParticipant`, `EKSource`), CalDAV RFC 4791/6578 sync. |

### 4.2 Dual-Arch (`arm64` HVF + `amd64` TCG) Verification & Offline CI Strategy

Every WP gate script (`--arch arm64`, `--arch amd64`, `--arch both`) must pass with **zero external internet access**:

1. **Host-First ABI Parity Probes (`_Static_assert` + Symbol Audit):**
   - Compile each probe against both host `MacOSX.sdk` and `EdenOS.sdk` asserting exact `sizeof`/`alignof`/`offsetof` for `CLLocationCoordinate2D` (`16/8`), `MKCoordinateSpan` (`16/8`), `MKCoordinateRegion` (`32/8`), `MKMapPoint` (`16/8`), `MKMapSize` (`16/8`), `MKMapRect` (`32/8`), exact string values for `kCLErrorDomain`, `MKErrorDomain`, `CNErrorDomain`, `EKErrorDomain`, `CNContactStoreDidChangeNotification`, `EKEventStoreChangedNotification`, exact enum values for `CLAuthorizationStatus`/`CNAuthorizationStatus`/`EKAuthorizationStatus`, and `otool -L` / `nm` framework install names and re-exports.
2. **Deterministic Offline Test Harnesses (Zero Network Flakiness):**
   - **`P8-PIM-1` (`locationd`):** Feed a 10-waypoint fixture GPX file and synthetic NMEA 0183 (`$GPGGA`/`$GPRMC`) stream over a PTY into `locationd`; verify WGS-84 `distanceFromLocation:` matches Karney reference within `< 0.01 m`, `CLCircularRegion` fires `didEnterRegion:`/`didExitRegion:` with hysteresis, and a loopback HTTP mock Photon server resolves `CLGeocoder` forward/reverse queries.
   - **`P8-PIM-2` (`MapKit`):** Bundle a tiny `< 250 KB` offline `.pmtiles` + `.mbtiles` fixture (covering a 4-tile city bbox) and a loopback Python HTTP server serving mock Photon `/api` and Valhalla `/route` JSON; verify `MKMapPoint`/`MKCoordinateRegion` round-trip accuracy, `MKMapSnapshotter` non-blank PNG output, `MKLocalSearch` + `MKDirections` parsing, and pan/zoom/callout interaction.
   - **`P8-PIM-3` & `P8-PIM-4` (`Contacts` + `EventKit`):** Spin up an in-test Python loopback RFC 6352 CardDAV / RFC 4791 CalDAV HTTP server (supporting `PROPFIND`, `REPORT`, `PUT` with `ETag`/`If-Match`, `DELETE`, and RFC 6578 `sync-token`) on `127.0.0.1`; verify full CRUD, `CNContactVCardSerialization` RFC 6350 round-trip (including UTF-8, folded lines, and embedded PNG photo), `CNChangeHistoryFetchRequest` delta replay, `libical` `RRULE` expansion across DST transitions + `EXDATE` + detached `RECURRENCE-ID`, `EKAlarm` delivery to `usernoted`, and cross-process `distnoted` notification delivery (`FAILS=0`).
3. **Mandatory `>= 2`-Pass `2x` Retina Light & Dark QMP Visual Critique (`P8-PIM-2` & `P8-PIM-3`):**
   - Boot QEMU (`arm64` HVF + `amd64` TCG), capture `2x` Retina Light and Dark QMP PNG screenshots of (a) `MKMapView` with rendered MVT/raster tiles, polyline/polygon overlays, marker pin + open Harmony callout popover, and HUD controls (zoom/compass/scale), and (b) `CNContactPicker` popover + `CNContactViewController` detail card.
   - Visually inspect every screenshot against `/Users/ariya/eden-os/desktop-mockup.jpeg` and Harmony standards (checking Retina crispness, contrast, Blur-OFF surface polish, Phosphor vector icon alignment, and zero clipping/overlaps), documenting concrete defects and running at least 2 critique-and-fix passes before sign-off.
4. **Unmodified Permissive macOS Smoke Targets:**
   - **WebKit / Electron Geolocation Smoke (`P8-PIM-1`):** Run an unmodified `WKWebView` / Chromium page calling `navigator.geolocation.getCurrentPosition()` against `eden-location-ctl set --lat 37.3346 --lon -122.0090` and verify exact coordinate propagation without TCC prompts.
   - **Native macOS PIM/Map App Smoke (`P8-PIM-2..4`):** Compile and run an unmodified MIT/BSD macOS AppKit/Swift sample app (e.g., Apple-ABI `MapKit` annotation/directions viewer and a permissive Swift/ObjC `EventKit`/`Contacts` CLI/GUI agenda tool such as `icalBuddy`-equivalent / MIT `Events` viewer compiled against stock `MacOSX.sdk`) directly on EdenOS (`arm64` + `amd64`) with zero source changes.
