# Command Line Tools: xcrun and xcode-select

- Implementations: tools/clt/xcrun and tools/clt/xcode-select (strict Denim, repo-local packages); clt-install.sh stages them at <root>/usr/bin with the CLT payload.
- Layout: /Library/Developer/CommandLineTools (CLT) with usr/bin and SDKs/MacOSX.sdk; /var/db/xcode_select_link and $DEVELOPER_DIR override the active developer dir.
- Tool search order (first executable wins): <toolchain>/usr/bin, <sdk>/usr/bin, <platform>/Developer/usr/bin, <devdir>/usr/bin, then $PATH. Every candidate must be a regular executable (real_path + exec bit), never a bare exists check.
- Toolchain: --toolchain, else the first entry of $TOOLCHAINS (comma list), else XcodeDefault; path <devdir>/Toolchains/<name>.xctoolchain.
- SDK: --sdk beats $SDKROOT beats the newest SDKs/*.sdk; "macosx" means newest, "macosx<N>" matches SDKSettings Version.
- Platform: derived from the SDK path (<devdir>/Platforms/<P>.platform/...), else MacOSX.platform.
- Cache: $TMPDIR/xcrun_db, one `tool|sdk|toolchain|devdir` entry per line; -n bypasses it, -k removes it, entries are revalidated (executable) before use. Env xcrun_verbose, xcrun_nocache and xcrun_log equal the flags.
- -v trace: PATH, SDKROOT, TOOLCHAINS, DEVELOPER_DIR, xcrun_db, database key, per-dir searching, and cache lookup resolved.
- Running a tool sets SDKROOT to the selected SDK path.
- xcode-select: -p prints $DEVELOPER_DIR, else the /var/db link, else Xcode, else the CLT path; -s validates <path>/Contents/Developer or a CLT path (also a versioned CLT dir) and needs root; -r needs root.
- Versioned CLT installs: --install reads $XCODE_SELECT_CLT_URL (http(s) URL, file:// or plain path), extracts .zip (ditto on macOS, else unzip) or .tar* archives, installs to $XCODE_SELECT_CLT_PREFIX/CommandLineTools-<version> (prefix default /Library/Developer), and points the CommandLineTools symlink at it. --list prints `version path (active)`; --switch-version <v> re-points the symlink. A real (non-symlink) CommandLineTools directory is never replaced: use -s <versioned dir>.
- Probe: tools/tests/D8-probe.sh [host|guest]; host mode builds both Denim tools, guest mode uses /usr/bin. Regression: tools/tests/D4-probe.sh host.
- Machine assumptions: none beyond a POSIX host with /bin/sh; the CLT paths are absolute by design (same as macOS).
