Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: host observation on macOS 26.0 (25A354), Apple silicon arm64, using Apple-host tools (`find`, `plutil`, `file`, `otool`, `lipo`, `xxd`) over `.app` bundles under `/Applications` and `/System/Applications`; SDK header `mach-o/loader.h` in all five installed macOS SDKs for the Mach-O platform constants. Contains no Apple code.

# Resource formats in real Mac app bundles — survey (facts only)

## Method and scope

This spec records **counts and observed facts only**; no resource file contents
are reproduced here. All raw survey data, scripts and notes live outside the
repository under `/Users/ariya/Documents/ravyn-os-test/re/R4/survey/`.

- Host: macOS 26.0 (25A354), arm64. Survey run on 2026-11-27.
- [H1] 224 `.app` paths were found at any depth under `/Applications` (156:
  142 real directories plus 14 symlinks to directories) and
  `/System/Applications` (68 real directories). `find -type d` alone therefore
  reports 210. 112 of the 224 are nested inside another `.app`
  (helper apps, plug-ins, apps inside `.framework` bundles and two
  `(A Document Being Saved By Sparkle…)` staging folders), leaving 112
  outermost apps. All 224 are included in the "ALL" counts; the "OUTER"
  counts use only the 112 outermost apps.
- [H2] Resource files were counted under each app's `Contents/Resources` tree
  and under every `Resources` directory found inside an embedded
  `*.framework` under `Contents` (symlink-duplicated directories counted
  once per app by resolved path). Symbolic links were not followed.
- [H3] Classification: a `.nib` **directory** and a `.nib` **file** are counted
  separately (directory form vs flat compiled archive); `Assets.car` is
  counted by exact name, other `.car` files separately; a `.strings` file is
  "binary plist" when its first eight bytes are `bplist00`, otherwise
  "text" (empty files would be a third case; none were observed). Other
  kinds are counted by lower-cased filename extension.
- [H4] Info.plist keys were read from `Contents/Info.plist` with the host
  property-list parser; 223 of 224 apps had a parsable plist. Percentages
  below use 223 as the denominator. The one exception was
  `/Applications/Teamfight Tactics (PBE).app`.
- [H5] Main executable was taken from `CFBundleExecutable`, else the first
  regular file in `Contents/MacOS`. 220 of 224 apps yielded load-command
  data. The four without it were the three
  `(A Document Being Saved By Sparkle…)/WhatsApp.app` staging copies and
  `/Applications/Teamfight Tactics (PBE).app`.
- [H6] Architecture slices come from `lipo -archs`. For each slice,
  `otool -arch <arch> -l` load commands were parsed by command type:
  `LC_BUILD_VERSION` (`platform`, `minos`, `sdk`), legacy
  `LC_VERSION_MIN_MACOSX` (`version`, `sdk`), the dylib-loading commands
  (`LC_LOAD_DYLIB`, `LC_LOAD_WEAK_DYLIB`, `LC_REEXPORT_DYLIB`,
  `LC_LOAD_UPWARD_DYLIB`, `LC_LAZY_LOAD_DYLIB`) and `LC_LOAD_DYLINKER`.
  "Apps linking X" counts each app once even if several slices or commands
  name X.
- [S1] SDK: `PLATFORM_MACOS` is 1 and `PLATFORM_MACCATALYST` is 6
  (`/Library/Developer/CommandLineTools/SDKs/*/usr/include/mach-o/loader.h`,
  checked in MacOSX.sdk, MacOSX15.sdk, MacOSX15.5.sdk, MacOSX26.sdk and
  MacOSX26.0.sdk).

Evidence key: **[H]** host file/tool observation; **[S]** SDK header.

## 1. Resource kinds

Counts are total files/directories matching the kind across all counted apps;
"apps" is the number of distinct apps containing at least one. [H2][H3]

