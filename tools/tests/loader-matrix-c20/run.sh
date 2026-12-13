#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
D=${1:-$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)}
cd "$D" || exit 1
echo LCP-BEGIN
for m in 11 12 13 14 15 26 27; do
  for cf in chained classic; do
    echo "CASE m$m-$cf"
    "./lcprobe-m$m-$cf" 2>&1
    echo "rc=$?"
  done
done
echo "CASE m13-chained-full"
./lcprobe-m13-chained full 2>&1
echo "rc=$?"
echo "CASE flat"
./lcprobe-flat 2>&1
echo "rc=$?"
echo LCP-END
