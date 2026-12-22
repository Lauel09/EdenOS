#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C83 regression gate for C131 requests: C83's exact probe, golden and
# variants, plus C131-declared variants for later intended changes, with
# the volatile sysconf_200 line filtered by C131-c83cmp.awk.
/usr/local/share/C83/C83probe > /tmp/c83.raw 2>/tmp/c83.err
cat /tmp/c83.raw /tmp/c83.err
grep -v '^c83\.sysconf_200=' /tmp/c83.raw > /tmp/c83.actual
cat > /tmp/c83.variants <<'V'
c83.resolver0=dom=(null) nns=3 port=0 nsearch=0 nsort=0 opts= timeout=0 so=0 ifidx=0 flags=0 reach=0 svc=0 cid=(null) ifname=(null)
c83.resolver0_ns0=1.1.1.1:0
c83.resolver0_ns1=8.8.8.8:0
c83.resolver0_ns2=8.8.4.4:0
V
cat /usr/local/share/C83/C83-variants.txt >> /tmp/c83.variants
awk -f /usr/local/share/C131/C131-c83cmp.awk \
    /usr/local/share/C83/C83-golden.txt /tmp/c83.actual /tmp/c83.variants
if [ $? -eq 0 ]; then
    echo "C83-GATE PASS"
else
    echo "C83-GATE FAIL"
fi
