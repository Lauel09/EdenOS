# libsystem_c - rolling compat notes

- C325 latest (4803 cases = C318 4698 + 105 new in 15 families); warm
  guest REQ-RUN PASS (BULKTEST, 2026-12-17 10:46 IST): C325-CHECK PASS
  n=4791 matched=4791 diffs=0 skipped=12.

## C325 (latest)

- Probe tools/tests/C325-survey.c includes the C318 corpus (main renamed)
  and adds 105 cases in 15 families: acl325 inet325 uuid325 utx325 mnt325
  sig325 stdio_l325 conv_l325 mkpath325 pty325 vis325 hash325 alloc325
  sort325 printf_l325.
- Corners: ACL text/size/ext/mask entries and bad text, inet_makeaddr/
  lnaof/netof, uuid parse/unparse/generate/is_null, utmpx/wtmpx
  line/id/name and getutmp/getutmpx (pid pinned as self/other), statvfs/
  fstatvfs/getmntinfo predicates, sigset ops/sigwait/legacy sigvec,
  wide and byte stdio unlocked/_l, strto*_l/ctype_l, mkpath/mkstempsat_np/
  mkfifoat modes, openpty/forkpty, vis/strnvisx/strsenvisx/strsnvisx,
  hash_search/traverse/destroy, malloc corners/posix_memalign, mergesort/
  heapsort/psort stability, snprintf_l/vsnprintf_l/%n.
- Golden: three identical host runs, sha256 0192e3f4; host self-check
  C325-CHECK PASS n=4803 matched=4803 diffs=0 skipped=0.
- Warm guest (BULKTEST, 2026-12-17 10:46 IST): PASS
  C325-CHECK PASS n=4791 matched=4791 diffs=0 skipped=12 (env classes:
  tzdata/zoneinfo 4, euid=0/root 6, /var/tmp 2).
- r1 FAIL was probe over-pinning, not libc: mnt325.4 printed the raw mount
  count and mnt325.5 the root fs type (apfs vs hfs); now predicates.
- Determinism fixes in the probe/generated includes: utx325.5 pid
  predicate, C285 tmpfile9.4 errno masked (UB on malformed mkstemp
  template), mnt325.1 fd predicate, vis325.3 ender int* + non-NULL extra.
- No libsystem_c source change host-pinned yet; x86_64 paths untouched.

## C318 (previous)

- Probe tools/tests/C318-survey.c includes the C313 corpus (main renamed)
  and adds 105 cases in 15 families: re318 glob318 iconv318 scanf318
  memstr318 getline318 jmp318 coll318 rand318 div318 qsort318 atexit318
  tmpnam318 strerror318 fdopen318.
- Corners: regcomp error codes + regerror text, REG_NEWLINE/NOTBOL/
  NOTEOL/STARTEND/NOSUB and nmatch windows; glob NOCHECK/APPEND/DOOFFS/
  BRACE/NOMAGIC/MARK/NOSORT sets; iconv E2BIG/EILSEQ/EINVAL, UTF-16 BOM
  state, flush/reset, bad encoding names, surrogate output; sscanf
  conversion matrix, scansets, %n, length modifiers, EOF; fmemopen
  read/write/append/overflow, open_memstream flush/close/overwrite hole;
  getline/getdelim/fgetln edges and embedded NUL; setjmp/longjmp values,
  sigsetjmp savemask 0/1 mask restore, _setjmp, nested and loop longjmp;
  strcoll/strxfrm(C locale, NULL, truncation), wcwidth/wcswidth, *_l;
  seeded random()/rand()/initstate sequences, arc4random shapes;
  div/ldiv/lldiv/imaxdiv extremes and identities; qsort_r context sorts,
  n<=1 comparator calls, 1000-element equivalence; atexit LIFO order,
  _exit skip, exit status, on_exit presence via dlsym; tempnam/mkdtemp
  predicates and errno; strerror_r messages, tiny buffers, unknown and
  negative errno; fdopen/freopen fd reuse, append, mode change, ferror.
- Golden: two identical host runs, sha256 81627aaf; host self-check
  C318-CHECK PASS n=4698 matched=4698 diffs=0 skipped=0.
- Warm guest (BULKTEST, 2026-12-17 09:23 IST): PASS
  C318-CHECK PASS n=4686 matched=4686 diffs=0 skipped=12 (env classes:
  tzdata 4, euid=0 4, /var/tmp 2, root 2; same classes as C313).
- Determinism fixes only in generated includes: C301 ndbm12.3 qsort
  sorted char* slots by pointer bytes (ASLR) -> x318_cmp_str; C285
  wchar13.3 read an unterminated mb buffer -> memset first.
