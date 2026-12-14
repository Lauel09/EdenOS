#!/bin/sh
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SDK=${RAVYN_SDKROOT:-$ROOT/Developer/ravynOS.sdk}
exec "${XNU_WORK:?XNU_WORK not set}/bsd/sys/make_symbol_aliasing.sh" "$SDK" "$2"
