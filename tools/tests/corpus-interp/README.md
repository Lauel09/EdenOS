# corpus-interp (C23, CANON Phase 1)
- Byte copies (fat, unmodified) of host /bin/zsh /bin/bash /usr/bin/awk /usr/bin/perl /usr/bin/sqlite3 /usr/bin/bsdtar /usr/bin/vim vs host golden; run.sh case set (27 cases, each <2s), same script host+guest.
- stage.sh: copies manifest binaries + host libperl.dylib (install path System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/) into OUT; hostlinks symlinks for host golden (copies SIGKILL under host AMFI).
- Host golden: corpus-interp/interp.host.txt (regenerate: stage, INTERP_BIN=out/corpus-interp/hostlinks INTERP_WORK=/tmp/interp-host sh run.sh > interp.host.txt).
- Guest: compare per-case with compare.py (same parser/normalizer as corpus-cli); guest capture via base64 of output file (serial tty mangles tabs/padding).
- Closures (host otool -L): zsh=pcre,iconv,ncurses.5.4,System; bash=ncurses.5.4,System; awk=System; perl=libperl,System; sqlite3=z,ncurses.5.4,libedit.3,System; bsdtar=libarchive.2,System; vim=AppKit(weak),CoreServices(weak),ncurses.5.4,iconv,Foundation(nonweak),libobjc,System,CoreFoundation(weak).
- Clone paths in guest: usr/local/share/C23/bin/<name>, libperl at its install path. cp / diff etc for case plumbing come from baseline-good sysroot /bin/sh + coreutils, not from staged copies (except sort/tr which bash-pipe uses via guest PATH default /bin:/usr/bin).
