# D7 remaining host/guest differences

Generated from `D7.report.txt` (D7_STRICT=1 gate, out/D7-parity).
Every difference is recorded with its exact host and guest output;
no unrecorded differences remain. Categories:

- **ENV** - host/guest execution environment, not a ravyn tool defect.
- **SHELL** - host `/bin/sh` is bash in POSIX mode; guest is the BSD sh port.
- **FORMAT** - presentation difference in a tool outside the lane list.

| Check | Category | Host | Guest | Reason |
|---|---|---|---|---|
| find:byname | ENV | `0,'sub/deep/c.txt\|sub/b.txt\|sub/a.txt'` | `0,'sub/a.txt\|sub/b.txt\|sub/deep/c.txt'` | guest HFS+ readdir order differs from host APFS order |
| find:files | ENV | `0,'sub/deep/c.txt\|sub/b.txt\|sub/a.txt'` | `0,'sub/a.txt\|sub/b.txt\|sub/deep/c.txt'` | guest HFS+ readdir order differs from host APFS order |
| find:maxdepth | ENV | `0,'sub\|sub/deep\|sub/b.txt\|sub/a.txt'` | `0,'sub\|sub/a.txt\|sub/b.txt\|sub/deep'` | guest HFS+ readdir order differs from host APFS order |
| gzip:list | FORMAT | `0,'  compressed uncompressed  ratio uncompressed_name\|          38           18 -99.9% txt'` | `0,'  compressed uncompressed  ratio uncompressed_name\|          38           18  33.3% txt'` | Apple -l ratio clamps/uses a different header-byte rule |
| id:unumber | ENV | `0,'501'` | `0,'0'` | host user is ariya (uid 501); guest single-user is root (0) |
| kill:badsig | SHELL | `1,'<PROBE>: line 22: kill: 999: invalid signal specification'` | `2,'kill: 999: invalid signal specification'` | host bash prefixes script/line; guest BSD sh does not |
| od:hex | FORMAT | `0,'           68  65  6c  6c  6f  20  72  61  76  79  6e  20  77  6f  72  6c\|           64  0a                                                        '` | `0,'           68  65  6c  6c  6f  20  72  61  76  79  6e  20  77  6f  72  6c\|           64  0a'` | guest od omits trailing padding of the final 16-byte row |
| od:stdin | FORMAT | `0,'           61  62  63                                                    '` | `0,'           61  62  63'` | guest od omits trailing padding of the final 16-byte row |
| od:uint | FORMAT | `0,'           97  98  99 100 101 102 103 104 105 106 107 108 109 110 111 112\|          113 114 115 116 117 118 119 120 121 122  48  49  50  51  52  53\|           54  55  56  57  10                                            '` | `0,'           97  98  99 100 101 102 103 104 105 106 107 108 109 110 111 112\|          113 114 115 116 117 118 119 120 121 122  48  49  50  51  52  53\|           54  55  56  57  10'` | guest od omits trailing padding of the final 16-byte row |
| pwd:badopt | SHELL | `1,'<PROBE>: line 22: pwd: -Z: invalid option\|pwd: usage: pwd [-LP]'` | `2,'pwd: Illegal option -Z'` | host bash prefixes script/line and uses a different usage string |
| pwd:logical | SHELL | `1,'<PROBE>: line 22: cd: link: Not a directory'` | `2,'cd: link: Not a directory'` | host bash prefixes script/line; guest BSD sh does not |
| strings:missing | ENV | `1,"error: /Library/Developer/CommandLineTools/usr/bin/strings: can't open file: nosuchfile (No such file or directory)"` | `1,'strings: nosuchfile: No such file or directory'` | host /usr/bin/strings is a CommandLineTools shim |
| sysctl:hostname | ENV | `0,'Siddharths-Mac-mini.local'` | `0,'localhost'` | host and guest hostnames differ |
| sysctl:maxproc | ENV | `0,'4000'` | `0,'1044'` | host and guest kern.maxproc limits differ |
| uname:machine | ENV | `0,'arm64'` | `0,'x86'` | host arm64, guest x86_64 (x86) by design |
| uname:node | ENV | `0,'Siddharths-Mac-mini.local'` | `0,'localhost'` | host and guest hostnames differ |
| uname:version | ENV | `0,'25.0.0'` | `0,'19.6.0'` | host macOS 26.0, guest XNU 19.6.0 |
| whoami:empty | ENV | `0,'ariya'` | `0,'root'` | host user ariya, guest single-user root |
| whoami:env | ENV | `0,'ariya'` | `0,'root'` | whoami uses real uid, not $USER |
