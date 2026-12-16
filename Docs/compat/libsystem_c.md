# libsystem_c - rolling compat notes

- C261 latest (3585 cases = C256 3465 + 120 new in 10 families); guest r1
  PASS warm (BULKTEST2/BULKTEST, 2026-12-16 22:08/22:10).

## C261 (latest)

- Probe tools/tests/C261-survey.c includes the C256 corpus (main renamed)
  and adds stdio15 12, string8 12, wchar9 12, locale15 13, glob14 13,
  time8 13, scanf9 13, ndbm4 10, regex15 13, sym1 9; built by
  tools/tests/C261-build.sh.
- sym1 pins libSystem symbol presence via dlsym for the families the
  earlier lanes called missing: memmove/strlcpy/bcmp/bzero/memset_pattern*
  resolve through xcodescripts/alias.list aliases; memrchr and dbm_pagfno
  are absent on the macOS host too, so their absence in the guest is parity,
  not a gap.
- Host quirk pinned by glob14.2: macOS glob(3) returns GLOB_NOMATCH for
  patterns with POSIX classes ("*[[:digit:]]") although fnmatch matches
  them; a guest that matches is a real difference, not a probe bug.
- Corners: fread item counts, ungetc+fseek, fgetpos/fsetpos, SEEK_END/CUR,
  unbuffered ftell, late setvbuf, freopen append, snprintf precision and
  flags, fscanf %n, vfprintf, fgets embedded NUL; stpcpy, strcasestr,
  strnlen, memmove overlap, strsep trailing, strtok leading, strlcpy/strlcat
  truncation, strcoll/strxfrm, memcmp high bytes, strchr/strrchr NUL,
  strdup/strndup, strtok_r delimiter change; wcscasecmp/wcsncasecmp,
  wcsdup/wmemchr/wmemmove, wcstol/wcstoul overflow, wcstod/wcstof,
  wcrtomb/mbrlen/mbsinit, fwide, fputws/fgetws, swprintf truncation,
  open_wmemstream, wcsftime, wcscoll/wcsxfrm, wcschr NUL; setlocale query,
  bad locale name, newlocale/uselocale/nl_langinfo, duplocale nesting,
  C-locale nl_langinfo set, localeconv, strfmon, strtod hex, strtol edges,
  ctype high bytes, mblen/mbtowc, strftime_l, wcstod hex; glob "?", classes,
  NOSORT, MARK, NOCHECK, APPEND, DOOFFS padding, "**" vs "*", trailing
  slash, "./*", NOESCAPE, BRACE; strftime full set, week numbers, small
  buffers, strptime, mktime normalization, timegm vs mktime, gmtime_r/
  localtime_r, timespec_get, difftime/monotonic, asctime_r, pre-epoch,
  %I/%p/%z; scanf length modifiers, floats, scansets, suppression+%n, EOF
  returns, %c width, literal mismatch, int bases, %p roundtrip, whitespace,
  %n, %m allocation, field width; ndbm REPLACE insert, reopen, error state,
  dirfno, 512-byte key/3000-byte value, 20-key iteration, delete-all,
  replace shorter/longer, zero-length value, missing fetch; regex NOSUB
  untouched pmatch, NOTBOL/NOTEOL, BRE backrefs, classes, collating/
  equivalence, empty pattern, longest alternation, embedded NUL with
  STARTEND, nested groups, ICASE range, regerror, match loop, NEWLINE.
- Golden: two identical host runs, sha256 edc3921d (r1 PASS ran
  db757bcb); host self-check C261-CHECK PASS n=3585 matched=3585 diffs=0
  skipped=0.
- Guest result: r1 PASS warm (BULKTEST2 22:08 and BULKTEST 22:10,
  2026-12-16): C261-CHECK PASS n=3581 matched=3581 diffs=0 skipped=4
  (tzdata class + glob11.12 skips as root). All 120 new cases matched; no
  libsystem_c change was host-pinned.
- Diagnostics round: wchar9 endptr/fputws returns, time8 errno and
  regex15 comp code made explicit (golden unchanged, sha256 edc3921d).
