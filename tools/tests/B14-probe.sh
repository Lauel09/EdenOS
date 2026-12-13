#!/bin/sh
MODE=${1:-host}
LC=${B14_LC:-/bin/launchctl}
AGENT=com.eden.b14.agent
DAEMON=com.eden.b14.daemon
UIDN=$(id -u)
GUI=gui/$UIDN
WORK=/tmp/B14
ALOG=$WORK/agent.log
DLOG=$WORK/daemon.log
FIXTURE=/usr/local/bin/B14-fixture.sh
mkdir -p "$WORK" 2>/dev/null
: > /tmp/B14-trace
if [ ! -w /usr/local/bin ]; then FIXTURE=$WORK/fixture.sh; fi
run_t() {
	desc=$1; shift
	"$@" > "$WORK/$desc.out" 2>&1 &
	pid=$!
	i=0
	while kill -0 "$pid" 2>/dev/null; do
		if [ "$i" -ge 100 ]; then kill -9 "$pid" 2>/dev/null; wait "$pid" 2>/dev/null; echo 124 > "$WORK/$desc.rc"; return; fi
		sleep 0.1; i=$((i+1))
	done
	wait "$pid"; echo $? > "$WORK/$desc.rc"
}
rc() { cat "$WORK/$1.rc" 2>/dev/null; }
firstline() { head -1 "$WORK/$1.out" 2>/dev/null; }
pick() { grep -m1 "$2" "$WORK/$1.out" 2>/dev/null | sed 's/^ *//'; }
normpid() { sed -E 's/\b[0-9]{2,}\b/N/g'; }
cat > "$FIXTURE" <<'EOS'
#!/bin/sh
echo B14RUN
exec sleep 120
EOS
chmod +x "$FIXTURE" 2>/dev/null
hostseq() {
shasum -a 256 "$LC" 2>/dev/null | cut -d' ' -f1 | sed "s/^/B14-LC-SHA=/" 
echo "B14-MODE=$MODE UID=$UIDN"
APL=$WORK/$AGENT.plist
DPL=$WORK/$DAEMON.plist
kill -9 $(cat "$WORK/agent.pid" 2>/dev/null) 2>/dev/null
"$LC" bootout "$GUI/$AGENT" >/dev/null 2>&1
"$LC" bootout "$GUI/$DAEMON" >/dev/null 2>&1
"$LC" bootout "system/$DAEMON" >/dev/null 2>&1
"$LC" unload "$APL" >/dev/null 2>&1
"$LC" unload "$DPL" >/dev/null 2>&1
cat > "$APL" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key><string>$AGENT</string>
	<key>ProgramArguments</key>
	<array><string>/bin/sh</string><string>$FIXTURE</string></array>
	<key>RunAtLoad</key><true/>
	<key>KeepAlive</key><false/>
	<key>StandardOutPath</key><string>$ALOG</string>
	<key>StandardErrorPath</key><string>$WORK/agent.err</string>
</dict>
</plist>
EOF
cat > "$DPL" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key><string>$DAEMON</string>
	<key>ProgramArguments</key>
	<array><string>/bin/sh</string><string>$FIXTURE</string></array>
	<key>RunAtLoad</key><true/>
	<key>KeepAlive</key><true/>
	<key>StandardOutPath</key><string>$DLOG</string>
	<key>StandardErrorPath</key><string>$WORK/daemon.err</string>
</dict>
</plist>
EOF
rm -f "$ALOG" "$DLOG"
if [ "$MODE" = diag ]; then
	/usr/local/bin/B14-sniffd > "$WORK/sniff.log" 2>&1 &
	echo "B14-SNIFFD-PID=$!" > "$WORK/sniff.pid"
	sleep 2
	run_t d0 "$LC"; echo "B14-D0-NOARGS=$(rc d0)"
	run_t d1 "$LC" b14bogusitem; echo "B14-D1-BOGUS=$(rc d1)"
	run_t d2 env DYLD_PRINT_BINDINGS=1 "$LC" print "$GUI/$AGENT"; echo "B14-D2-PRINT=$(rc d2)"
	sleep 1
	kill "$(cat "$WORK/sniff.pid")" 2>/dev/null
	echo B14-DIAG-BEGIN
	echo "---d0.out---"; cat "$WORK/d0.out"
	echo "---d1.out---"; cat "$WORK/d1.out"
	echo "---d2.out tail---"; tail -30 "$WORK/d2.out"
	echo "---sniff.log---"; cat "$WORK/sniff.log"
	echo B14-DIAG-END
	echo B14-DONE
	exit 0
fi
lc_shim() { env DYLD_INSERT_LIBRARIES=/usr/local/lib/B14-lcshim.dylib B14_SHIM_LOG=$WORK/shim.log "$@"; }
if [ "$MODE" = sniff ]; then
	: > /tmp/B14-trace
	: > "$WORK/shim.log"
	/usr/local/bin/B14-sniffd > "$WORK/sniff.log" 2>&1 &
	echo "B14-SNIFFD-PID=$!" > "$WORK/sniff.pid"
	sleep 2
	ps aux 2>/dev/null | head -20
	echo "B14-RUNNING-LAUNCHDS=$(ps aux 2>/dev/null | grep -c '[l]aunchd')"
	echo "B14-STUCK-LAUNCTL=$(ps aux 2>/dev/null | grep '[l]aunchctl bootstrap' | head -3)"
	ls -l /usr/lib/libxpc.dylib /usr/lib/system/libxpc.dylib /usr/lib/libSystem.B.dylib 2>&1 | sed 's/^/B14-LIB /'
	run_t g1 /bin/launchctl list; echo "B14-GLC-LIST=$(rc g1) [$(firstline g1)]"
	run_t g2 /bin/launchctl print system; echo "B14-GLC-PRINTSYS=$(rc g2) [$(firstline g2)]"
	run_t g3 env DYLD_PRINT_LIBRARIES=1 lc_shim "$LC" list; echo "B14-DYLDLIBS=$(rc g3)"; grep -iE "xpc|libSystem|liblaunch" "$WORK/g3.out" 2>/dev/null | sed 's/^/B14-DYLDLIB /' | head -20
	for _m in lookup getjobs xpcjobs; do
		run_t lt_$_m /usr/local/bin/B14-legacytest $_m
		echo "B14-LT-$_m=$(rc lt_$_m)"
		sed 's/^/B14LT-OUT /' "$WORK/lt_$_m.out" 2>/dev/null
	done
	run_t s0 lc_shim "$LC" print system; echo "B14-SN-PRINTSYS=$(rc s0) [$(firstline s0)]"
	run_t s0b lc_shim "$LC" print user/0; echo "B14-SN-PRINTUSER=$(rc s0b) [$(firstline s0b)]"
	run_t s1 lc_shim "$LC" print "$GUI/$AGENT"; echo "B14-SN-PRINT=$(rc s1) [$(firstline s1)]"
	run_t s2 lc_shim "$LC" list; echo "B14-SN-LIST=$(rc s2) [$(firstline s2)]"
	run_t s3 lc_shim "$LC" bootstrap "$GUI" "$APL"; echo "B14-SN-BOOTSTRAP=$(rc s3) [$(firstline s3)]"
	run_t s3b lc_shim "$LC" print "$GUI/$AGENT"; echo "B14-SN-PRINT2=$(rc s3b) [$(pick s3b 'state =')] [$(pick s3b 'path =')] [$(pick s3b 'program =')] [$(pick s3b 'stdout path =')] PIDPRES=$(grep -c 'pid =' "$WORK/s3b.out" 2>/dev/null)"
	run_t s3c lc_shim "$LC" list "$AGENT"; echo "B14-SN-LISTLABEL=$(rc s3c) [$(pick s3c 'Label')]"
	run_t s4 lc_shim "$LC" print-disabled "$GUI"; echo "B14-SN-PD=$(rc s4) [$(firstline s4)]"
	run_t s5 lc_shim "$LC" kickstart -k "$GUI/$AGENT"; echo "B14-SN-KICK=$(rc s5) [$(firstline s5)]"
	run_t s6 lc_shim "$LC" bootout "$GUI/$AGENT"; echo "B14-SN-BOOTOUT=$(rc s6) [$(firstline s6)]"
	run_t s7 lc_shim "$LC" load -w "$APL"; echo "B14-SN-LOAD=$(rc s7) [$(firstline s7)]"
	run_t s7b lc_shim "$LC" print "$GUI/$AGENT"; echo "B14-SN-PRINT3=$(rc s7b) [$(pick s7b 'state =')] PIDPRES=$(grep -c 'pid =' "$WORK/s7b.out" 2>/dev/null)"
	run_t s8 lc_shim "$LC" unload "$APL"; echo "B14-SN-UNLOAD=$(rc s8) [$(firstline s8)]"
	run_t s9 lc_shim "$LC" enable "$GUI/$AGENT"; echo "B14-SN-ENABLE=$(rc s9) [$(firstline s9)]"
	run_t s10 lc_shim "$LC" disable "$GUI/$AGENT"; echo "B14-SN-DISABLE=$(rc s10) [$(firstline s10)]"
	run_t s11 lc_shim "$LC" bootstrap system "$DPL"; echo "B14-SN-SYSBOOT=$(rc s11) [$(firstline s11)]"
	run_t s12 lc_shim "$LC" print "system/$DAEMON"; echo "B14-SN-SYSPRINT=$(rc s12) [$(firstline s12)] [$(pick s12 'state =')] [$(pick s12 'path =')]"
	sleep 1
	kill "$(cat "$WORK/sniff.pid")" 2>/dev/null
	echo B14-SNIFF-BEGIN
	cat "$WORK/sniff.log" 2>/dev/null
	echo ---s1.out---; cat "$WORK/s1.out" 2>/dev/null
	echo ---g1.out---; cat "$WORK/g1.out" 2>/dev/null
	echo ---g2.out---; cat "$WORK/g2.out" 2>/dev/null
	echo ---g3.out-xpc---; grep -iE "xpc|libSystem|liblaunch" "$WORK/g3.out" 2>/dev/null | head -20
	echo ---s3.out---; cat "$WORK/s3.out" 2>/dev/null
	echo ---s3b.out---; cat "$WORK/s3b.out" 2>/dev/null
	echo ---shim.log---; cat "$WORK/shim.log" 2>/dev/null
	echo B14-SNIFF-END
	echo B14-DONE
	exit 0
fi
run_t disable "$LC" disable "$GUI/$AGENT"; echo "B14-DISABLE=$(rc disable)"
run_t pd1 "$LC" print-disabled "$GUI"; echo "B14-PD1=[$(pick pd1 "$AGENT")]"
run_t enable "$LC" enable "$GUI/$AGENT"; echo "B14-ENABLE=$(rc enable)"
run_t pd2 "$LC" print-disabled "$GUI"; echo "B14-PD2=[$(pick pd2 "$AGENT")]"
run_t boot1 "$LC" bootstrap "$GUI" "$APL"; echo "B14-BOOTSTRAP=$(rc boot1) [$(firstline boot1)]"
run_t boot2 "$LC" bootstrap "$GUI" "$APL"; echo "B14-BOOTSTRAP2=$(rc boot2) [$(firstline boot2)]"
sleep 1
run_t print1 "$LC" print "$GUI/$AGENT"; echo "B14-PRINT1-RC=$(rc print1)"
echo "B14-PRINT1-STATE=[$(pick print1 'state =')]"
echo "B14-PRINT1-PATH=[$(pick print1 'path =')]"
echo "B14-PRINT1-PROG=[$(pick print1 'program =')]"
echo "B14-PRINT1-OUT=[$(pick print1 'stdout path =')]"
echo "B14-PRINT1-PIDPRES=$(grep -c 'pid =' "$WORK/print1.out" 2>/dev/null)"
run_t list1 "$LC" list; echo "B14-LIST-RC=$(rc list1) [$(grep -m1 "$AGENT" "$WORK/list1.out" 2>/dev/null | normpid)]"
echo "LISTOUT-N=$(wc -l < "$WORK/list1.out" 2>/dev/null)"
sed -n '1,5p' "$WORK/list1.out" 2>/dev/null | sed 's/^/LISTOUT /'
if [ -x /usr/local/bin/B14-xpctrip ]; then
	run_t trip /usr/local/bin/B14-xpctrip; echo "TRIP-RC=$(rc trip)"
	sed 's/^/TRIPOUT /' "$WORK/trip.out" 2>/dev/null
fi
run_t list2 "$LC" list "$AGENT"; echo "B14-LISTLABEL-RC=$(rc list2) LABEL=[$(pick list2 'Label')] FIRST=[$(firstline list2)]"
echo "B14-LOG1=$(grep -c B14RUN "$ALOG" 2>/dev/null)"
run_t kick1 "$LC" kickstart -k "$GUI/$AGENT"; echo "B14-KICKSTART=$(rc kick1) [$(firstline kick1)]"
sleep 1; echo "B14-LOG2=$(grep -c B14RUN "$ALOG" 2>/dev/null)"
run_t bootout1 "$LC" bootout "$GUI/$AGENT"; echo "B14-BOOTOUT=$(rc bootout1) [$(firstline bootout1)]"
run_t print2 "$LC" print "$GUI/$AGENT"; echo "B14-PRINTGONE=$(rc print2) [$(firstline print2)]"
run_t load1 "$LC" load -w "$APL"; echo "B14-LOAD=$(rc load1) [$(firstline load1)]"
sleep 1
run_t print3 "$LC" print "$GUI/$AGENT"; echo "B14-PRINT3-RC=$(rc print3) STATE=[$(pick print3 'state =')]"
run_t unload1 "$LC" unload "$APL"; echo "B14-UNLOAD=$(rc unload1) [$(firstline unload1)]"
run_t print4 "$LC" print "$GUI/$AGENT"; echo "B14-PRINTGONE2=$(rc print4) [$(firstline print4)]"
run_t bootd "$LC" bootstrap system "$DPL"; echo "B14-DBOOTSTRAP=$(rc bootd) [$(firstline bootd)]"
sleep 1
run_t printd "$LC" print "system/$DAEMON"; echo "B14-DPRINT-RC=$(rc printd) STATE=[$(pick printd 'state =')] PIDPRES=$(grep -c 'pid =' "$WORK/printd.out" 2>/dev/null) OUT=[$(pick printd 'stdout path =')]"
echo "B14-DLOG1=$(grep -c B14RUN "$DLOG" 2>/dev/null)"
DPID=$(grep -m1 'pid =' "$WORK/printd.out" 2>/dev/null | sed -E 's/.*pid = ([0-9]+).*/\1/')
if [ -n "$DPID" ]; then kill -9 "$DPID" 2>/dev/null; sleep 12; run_t printd2 "$LC" print "system/$DAEMON"; echo "B14-DKEEPALIVE=RUN STATE=[$(pick printd2 'state =')] PIDPRES=$(grep -c 'pid =' "$WORK/printd2.out" 2>/dev/null) DLOG2=$(grep -c B14RUN "$DLOG" 2>/dev/null)"; else echo "B14-DKEEPALIVE=SKIP"; fi
run_t kickd "$LC" kickstart -k "system/$DAEMON"; echo "B14-DKICKSTART=$(rc kickd) [$(firstline kickd)]"
run_t bootoutd "$LC" bootout "system/$DAEMON"; echo "B14-DBOOTOUT=$(rc bootoutd) [$(firstline bootoutd)]"
run_t bogus "$LC" b14bogusitem; echo "B14-BOGUS=$(rc bogus) [$(firstline bogus)]"
run_t bplist "$LC" bootstrap "$GUI" /no/such/b14.plist; echo "B14-BADPLIST=$(rc bplist) [$(firstline bplist)]"
echo B14-DONE
}

