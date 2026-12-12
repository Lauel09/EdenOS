#!/bin/sh
ROOT=$(cd "$(dirname "$0")" && pwd)
if [ -n "$1" ]; then ROOT=$(cd "$1" && pwd); fi
cd "$ROOT/bin" || exit 1
echo DYLDP-BEGIN
run() {
  label=$1
  shift
  echo "CASE $label"
  "$@" 2>&1
  echo "rc=$?"
}
run main ./main
run main-insert env DYLD_INSERT_LIBRARIES="$ROOT/bin/libinterpose.dylib" ./main
run dyldapi ./dyldapi
echo DYLDP-END