- r2 FAIL: the one diff was time8.10 (errno after a successful timegm):
  the warm guest has no tzdata, so its fallback leaves errno=ENOENT.
  Environmental over-pin, not a libsystem_c bug; time8.10 now skips
  without /var/db/timezone/zoneinfo, like the inherited tz2.10.
- r3 PASS warm (BULKTEST3, 2026-12-16 22:33): C261-CHECK PASS n=3580
  matched=3580 diffs=0 skipped=5. No libsystem_c change was host-pinned.

## C256 (previous)

- Probe tools/tests/C256-survey.c includes the C249 corpus (main renamed)
  and adds memops1 6, stdio14 12, string7 11, wchar8 11, locale14 11,
  glob13 11, time7 11, scanf8 11, ndbm3 8, regex14 13; built by
  tools/tests/C256-build.sh.
- memops1 pins the symbol gaps C249 named: bcmp, bzero and
  memset_pattern4/8/16 all resolve in the guest (libsystem_c re-exports
  them indirectly from libsystem_platform, which exports
  __platform_*); the C249 "no bcmp/bzero/memset_pattern" note was stale
  (nm -gU missed the indirect entries), no library change needed.
- Corners: snprintf/vsnprintf truncation, fgets size 1, ungetc(EOF),
  fgetc write-only / fputc read-only, fdopen+fclose fd, tmpfile,
  open_memstream embedded NUL, fmemopen overflow, ftrylockfile nesting,
  fileno of memory streams, clearerr; stpncpy pad, strncat, strtok_r and
  strsep empties, empty spans, memccpy, strxfrm(NULL), strl* size 0,
  timingsafe_bcmp, memmem/strnstr empty needle, strsignal; wcpcpy/wcpncpy,
  wcstok, wcs* empties, wcsncpy pad, wcwidth/wcswidth, wcstombs/mbstowcs,
  mbsrtowcs/wcsrtombs NUL stop, btowc/wctob, fgetws, swprintf truncation,
  wcstod hex; newlocale bad name, setlocale query, nl_langinfo C set,
  localeconv C, strftime_l, strptime, *_l ctype/coll, uselocale nesting,
  duplocale global, snprintf_l grouping, mbtowc EILSEQ; GLOB_NOESCAPE,
  GLOB_NOSORT same set, nested GLOB_BRACE, GLOB_TILDE, triple
  GLOB_APPEND+DOOFFS, GLOB_NOCHECK wildcard, GLOB_MARK symlinks, trailing
  slash, empty and dot patterns, DOOFFS padding, bracket negation;
  strftime %e/%k/%l/%C/%D/%F/%R/%T/%r/%p/%P/%h and %c/%x/%X, small
  buffers, %s/%z/%Z, ISO week edges, strptime %I/%p/%e/%z, POSIX TZ DST
  mktime/localtime, timegm roundtrip, pre-epoch/2038, asctime_r/ctime_r,
  monotonic clocks; scanf length modifiers, scanset edges, width %s/%c,
  literal mismatch, whitespace-only, %i octal, %u sign, %n, %p, %l[ab],
  overflow; ndbm INSERT existing, delete missing, empty db, iteration
  after delete, embedded NUL, zero-length value, 500-byte key, dir size
  growth, read-only store; regex BRE intervals, equivalence/collating
  classes, invalid range, trailing backslash, literal '{', unmatched
  group offsets, REG_STARTEND with ^, REG_NEWLINE, REG_ICASE classes,
  regerror small buffer, REG_EXTENDED empty alt, $ mid-string, reuse
  after regfree.
- Golden: two identical host runs, sha256 f22306e7; host self-check
  C256-CHECK PASS n=3465 matched=3465 diffs=0 skipped=0.
- Guest result: r1 PASS (warm, BULKTEST3 2026-12-16 20:44): C256-CHECK
  PASS n=3463 matched=3463 diffs=0 skipped=2 (tzdata tz2.10; glob11.12
  skips as root). All 105 new cases matched; no libsystem_c change was
  host-pinned.

## C249 (previous)

