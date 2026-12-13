#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
D=${1:-$(dirname "$0")}
"$D/csprobe" "$D/signed" "$D/adhoc" "$D/tampered" "$D/unsigned" "$D/brokensig"
echo "C19-PROBE rc=$?"
