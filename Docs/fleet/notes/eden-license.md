---
name: eden-license
description: User chose MPL-2.0 (2026-12-13) for Eden-original files; not GPL/AGPL/APSL/EUPL/custom
metadata:
  type: project
---
2026-12-13: Eden-original files are MPL-2.0 (commit cdbbd9f121: LICENSES/MPL-2.0.txt, LICENSES.md, AGENTS.md zone row, README, preamble rule). New files start with `SPDX-License-Identifier: MPL-2.0`, then contributor name, contributor email and year written (2026-12-25, format in `CONTRIBUTING.md`); imported Apple/FreeBSD/ravynOS/third-party files keep their license. No "Incompatible With Secondary Licenses" notice. DCO sign-off for outside contributions.
**Why:** user wants "use freely, modified Eden files stay open under our license"; rejected AGPL (APSL-incompatible, scares apps), APSL (Apple's), EUPL (MPL escape hatch, Belgian law), custom license.
**How to apply:** pending: add SPDX headers to existing Eden-original files once lanes stop editing them (not done yet).
