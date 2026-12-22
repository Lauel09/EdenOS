#!/bin/sh
# C32: guest wrapper for the ObjC runtime probe.
echo "C32-RUN-BEGIN"
/usr/local/bin/C32-probe
rc=$?
echo "C32-RUN-END rc=$rc"
exit $rc