- No libsystem_c source change host-pinned yet; x86_64 paths untouched.

## C313 (previous)

- Probe tools/tests/C313-survey.c includes the C307 corpus (main renamed)
  and adds 154 cases in 22 families: qsort1 strtol1 strtod1 mbwc1 fnmatch1
  wordexp1 getopt1 tsearch1 rand48 crypt1 path1 fts12 wstdio1 printf20
  locale23 time18 spawn11 env14 tmpfile13 getsubopt1 syslog10 err5.
- Corners: qsort/mergesort/heapsort stability, bsearch/qsort_r, strto*
  edges, mb/wc conversion and collation, fnmatch/wordexp, getopt(_long),
  tsearch/hsearch, rand48, crypt, basename/dirname, fts, wide stdio,
  printf floating/positional, locale matrices, mktime/strftime/strptime
  round trips, posix_spawn attrs, setenv corners, mkstemp/tmpfile,
  getsubopt, syslog/err formats.
- Golden: two identical host runs, sha256 5e6a5168; host self-check
  C313-CHECK PASS n=4593 matched=4593 diffs=0 skipped=0.
- Warm guest (BULKTEST3, 2026-12-17 08:09 IST): PASS
  C313-CHECK PASS n=4581 matched=4581 diffs=0 skipped=12 (env classes:
  tzdata 4, euid=0 5, /var/tmp 2, root 1).
- First run (BULKTEST) FAILed on getopt1.4: probe printed an uninitialized
  buffer when getopt parsed no option (probe bug, not libc); fixed, PASS.
- No libsystem_c source change host-pinned; x86_64 paths untouched.

## C307 (previous)

- Probe tools/tests/C307-survey.c includes the C301 corpus (main renamed)
  and adds printf19, scanf16, stdio19, stdlib24, wchar16, locale22,
  glob23, time17, ndbm13, regex24, sym8, spawn10, env13, tmpfile12,
  syslog9, err4, fts11 (7 cases each; built by tools/tests/C307-build.sh).
- Corners: remaining stdio/printf/scanf matrices and positional args,
  stdlib conversions, qsort_r/bsearch edges, environment/getopt_long,
  tmpfile/mkstemp/tmpnam paths, wchar mb state, locale/collation, glob,
  time/strftime/strptime with zones, ndbm, regex corners,
  exec/spawn-adjacent wrappers, syslog, err/verr, fts, RTLD_DEFAULT groups.
- Golden: two identical host runs, sha256 7a58a358; host self-check
  C307-CHECK PASS n=4439 matched=4439 diffs=0 skipped=0.
- Warm guest result: r1 PASS (BULKTEST3, 2026-12-17 07:23 IST):
  C307-CHECK PASS n=4429 matched=4429 diffs=0 skipped=10 (same
  environment classes as C301: tzdata 4, /var/tmp 2, root euid 4).
  All 119 new cases matched.
- No libsystem_c source change host-pinned; x86_64 paths untouched.

## C301 (previous)

- C301 latest (4320 cases = C292 4201 + 119 new in 17 families); warm guest
  REQ-RUN PASS (BULKTEST3, 2026-12-17 06:38 IST): n=4310 matched=4310
  diffs=0 skipped=10.

- Probe tools/tests/C301-survey.c includes the C292 corpus (main renamed)
  and adds printf18, scanf15, stdio18, stdlib23, env12, tmpfile11, wchar15,
  locale21, glob22, time16, ndbm12, regex23, sym7, spawn9, syslog8, err3,
  fts10.
- Corners: remaining stdio/printf/scanf matrices and positional args,
  stdlib conversions, qsort_r/bsearch edges, environment/getopt_long,
  tmpfile/mkstemp/tmpnam paths, wchar mb state, locale/collation, glob,
  time/strftime/strptime with zones, ndbm, regex corners,
  exec/spawn-adjacent wrappers, syslog, err/verr, fts, RTLD_DEFAULT groups.
- Golden: two identical host runs, sha256 91eabb67; host self-check
  C301-CHECK PASS n=4320 matched=4320 diffs=0 skipped=0.
- r1 warm FAIL: 1 diff, probe over-pin, no libc bug: tempnam(NULL) prefers
  an existing /var/tmp (P_tmpdir) over TMPDIR, and /var/tmp is absent in
  the guest; both follow the same UNIX03 order. Probe hardened (accept
  /var/tmp or TMPDIR), r2 PASS.
- 10 guest skips are environment classes: no tzdata (2), no /var/tmp (2),
  root euid glob/tmpfile (4), _SC_TZNAME_MAX (1), no /var/db/timezone (1).
- No libsystem_c source change was host-pinned.

## C292 (previous)