REF=${B14_REF:-/usr/local/share/B14-host.txt}
if [ -n "$B14_NOREF" ] || [ ! -f "$REF" ]; then
	hostseq
	exit 0
fi
hostseq | tee "$WORK/self.out"
normv() { printf '%s\n' "$1" | sed -E -e 's#/private/tmp/#/tmp/#g' -e 's/UID=[0-9]+/UID=N/' -e 's/\[[0-9]+/[N/g'; }
keys() { { grep '^B14-' "$REF"; grep '^B14-' "$WORK/self.out"; } | sed -E 's/^([A-Z0-9-]+)=.*/\1/' | sort -u; }
: > "$WORK/par.out"
for k in $(keys); do
	h=$(normv "$(grep -m1 "^$k=" "$REF")")
	g=$(normv "$(grep -m1 "^$k=" "$WORK/self.out")")
	[ "$k" = B14-MODE ] && continue
	case "$k" in
	B14-DBOOTSTRAP|B14-DPRINT-RC|B14-DPRINT-STATE|B14-DLOG1|B14-DKEEPALIVE|B14-DKICKSTART|B14-DBOOTOUT)
		[ "$h" = "$g" ] || echo "B14-PAR-ROOT $k host=[$h] guest=[$g]" >> "$WORK/par.out"
		continue ;;
	esac
	[ "$h" = "$g" ] || echo "B14-PAR-DIFF $k host=[$h] guest=[$g]" >> "$WORK/par.out"
done
cat "$WORK/par.out"
if grep -q '^B14-PAR-DIFF' "$WORK/par.out"; then
	echo B14-PAR-SUMMARY diff=1
else
	echo B14-PAR-SUMMARY diff=0
	echo B14-PAR-OK
fi