- Probe tools/tests/C249-survey.c includes the C239 corpus (main renamed)
  and adds stdio13 12, string6 11, wchar7 11, locale13 11, glob12 11,
  time6 11, scanf7 11, ndbm2 8, regex13 13; built by tools/tests/C249-build.sh.
- Corners: asprintf/vasprintf/vsprintf/vdprintf, setbuf/setvbuf,
  getc/putc_unlocked, getw/putw, popen/pclose; strerror incl unknown errno,
  strmode suid/sgid/sticky, swab, bcopy overlap, ffs/fls family, index NUL;
  wcslcpy/wcslcat, wcstoll/ul/imax/old, wctype/wctrans, putwchar,
  vswprintf, fwscanf, wmem*, mbrtowc EILSEQ state, wcrtomb/mbtowc/wctomb;
  strftime_l/wcsftime_l/strcoll_l/strxfrm_l/nl_langinfo_l/querylocale/
  localeconv_l/snprintf_l/sscanf_l/strtod_l/strtol_l, uselocale;
  GLOB_BRACE/NOMAGIC/NOCHECK/MARK/APPEND/DOOFFS/ALTDIRFUNC/ERR; gmtime
  pre-epoch, mktime normalization, timegm 1969, timelocal vs mktime,
  asctime/ctime_r, %s/%G-%V, strptime, difftime, clock_getres/nanosleep,
  tzname; scanf %m/%a/%Lf/%i%o%x/%lc%ls, matching failure, width and
  suppression, scansets, vsscanf/vfscanf, %n; ndbm dirfno, error/clearerr,
  reopen persistence, bigger replace, fetch after delete, prefix keys,
  iteration after delete/replace, 100-key store/delete; regex {m,n}, BRE
  backrefs, REG_NEWLINE/ICASE/NOTBOL/NOTEOL/STARTEND/NOSUB, classes, word
  bounds, regerror text, alternation.
- Golden: two identical host runs, sha256 451ba16d; host self-check
  C249-CHECK PASS n=3360 matched=3360 diffs=0 skipped=0.
- Arm64 sysroot symbol gaps, not exercised so one missing symbol cannot mask
  the rest: libsystem_c has no bcmp; libsystem_platform has no bzero and no
  memset_pattern4/8/16 (the host libSystem exports all of them).
- Guest result: r1 PASS (warm, BULKTEST3 2026-12-16 19:38): C249-CHECK
  PASS n=3356 matched=3356 diffs=0 skipped=4 (tzdata class conf.3, tz2.10,
  conf2.2; glob11.12 skips as root). All 99 new cases matched; no
  libsystem_c change was host-pinned.

## C239 (previous)

- Probe tools/tests/C239-survey.c includes the C236 corpus (main renamed)
  and adds ndbm 12, stdio12 13, string5 13, wchar6 13, locale12 11,
  glob11 12, time5 12, scanf6 8; built by tools/tests/C239-build.sh.
- Corners: ndbm big datum / read-only store / dirfno, fgetln/getdelim,
  open_memstream, fmemopen append and NUL reads, ungetc pushback, fwide,
  fflush on input, ferror after fd close, fgetpos/fsetpos, snprintf %n;
  strnstr/strsignal/strerror_r/strsep/strlcpy/strlcat/index/rindex/
  basename/dirname/strtok/strpbrk/memcmp sign/strcoll/strxfrm/strdup;
  wide printf/scanf/strerror/wcsftime families (wchar6); newlocale
  dup/base, localeconv grouping; GLOB_MARK/NOMAGIC/NOESCAPE/APPEND/
  DOOFFS/errfunc; %G/%V/%U/%W/%j/%z/%+ strftime, strptime ISO week,
  mktime normalization, timegm roundtrip, difftime signs, monotonic
  clock sanity; sscanf widths/%c/%n/scanset/empty input, fscanf.
- Golden: two identical host runs, sha256 77ac354f; host self-check
  C239-CHECK PASS n=3261 matched=3261 diffs=0 skipped=0.