- Probe tools/tests/C292-survey.c includes the C285 corpus (main renamed)
  and adds printf17, scanf14, stdlib22, env11, tmpfile10, wchar14, locale20,
  glob21, time15, ndbm11, regex22, sym6, spawn8, syslog1, err1, fts292.
- Corners: positional printf/scanf, conversions, qsort_r/bsearch edges,
  environment/getopt_long, tmp file paths, mb state, locale/collation, glob,
  strftime/strptime with zones, ndbm, regex corners, RTLD_DEFAULT groups,
  posix_spawn, syslog, err/warn, fts.
- Golden: two identical host runs, sha256 1f0bf551; host self-check
  C292-CHECK PASS n=4201 matched=4201 diffs=0 skipped=0.
- r1 warm FAIL: 4 diffs, all probe over-pins (tempnam fallback prefix, glob
  root branch before its SKIP, regex pmatch after REG_NOMATCH); probe
  hardened, r2 PASS.
- 8 guest skips are environment classes: no tzdata (3), no /var/tmp (2),
  root euid glob (2), _SC_TZNAME_MAX (1).
- No libsystem_c source change was host-pinned.

## C278 (previous)

- Probe tools/tests/C278-survey.c includes the C271 corpus (main renamed)
  and adds printf15 14, scanf12 14, stdlib20 14, env9 14, wchar12 14,
  locale18 14, glob18 14, time12 13, ndbm7 10, regex18 14, sym4 12,
  spawn6 10; built by tools/tests/C278-build.sh.
- Corners: positional/width/length printf, long double and %a, scanf
  conversions, strto* bases and overflow, bsearch/qsort edges, mkstemp/
  mkdtemp/mktemp, getopt/getopt_long/getsubopt, setenv/putenv, realpath,
  getcwd, mbrtowc state edges, collation/localeconv/nl_langinfo/strfmon,
  glob flags, strftime/strptime/mktime/timegm, ndbm edge calls, regex
  STARTEND/NOTBOL/NOTEOL/backrefs, RTLD_DEFAULT groups, posix_spawn/system/
  popen.
- Golden: two identical host runs, sha256 90b0fea5; host self-check
  C278-CHECK PASS n=4006 matched=4006 diffs=0 skipped=0.
- r1 warm FAIL: 8 diffs. Six clock cases on a warm guest with an off
  realtime/monotonic clock (the same legacy cases passed in C271's warm
  run); spawn4.8 only because the probe ran from /usr/local/bin with a
  stale C230-survey in PATH; regex18.13 pinned pmatch after REG_NOMATCH,
  which POSIX leaves unspecified. The probe now skips the six clock cases
  when the guest clock is off, runs from a private dir, and pins only rc
  on NOMATCH. Re-run PASS n=4001 matched=4001 diffs=0 skipped=5 (tzdata
  class + glob as root).
- No libsystem_c change was host-pinned.

## C271 (previous)

- Probe tools/tests/C271-survey.c includes the C265 corpus (main renamed)
  and adds stdio17 13, string10 13, wchar11 13, locale17 14, glob16 14,
  time10 14, scanf11 14, ndbm6 10, regex17 14, sym3 13; built by
  tools/tests/C271-build.sh.
- Corners: funopen cookie read/seek/close, setvbuf/setbuf caller buffer,
  ungetc chain past EOF, fmemopen empty, open_memstream, getdelim, tmpfile
  rewind/clearerr; memccpy, swab, strchrnul, strpbrk/rchr, strtok/strsep,
  strcasecmp high bytes, strerror unknown; wcsncat, wmemchr, mbrtowc state
  and reset/init, mbrlen partial, wcrtomb overflow, mbstowcs/wcstombs high
  bytes, wcstol/wcstod, swscanf floats, open_wmemstream; localeconv C set,
  nl_langinfo AM/PM, duplocale/uselocale nesting, newlocale bad mask errno,
  ctype predicates 0x80-0xff, toupper/tolower high bytes + EOF,
  isascii/isblank, strcoll_l/strtol_l/strtod_l, querylocale,
  mblen/mbtowc/wctomb; glob MARK sort, NOSORT, brace literals, deep dot
  dirs, errfunc; strptime partial fields and %s, strftime %s/%z, mktime
  DST, gmtime_r 1999/2000, negative time_t, ctime, clock_getres/nanosleep;
  sscanf %n, hex, suppression, scanset miss, empty input, trailing
  literals, nan/inf; ndbm firstkey/nextkey, fetch size, store errno,
  delete twice, dirfno/fstat; regex BRE backrefs + ICASE, bracket classes,
  REG_NEWLINE, nmatch windows, regcomp error codes; sym3 pins 13 more
  symbol groups against RTLD_DEFAULT.
