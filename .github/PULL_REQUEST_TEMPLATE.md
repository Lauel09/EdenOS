## What and why

<!-- One logical change. What defect or gap does this close, in one or
     two sentences? Link the issue/log line that nominated it. -->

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

<!-- Every fix/feature ships with a probe under tools/tests/ plus its
     host output. Compare per check, never by totals. -->

- Probe: `tools/tests/<probe>`
- Full suite: `tools/tests/run-tests.sh` <!-- PASS / output -->

Strict pass criteria (AGENTS.md): a behavior claim is only **passed**
when the probe passes on BOTH the actual macOS host machine AND the
EdenOS VM, with per-check outputs matching. Host-only tooling tests
must be labelled host-only and never count as parity.

- [ ] macOS actual machine: <!-- command + per-check results -->
- [ ] EdenOS VM: <!-- command + per-check results, diffs vs host -->
- [ ] Host-only tooling exception (if used): <!-- why it cannot run in guest -->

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
- [ ] If an AI tool wrote/reviewed part of this: noted above, and the
      commit message ends with `Co-Authored-By: <model name>`