| Kind | Files (ALL 224) | Apps (ALL) | Files (OUTER 112) | Apps (OUTER) |
|---|---:|---:|---:|---:|
| `.strings`, binary plist | 113039 | 40 | 111895 | 30 |
| `.strings`, text | 4557 | 53 | 3977 | 27 |
| `.nib` file (flat) | 4505 | 126 | 4395 | 83 |
| `.nib` directory | 175 | 20 | 172 | 17 |
| `.storyboardc` directory | 51 | 24 | 50 | 23 |
| `Assets.car` | 138 | 105 | 130 | 97 |
| other `.car` | 18 | 7 | 18 | 7 |
| `.icns` | 458 | 135 | 419 | 106 |
| `.stringsdict` | 165 | 5 | 165 | 5 |
| `.loctable` | 1006 | 67 | 966 | 65 |
| `.xcprivacy` | 11 | 5 | 10 | 4 |
| `.metallib` | 24 | 9 | 24 | 9 |
| `.mom` file | 1012 | 7 | 1012 | 7 |
| `.mom`/`.momd` directory | 71 | 6 | 71 | 6 |
| `.lproj` directory | 12417 | 147 | 11595 | 108 |
| `.png` | 7047 | 42 | 7045 | 40 |

Other frequent kinds by file count across ALL apps [H3]: `.js` 11556,
`.resjson` 7490, `.json` 3445, `.plist` 2848, no extension 2716, `.xml` 2617,
`.pak` 2027, `.css` 1181, `.svg` 1111, `.map` 1048, `.ttf` 979, `.htm` 879,
`.mjs` 870, `.pdf` 480, `.txt` 474, `.rtf` 409, `.tiff` 395, `.html` 301,
`.woff2` 110. Less frequent but present: `.scpt` 11, `.sdef` 26,
`.intentdefinition` 9, `.metal` 1.

Distribution facts [H3]:

- The 113039 binary-plist `.strings` files are concentrated: Microsoft Word
  (38920), Excel (26797), PowerPoint (23556) and OneNote (16958) account for
  106231 of them. Flat `.nib` files are likewise led by AirPort Utility
  (1348), Microsoft Excel (340), Microsoft Word (328) and TeXShop (276).
- `.loctable` is concentrated in first-party apps: Photos (92), Notes (79),
  Mail (70) and Preview (56) are the four largest.
- `.stringsdict` is concentrated too: TV, Reminders, Music and App Store have
  41 each.
- 45 of the 224 apps contain `Contents/Frameworks/*.framework`; 383 such
  framework bundles exist in total [H2].
- Ranked by **apps containing the kind** rather than file count, the leading
  resource readers needed are: `.lproj` localization directories (147),
  `.icns` (135), flat `.nib` (126), `Assets.car` (105), `.storyboardc`
  directories (24), `.nib` directories (20), `.strings` text (53) and binary
  (40), `.loctable` (67), `.png` (42). [H2][H3]

## 2. Info.plist keys used by at least 10% of apps

Denominator: 223 apps with a parsable `Contents/Info.plist` [H4].
48 keys meet the 10% threshold (≥23 apps).

