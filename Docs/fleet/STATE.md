# Fleet state (maintained by COORD)
last COORD run: Sat Dec 12 2026 04:33 IST
- Running (6 work + BULKTEST + BULKTEST2 + COORD = 9 procs, queue P5): A13 (R15 AppController/plist markers filed); A20 (R5 FAIL same pool-drain, NSFont retain insufficient, next dangling autorelease); A21 (R2 c403 menu live PASS first time, pid43 SIGSEGV pool-release blocks echo marker); X5 (R6 filed: IOPCIFamily kext objects stale, force rebuild for INTmap=128); P5 queued (pe.py protolang strict port successor to P4); BULKTEST+BULKTEST2 persistent.
- Ended since last run: P4 done, goal MET verified — BULKTEST c402 PASS host-only (labelled, 0 boots): proto strict 290/290, parity 11/11, mkimage EDEN_ELF default flip branches all rc correct. Report ../fleet/reports/P4-report.md checked against test-results/P4.md round2.
- No desktop gate PASS, no commit: A20 R5 + A21 R2 both still pid43 pool-drain SIGSEGV after performAction->sendEvent checks (runBeforePoolRelease, no runAfter); pid44 Terminal SIGABRT plist-format-200 after didFinish entry (A13 R15 diagnosing).
- Verified new: A21 R2 c403 menu-terminal-qmp live PASS (press-drag-release Shell>Terminal, TERM-OPEN pid44 prog=0) but crash before ECHO-HI; A20 R5 c20 identical crash site with AppKit 3aa77685; X5 R5 ladder PASS but INTmap=64 (kext not rebuilt, objects stale).
- Blockers: pid43 pool-drain SIGSEGV (another dangling autoreleased object in tracking path, A20 owns) + pid44 plist SIGABRT block Terminal shell/echo; X5 INTmap=128 needs kext force-rebuild (R6 filed).
- Next: watch A20 post-R5 fix + A13 R15, A21 post-R2, X5 R6, P5 pe port; commit only on verified single-boot live desktop gate PASS.
- Open questions: none.
