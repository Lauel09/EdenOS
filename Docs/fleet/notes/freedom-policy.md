---
name: freedom-policy
description: User 2026-12-13 / 2026-12-21 — User-first Freedom & Privacy spirit: no macOS lockdown (Gatekeeper/SIP/AMFI/TCC), and every privacy-/safety-/AI-sensitive feature is strictly OFF / opt-in by default
metadata:
  type: project
---
EdenOS works on the principle of **Freedom**: users do what **they** want, never what we or the software want. By default, EdenOS is strictly user-centric, freedom-centric, and privacy-centric, while keeping all features and full power available whenever the user chooses to opt in:
1. **No lockdown:** No code-signing enforcement (unsigned/ad-hoc/modified binaries and exec pages run), no Gatekeeper/quarantine/notarization, no SIP/sealed system, no TCC blocking the owner, no entitlement gating for root. APIs (`codesign`, `csops`, `SecCode`, `spctl`) stay for binary compat and answer valid/allowed. Parity diffs where macOS refuses and Eden allows = intended `FREEDOM` diffs.
2. **Privacy-first & opt-in-only by default:** Every feature that can affect user privacy, safety, or autonomy (SwiftUI/`FoundationModels` AI, local LLMs, Location Services, telemetry, cloud sync, model/pack downloads, heavy compositing) remains available for full power and app compatibility, but MUST be **strictly OFF / opt-in by default** — zero cloud phone-home, zero silent downloads, zero nagging.
**Why:** user: lockdown restrictions "make macOS unusable for a free man"; and EdenOS is a user-first OS where top privacy and freedom are the default, and extra power is always the user's explicit opt-in choice.
**How to apply:** reject/revert any lane work adding macOS lockdown enforcement OR turning on AI/location/telemetry/cloud/privacy-sensitive features by default. Recorded in `AGENTS.md`, `README.md`, `GEMINI.md`, `director.sh`, `router.py`, and `ROADMAP.md`. Relates to [[macos-binary-compat]].
