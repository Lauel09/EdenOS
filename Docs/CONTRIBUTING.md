# Contributing to ravynOS

Thank you for considering contributing to the ravynOS project! It's people like you who will make this project thrive.

Following these guidelines helps communicate that you respect the time of the project developers. In return, they should reciprocate that respect in addressing your issue, assessing changes, and helping you finalize your Pull Requests.

### Code of Conduct

We expect everyone interacting with this project to adhere to the [Contributor Covenant](CODE_OF_CONDUCT.md).

### How can I contribute?

As an open-source project, we love receiving contributions from our community - you! There are so many ways to help out, from writing documentation or tutorials, testing and submitting bug reports, creating art assets, answering user questions, editing wiki pages, and writing code in the project itself.

As of October 2025, these are the top priorities:
* System build wrangling - bringing in third-party sources to the system tree, packaging stuff into Frameworks, etc
* Getting Darwin code to build/boot
* Ongoing work on the desktop shell: WindowServer, LoginWindow, SystemUIServer (implementing MenuExtras, StatusItems), Dock, Filer
* Continue updating the Cocoa frameworks to add missing features and update existing ones
* Replace CoreFoundation with the one from Swift 

Some other ideas for code contributions can be found on our [Project Wish List](https://wiki.ravynos.com/project-wish-list) and [Roadmap](https://wiki.ravynos.com/roadmap) pages, or by looking through the [open issues](https://github.com/ravynsoft/ravynos/issues).

The skills we need immediately are: *C/C++, Objective-C, x86-64 assembly, linker/toolchain, Darwin kernel and driver (kext) programming, graphics programming*.


### Join the community

Join us on Discord or Matrix (see [README.md](README.md)) to meet other users and developers.

### Reporting Issues

If you have found a security issue, please _do not_ open a GitHub issue. Please email zoe@pixin.net ([PGP key](https://pixin.net/zoe.asc)) instead.

For everything else, please first check the [open issues](https://github.com/ravynsoft/ravynos/issues) to make sure it doesn't already exist. If it does, you can add a "me too" comment with additional information or give it a "+1" response to bump the priority. If not, please log a new issue giving as much detail as you can how to reproduce the problem.

### Ground rules

Please don't submit general questions or support requests to the issue tracker. There are [discussion boards](https://github.com/ravynsoft/ravynos/discussions) for that, or ask on the Discord or Matrix channels.

Follow the code of conduct.

New EdenOS files are under MPL-2.0, or GPL-3.0 in Atlas, Pulse and Beacon. See [CONTRIBUTING.md](../CONTRIBUTING.md) and the [contributor terms](../CONTRIBUTOR-TERMS.md).

### Parity & pass criteria

Per [AGENTS.md](../AGENTS.md), every behavior change needs a probe under `tools/tests/` emitting `CHECK <key>: <value>` lines that passes on macOS first and then on EdenOS, compared per check (never by totals). macOS reference results are accepted from either a real Mac or the `.github/workflows/macos-reference.yml` GitHub Actions job (include the exact macOS version/build and run link). Commits must not include `Co-Authored-By:` or AI tool trailers (`tools/fleet/hooks/commit-msg` strips them).

### Contributing without a Mac

For command-line probes, add `/* EDEN-MACOS-REF: <optional clang flags> */` in the first 40 lines of the probe and let the PR's `macOS reference probes` job produce the macOS reference output (`*.macos-arm64.txt` and `*.macos-x86_64.txt`) and run link. A first-time contributor's workflow run may wait for a maintainer to approve it before it starts. Run the probe in EdenOS before and after your fix, **compare the same architecture on both sides** (`arm64` vs `arm64`, or `x86_64` vs EdenOS `amd64`), and paste the Markdown table from `python3 tools/tests/compare-parity.py --arch <arm64|x86_64> <macos-<arch>.txt> <eden-before.txt> <eden-after.txt>` into the PR.

Limits: GUI checks (screenshots, clicks, typing) need a maintainer or contributor with a Mac, and hardware changes need real hardware. Full EdenOS build and boot on a Linux PC is not yet proven.

If you have _ever_ seen Apple's proprietary code (not APSL-licensed or other open-source stuff) then you may *not* contribute code to ravynOS. Sorry :( However, you may be able to contribute in other ways!

Have fun and do great things!