- Golden: two identical host runs, sha256 1c46c980; host self-check
  C271-CHECK PASS n=3849 matched=3849 diffs=0 skipped=0.
- First warm run FAIL: 1 diff of 3844, stdio17.9 (caller setvbuf buffer byte
  after line flush: host 'a', guest '\n'; tell/fstat size/read-back agreed).
  Over-pin on internal buffer state; case now pins tell + size + read-back.
  Re-run PASS n=3844 matched=3844 diffs=0 skipped=5 (tzdata class + glob as
  root).
- No libsystem_c change was host-pinned. Promoted to sysroot-arm64 under
  buildlock: survey 9ad936b6, golden 1c46c980.

## C265 (previous)

- Probe tools/tests/C265-survey.c includes the C261 corpus (main renamed)
  and adds stdio16 13, string9 13, wchar10 13, locale16 14, glob15 14,
  time9 14, scanf10 14, ndbm5 10, regex16 14, sym2 13; built by
  tools/tests/C265-build.sh.
- Corners: fread partial item, fmemopen write overflow, setvbuf caller
  buffer, fseek past EOF then write, ungetc chain, unlocked I/O, %a hex
  floats, %'d in C locale, %i bases, vdprintf, fgetln, fwide on a byte
  stream, integer length modifiers; memmem empty needle (NULL on macOS),
  strnlen, strerror_r unknown errno and tiny buffer, strmode all file
  types + suid/sgid/sticky, strsignal unknown, strnstr, memchr NUL,
  strspn/strcspn, stpncpy padding, strl* size 0/1, strsep leading
  delimiters, timingsafe_bcmp, strcasestr high bytes; mbrtowc/wcrtomb
  state, wcstol/ul/ll, swprintf n=0/truncation, fwide after wide write,
  wmemcmp/wmemset, wcsstr/wcspbrk, wcwidth/wcswidth, wctob/btowc,
  mbsrtowcs partial, wcsftime %c/%x/%X, fgetws embedded NUL, fwprintf;
  querylocale, uselocale nesting, duplocale + nl_langinfo_l, C-locale
  nl_langinfo set, localeconv (CHAR_MAX fields), setlocale queries,
  strfmon, strxfrm_l/strcoll_l, mbstowcs high bytes, ctype_l,
  localeconv_l, bad newlocale errno, is* over 0x80-0xff; GLOB_MARK sort
  order, NOSORT set, nested BRACE, TILDE (checks existence), NOCHECK,
  DOOFFS offsets, APPEND, errfunc via ELOOP + GLOB_ERR abort, trailing
  slash on file/dir, NOESCAPE, "[]a]" and negation, empty pattern,
  NOMATCH state, MARK on a plain dir; strftime %s and strptime %s,
  POSIX-TZ DST gap/fold mktime, gmtime extremes 2038/2106/9999, timegm
  leap and pre-epoch, %U/%W/%V/%G edges, timespec_get, clock monotonic,
  ctime_r pre-epoch, mktime normalization, %z/%Z fixed zones, strptime
  %z, strftime small/exact buffers; scanf length modifiers, %Lf, %a,
  %lc/%ls, %n after suppression, scanset with ']', %[^]], literal
  mismatch, empty input EOF, %p, %x/%o sign, width %s/%c, %m (macOS
  sscanf does not allocate: rc=0), vsscanf; ndbm REPLACE on a new key,
  delete + firstkey, zero-length key, missing fetch errno, iteration sum
  after delete/replace, 8000-byte value, 500-byte key, read-only store,
  delete missing, INSERT duplicate; regex error codes {m>n/-(/escape/
  backref/*), STARTEND window, NEWLINE dot/line, NOTBOL+STARTEND, empty
  pattern is REG_EMPTY on macOS, unmatched optional group offsets, ICASE
  range, POSIX longest alternation, BRE nested backrefs, regerror sizes
  0/1/NULL, escaped dot and literal '{', bracket ']'/'-' edges, nmatch
  smaller than groups, NOSUB+STARTEND; sym2 pins 13 symbol groups against
  RTLD_DEFAULT (host lacks mempcpy, malloc_usable_size, setproctitle and
  dbm_pagfno; guest matches the host).
- Golden: two identical host runs, sha256 0e35f418; host self-check
  C265-CHECK PASS n=3717 matched=3717 diffs=0 skipped=0.
- Guest result: r1 PASS warm (BULKTEST2, 2026-12-17 00:28): C265-CHECK
  PASS n=3712 matched=3712 diffs=0 skipped=5 (tzdata class + glob11.12
  skips as root). All 132 new cases matched; no libsystem_c change was
  host-pinned.

## C261 (previous)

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