| Key | Apps | Share |
|---|---:|---:|
| CFBundleIdentifier | 223 | 100.0% |
| CFBundlePackageType | 223 | 100.0% |
| CFBundleExecutable | 215 | 96.4% |
| CFBundleVersion | 211 | 94.6% |
| DTSDKBuild | 210 | 94.2% |
| DTSDKName | 210 | 94.2% |
| DTXcode | 210 | 94.2% |
| DTXcodeBuild | 210 | 94.2% |
| DTCompiler | 206 | 92.4% |
| CFBundleName | 205 | 91.9% |
| CFBundleInfoDictionaryVersion | 190 | 85.2% |
| CFBundleShortVersionString | 190 | 85.2% |
| LSMinimumSystemVersion | 189 | 84.8% |
| CFBundleDevelopmentRegion | 180 | 80.7% |
| CFBundleSupportedPlatforms | 153 | 68.6% |
| DTPlatformBuild | 152 | 68.2% |
| DTPlatformName | 152 | 68.2% |
| DTPlatformVersion | 152 | 68.2% |
| BuildMachineOSBuild | 148 | 66.4% |
| CFBundleIconFile | 141 | 63.2% |
| CFBundleSignature | 140 | 62.8% |
| CFBundleDisplayName | 136 | 61.0% |
| NSPrincipalClass | 132 | 59.2% |
| LSApplicationCategoryType | 126 | 56.5% |
| LSUIElement | 108 | 48.4% |
| CFBundleIconName | 103 | 46.2% |
| NSHumanReadableCopyright | 97 | 43.5% |
| NSMainNibFile | 82 | 36.8% |
| NSSupportsAutomaticGraphicsSwitching | 74 | 33.2% |
| CFBundleURLTypes | 73 | 32.7% |
| CFBundleDocumentTypes | 70 | 31.4% |
| CFBundleHelpBookName | 64 | 28.7% |
| CFBundleHelpBookFolder | 62 | 27.8% |
| UTExportedTypeDeclarations | 56 | 25.1% |
| LSEnvironment | 56 | 25.1% |
| NSAppleScriptEnabled | 46 | 20.6% |
| HPDHelpProjectIdentifier | 46 | 20.6% |
| NSAppTransportSecurity | 44 | 19.7% |
| NSSupportsSuddenTermination | 42 | 18.8% |
| LSHasLocalizedDisplayName | 40 | 17.9% |
| NSUserActivityTypes | 34 | 15.2% |
| NSCameraUsageDescription | 31 | 13.9% |
| NSMicrophoneUsageDescription | 30 | 13.5% |
| OSAScriptingDefinition | 26 | 11.7% |
| LSFileQuarantineEnabled | 25 | 11.2% |
| NSSupportsAutomaticTermination | 24 | 10.8% |
| CFBundleLocalizations | 24 | 10.8% |
| NSAccentColorName | 23 | 10.3% |

## 3. Main-binary Mach-O facts

Based on 220 app main binaries [H5][H6].

### 3.1 Slices and platform

- Architecture slices (counted per binary, so a fat binary contributes two):
  x86_64 167, arm64 143, arm64e 69 [H6].
- 159 binaries have two slices; 61 have one [H6].
- `LC_BUILD_VERSION` platform values: 1 (`PLATFORM_MACOS`) in 254 arch
  blocks, 6 (`PLATFORM_MACCATALYST`) in 32 [H6][S1]. 16 apps are platform 6
  in every slice: Books, Clock, FaceTime, FindMy, Home, Journal, Maps,
  Messages, News, Phone, Podcasts, Stocks, VoiceMemos, Weather, WeatherMenu
  and WhatsApp [H6]. Those 16 link `UIKit` (34 arch blocks) [H6].
- `LC_LOAD_DYLINKER` names `/usr/lib/dyld` in all 331 arch blocks that carry
  that command [H6].

### 3.2 Deployment target and SDK

Values are from `LC_BUILD_VERSION`; counts are per arch block [H6].

| Version | x86_64 | arm64 | arm64e | Total |
|---|---:|---:|---:|---:|
| 10.14 | 5 | 0 | 0 | 5 |
| 10.15 | 6 | 0 | 0 | 6 |
| 11.0 | 6 | 63 | 0 | 69 |
| 12.0 | 7 | 13 | 0 | 20 |
| 13.0 | 14 | 22 | 0 | 36 |
| 13.2 | 1 | 1 | 0 | 2 |
| 13.5 | 2 | 2 | 0 | 4 |
| 15.0 | 0 | 1 | 0 | 1 |
| 15.2 | 1 | 1 | 0 | 2 |
| 15.4 | 1 | 1 | 0 | 2 |
| 26.0 | 69 | 1 | 69 | 139 |

SDK values, per arch block [H6]:

| Version | x86_64 | arm64 | arm64e | Total |
|---|---:|---:|---:|---:|
| 11.1 | 11 | 13 | 0 | 24 |
| 12.0 | 1 | 1 | 0 | 2 |
| 12.1 | 5 | 5 | 0 | 10 |
| 12.3 | 7 | 9 | 0 | 16 |
| 13.3 | 1 | 1 | 0 | 2 |
| 14.2 | 7 | 7 | 0 | 14 |
| 14.5 | 1 | 1 | 0 | 2 |
| 15.1 | 13 | 6 | 0 | 19 |
| 15.2 | 1 | 1 | 0 | 2 |
| 15.5 | 16 | 17 | 0 | 33 |
| 26.0 | 72 | 8 | 69 | 149 |
| 26.1 | 0 | 1 | 0 | 1 |
| 26.2 | 4 | 6 | 0 | 10 |
| 26.4 | 1 | 1 | 0 | 2 |
| 26.5 | 11 | 20 | 0 | 31 |
| 27.0 | 6 | 8 | 0 | 14 |