- Run the probe by absolute path: the spawn families exec argv[0], so a
  relative invocation shows 8 false diffs after chdir. In the guest run it
  from a private dir: /usr/local/bin holds a stale C230-survey, which
  posix_spawnp finds there but not on the host.
- Guest result: r2 PASS (warm, BULKTEST3 2026-12-16 17:29): C239-CHECK
  PASS n=3257 matched=3257 diffs=0 skipped=4 (conf.3, tz2.10, conf2.2
  lack tzdata; glob11.12 skips as root). r1's 3 diffs were environment
  artefacts (stale C230-survey, root ignores chmod 0, undefined wcsftime
  failure buffer), not libc bugs; the probe was hardened, libsystem_c
  unchanged.

## C236 (previous)

- C236 latest (3166 cases = C230 2982 - 22 excluded + 206 new in 20
  families).

- CANON Phase 1 (libsystem_c/asl parity for unmodified macOS CLI binaries).
- Probe: tools/tests/C236-survey.c includes C230-survey.c (main renamed),
  runs the C230 base registration and c230_register(), then 20 new
  families; built by tools/tests/C236-build.sh
  (--build/--golden/--check-host/--stage).
- New families (20): stdio11 12, scanf5 12, wchar5 11, locale11 10,
  iconv11 11, regex12 13, glob10 11, fts9 9, sort10 11, search6 10,
  str5 12, wcs6 10, vis5 8, conf4 10, spawn5 8, time4 11, math4 12,
  asl11 8, pwdgrp8 10, env5 7.
- Fresh corners: open x/wx + freopen/fdopen/fgetpos, scanf widths/suppression,
  wide printf/scanf and wmem/wcsdup/wcstok, C-locale newlocale/nl_langinfo/
  localeconv, iconv E2BIG/EILSEQ/EINVAL + //IGNORE//TRANSLIT, REG_STARTEND/
  NOTBOL/word bounds, GLOB_BRACE/TILDE/DOOFFS/APPEND, fts LOGICAL/NOSTAT/
  XDEV/ENOENT root, qsort_r/mergesort/radixsort stability, tsearch/lsearch
  key rules, strlcpy/stpncpy/strsep/memccpy, vis flags, pathconf/sysconf
  edges, posix_spawn file actions, timegm/asctime_r/%s/%z roundtrip,
  fmod/lgamma/erf/fenv, asl message/list API, pwd/grp name predicates,
  setenv/putenv edge names.
- Golden: two identical host runs, sha256 e0554e03 (3166 cases).
- Host self-check: C236-CHECK PASS n=3166 matched=3166 diffs=0 skipped=0.
- Excluded from the C230 base: fts5/fts6 (entry counts differ across macOS
  fts versions), pwdgrp7.0/7.10 (host-DS class: host uid unresolvable, guest
  root).
- math4.5/7 pin 12 significant digits: lgamma/erf last-bit differences are
  libsystem_m, not this lane.
- tzdata-missing class stays SKIP-known (conf.3, tz2.10, conf2.2), as
  C223/C230.
- Guest r1/r2 FAIL warm: only the excluded/math cases diffed, no
  libsystem_c diff.
- Guest r3 PASS warm (BULKTEST3, 2026-12-16 12:02 IST): C236-CHECK PASS
  n=3163 matched=3163 diffs=0 skipped=3 (tzdata class only).
- Promoted to sysroot-arm64 under buildlock: survey 3f665d8d, golden
  e0554e03. libsystem_c cd71202c / libsystem_asl daa2c259 were already
  promoted by C223 (baseline-good still has ce6acbc4/3778b34d).

## C230 (previous)

- 2982 cases, golden e2495d0e; guest r2 PASS warm (BULKTEST3, 2026-12-16
  11:05 IST): n=2979 matched=2979 diffs=0 skipped=3 (tzdata class only).
- Probe: C230-survey.c plus C230-ext.c/C230-ext2.c; host self-check PASS
  n=2982.
- Host probe robustness: alarm 15s per case and passwd/group pre-warm (cold
  host DS lookups exceeded the old 5s alarm and made the golden flaky).
- pwdgrp cases pin predicates only (host DS differs from the guest's static
  /etc files), as C216/C223.
