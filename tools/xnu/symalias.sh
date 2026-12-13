#!/bin/sh
SDK=${RAVYN_SDKROOT:-/Users/solus/Documents/eden/eden-os/Developer/ravynOS.sdk}
exec "${XNU_WORK:?XNU_WORK not set}/bsd/sys/make_symbol_aliasing.sh" "$SDK" "$2"