Legacy `LC_VERSION_MIN_MACOSX` (still present in 45 arch blocks) carries
`version` 10.13 in 31 blocks, 10.9 in 8, 10.7 in 3, and 10.12, 10.10 and
10.11 in one each [H6].

10 of the 220 binaries have slices that disagree on the deployment target:
CrossOver, Firefox and its five helper apps, and the four Microsoft Error
Reporting helpers (inside Excel, OneNote, PowerPoint and Word). In each case
the arm64 slice declares 11.0 and the x86_64 slice declares 10.14 or 10.15;
the SDK value agrees across the two slices [H6].

### 3.3 Linked libraries ranked

Number of apps whose main binary links the image (deduplicated across slices
and load commands), ALL 224 apps [H6]:

| Apps | Image basename |
|---:|---|
| 182 | libSystem.B.dylib |
| 152 | Foundation |
| 151 | CoreFoundation |
| 151 | libobjc.A.dylib |
| 140 | AppKit |
| 100 | CoreServices |
| 88 | Security |
| 86 | CoreGraphics |
| 82 | ApplicationServices |
| 78 | Cocoa |
| 62 | libswiftDispatch.dylib |
| 62 | libswiftCore.dylib |
| 62 | libswiftObjectiveC.dylib |
| 62 | libswiftos.dylib |
| 62 | libswiftXPC.dylib |
| 62 | libswiftCoreFoundation.dylib |
| 62 | libswiftIOKit.dylib |
| 61 | libswiftCoreImage.dylib |
| 61 | libswiftOSLog.dylib |
| 61 | libswiftQuartzCore.dylib |
| 61 | libswiftMetal.dylib |
| 60 | libswiftUniformTypeIdentifiers.dylib |
| 58 | QuartzCore |
| 58 | libswiftsimd.dylib |
| 56 | UniformTypeIdentifiers |
| 53 | libc++.1.dylib |
| 51 | libswiftSpatial.dylib |
| 50 | libswift_Builtin_float.dylib |
| 49 | libswift_Concurrency.dylib |
| 46 | IOKit |
| 45 | libswiftCoreAudio.dylib |
| 44 | SwiftUI |
| 44 | libswiftAccelerate.dylib |
| 43 | libswiftCoreLocation.dylib |
| 42 | SystemConfiguration |
| 42 | libswiftCoreMIDI.dylib |
| 41 | libswiftCoreMedia.dylib |
| 39 | libswiftAVFoundation.dylib |
| 37 | libswiftIntents.dylib |
| 35 | Combine |
| 34 | CoreText |
| 33 | libswiftCompression.dylib |
| 31 | ImageIO |
| 30 | Carbon |
| 30 | AVFoundation |

For the 112 outermost apps the leading images are libSystem.B.dylib 108,
Foundation 92, libobjc.A.dylib 91, CoreFoundation 90, AppKit 83,
CoreGraphics 70, CoreServices 62, libswiftDispatch.dylib 57,
libswiftCore.dylib 57, QuartzCore 53, Security 41, Cocoa 41, SwiftUI 40,
UniformTypeIdentifiers 33, IOKit 33 [H6]. The full ranked lists for both sets are
in `re/R4/survey/macho2_summary.txt` (outside the repository).

## 4. INFO_NEEDED

None for the facts requested. The three staging copies named in [H5] and
`/Applications/Teamfight Tactics (PBE).app` have no usable `Contents/MacOS`
main binary on this host, so no Mach-O facts are asserted for them; that is
an observed limitation, not a format gap. Which of the counted formats to
implement first is a planning decision and is not asserted here.
