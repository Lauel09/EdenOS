#!/bin/sh
# Input gate (W2 backlog step 2): drive real QEMU PS/2 events and prove the
# kernel's polled i8042 -> evdev path delivers them to the guest.
#
# This is a thin wrapper over tools/tests/w2-inputgate.sh, which drives input
# through QEMU's HMP monitor.  The upstream --input-script path in xnu-boot.sh
# (tools/qmp-input.py) is a W3-lane cross-lane request; it is not yet in the
# committed xnu-boot.sh that this branch is based on.  Keeping the HMP gate
# here means the named gate runs on this branch as-is.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
exec sh "$ROOT/tools/tests/w2-inputgate.sh" "${1:-out/inputgate}"
