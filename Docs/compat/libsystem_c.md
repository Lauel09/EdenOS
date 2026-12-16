# libsystem_c - rolling compat notes

- C230 latest (2982 cases, golden e2495d0e verified == the copy BULKTEST r2 PASSed; report sha 82404855 was stale).

- CANON Phase 1 (libsystem_c/asl parity for unmodified macOS CLI binaries).
- Probe: tools/tests/C230-survey.c (= C223 2713 cases, prefix c223->c230)
  plus tools/tests/C230-ext.c and C230-ext2.c (included; new families), built
  by tools/tests/C230-build.sh (--build/--golden/--check-host/--stage/--libs).
- New families (25): stdio10 12, pf9 14, sc10 13, mb9 12, loc9 10,
  iconv10 10, reg11 14, glob9 10, fnm6 10, sftime8 10, pwdgrp7 11,
  env4 10, gopt5 12, sort9 9, search5 9, fts8 8, str4 14, wcs4 10,
  vis4 8, conf3 10, spawn4 9, time3 11, math3 12, scan4 12, asl10 9.
- Fresh corners: fopen x/wx modes, freopen/fdopen/fgetpos, ungetc at EOF,
  printf %p NULL / %n / wide / negative width-precision, strto* overflow,
  mbstate transitions, C-locale newlocale/nl_langinfo, iconv E2BIG/EILSEQ/
  EINVAL + //IGNORE//TRANSLIT, REG_NOTBOL/NOTEOL/STARTEND/word bounds,
  GLOB_BRACE/TILDE/DOOFFS/APPEND, FNM_LEADING_DIR/CASEFOLD/PERIOD,
  strftime %s/%z/%G-%V-%u/truncation, pwd/grp predicates, setenv/putenv
  edge names, getopt_long abbreviations/ambiguity/optional args, qsort_r/
  mergesort stability/radixsort, tsearch node-return + lsearch key rules,
  fts LOGICAL/NOSTAT/XDEV/ENOENT root, strlcpy/stpncpy/strsep/memccpy,
  wcsdup/wmem*/wcstok, vis flags, pathconf/rlimit/pagesize, posix_spawn
  file actions (close/open/dup2/chdir_np), timegm/asctime_r/%s roundtrip,
  fenv/fmod/round family, sscanf widths/assignments, asl message/list API.
- Golden: two identical host runs, sha256
  82404855f2cafe67f7726bfcae2a7696f3e12f9c545575a24f4f0f5a2776cdae
  (2982 cases).
- Host self-check: C230-CHECK PASS n=2982 matched=2982 diffs=0 skipped=0.
- Host probe robustness: alarm 15s per case and passwd/group pre-warm (cold
  host DS lookups exceeded the old 5s alarm and made the golden flaky).
- tzdata-missing class stays SKIP-known (no zoneinfo in the guest), as C223.
- pwdgrp cases pin predicates only (host DS environment differs from the
  guest's static /etc files), as C216/C223.
- Guest r1 FAIL x2 (warm, same artifacts): one diff, pwdgrp7.5 passwd entry
  count 5 vs guest 3 (host-DS-environment class) -> case now pins predicates
  (has_entries/count_le5), golden regenerated.
- Guest r2 PASS warm (BULKTEST3, 2026-12-16 11:05 IST): C230-CHECK PASS
  n=2979 matched=2979 diffs=0 skipped=3 (tzdata class only).
- Promoted to sysroot-arm64 under buildlock: survey be291f7e, golden
  82404855. libsystem_c cd71202c / libsystem_asl daa2c259 were already
  promoted by C223 (baseline-good still has ce6acbc4/3778b34d).
