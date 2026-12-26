## What and why

<!-- One logical change. What defect or gap does this close, in one or
     two sentences? Link the issue/log line that nominated it. -->

<!-- Link the issue: "Fixes #N" if this pull request completes it,
     "Part of #N" if more work remains. -->

## Sources for every Apple fact

<!-- Name the source for each ABI/layout/constant/behavior claim, per
     AGENTS.md "Sources of truth". Delete rows that do not apply. -->

- SDK: `<header>`
- Apple: `<project>-<version>/<file>`
- host probe: `tools/tests/<probe>`
- spec: `Docs/specs/<file>`
- `INFO_NEEDED: <fact> (sources tried: ...)` — if any fact has no source,
  state the gap here instead of guessing.

## Tests

<!-- Every fix/feature ships with a probe under tools/tests/ emitting
     CHECK <key>: <value> lines. Compare per check, never by totals, and
     always compare the SAME architecture on both sides (arm64 vs arm64,
     or x86_64/amd64 vs amd64). Generate the table with:
       python3 tools/tests/compare-parity.py --arch <arm64|x86_64> <macos-<arch>.txt> <eden-before.txt> <eden-after.txt> -->

- Probe: `tools/tests/<probe>`
- Full suite: `tools/tests/run-tests.sh` <!-- PASS / output -->

Strict pass criteria (AGENTS.md): a behavior claim is only **passed**
when the probe passes on BOTH macOS (either a real Mac or the
`macOS reference probes` GitHub Actions job, with exact macOS version
and run link) AND the EdenOS VM on the **same architecture**, with
per-check outputs matching and no failing macOS checks or duplicate
`CHECK` names. Host-only tooling tests must be labelled host-only and
never count as parity.

- [ ] macOS reference (real Mac or `macos-reference` Actions run): <!-- macOS version + build, arch, command or Actions run link -->
- [ ] EdenOS VM before & after (same architecture as macOS reference): <!-- arch, command + per-check results -->
- [ ] Host-only tooling exception (if used): <!-- why it cannot run in guest -->

| Check | macOS (<arch>) | EdenOS before (<arch>) | EdenOS after (<arch>) | Match |
|---|---|---|---|---|
| <!-- check_name --> | <!-- macOS value --> | <!-- before value --> | <!-- after value --> | <!-- PASS/DIFF/MISSING/MACOS FAILED --> |

## File headers

- [ ] Every new EdenOS file starts with the license, contributor name,
      contributor email and year (`CONTRIBUTING.md`, "File header").

## Contributor terms

- [ ] I agree to `CONTRIBUTOR-TERMS.md`, and every commit has my sign-off
      (`git commit -s`). <!-- Not needed for the maintainer. -->

## Build impact

- Stage/arch affected: <!-- Developer|Kernel|Libraries|BSD|world, TARGET_ARCH -->
- Host guard needed? <!-- macbuild: prefix + Darwin guard if macOS-only -->
- Toolchain rebuild triggered? <!-- only if Developer/** changed -->

## Checklist

- [ ] Smallest correct change; no unrelated refactors or reformatting
      of vendored (APSL/BSD/Apache) code
- [ ] No build products, images, screenshots, or raw logs committed
- [ ] License notices preserved (`LICENSES.md` map stays accurate)
- [ ] No `Co-Authored-By:` or AI tool attribution trailers in commits
      (`AGENTS.md` forbids them and `tools/fleet/hooks/commit-msg`
      strips them; note any AI assistance factually above if relevant)
