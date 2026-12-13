---
name: freedom-policy
description: User 2026-12-13 — EdenOS must not inherit macOS lockdown (code-signing, Gatekeeper, SIP, TCC enforcement); APIs exist and answer allowed
metadata:
  type: project
---
EdenOS does not enforce macOS restrictions: no code-signing enforcement (unsigned/ad-hoc/modified binaries and exec pages run), no Gatekeeper/quarantine/notarization, no SIP/sealed system, no TCC blocking the owner, no entitlement gating for root. APIs (codesign, csops, SecCode, spctl) stay for binary compat and answer valid/allowed. Parity diffs where macOS refuses and Eden allows = intended "FREEDOM" diffs. In AGENTS.md "Freedom policy", CANON Diagnosis, preamble, coord.txt (commit after cdbbd9f121).
**Why:** user: these restrictions "make macOS unusable for a free man".
**How to apply:** reject/revert any lane work adding such enforcement (C20 was told to revert its kern_mman.c unsigned-exec EPERM). Relates to [[macos-binary-compat]].
