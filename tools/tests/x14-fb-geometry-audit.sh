#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
fail=0
chk() {
if [ "$2" = "ok" ]; then echo "PASS $1"; else echo "FAIL $1"; fail=1; fi
}
SRC_WS="$ROOT/CoreServices/WindowServer/BSDFramebuffer.m $ROOT/CoreServices/WindowServer/WSDisplay.m $ROOT/CoreServices/WindowServer/WindowServer.m"
SRC_FB="$ROOT/Kernel/xnu/bsd/dev/fbdev.c"
SRC_GOP="$ROOT/Kernel/Extensions/IOGraphics/IOGOPFramebuffer.cpp $ROOT/tools/bootloader/uefi_stub_arm64.c $ROOT/tools/bootloader/uefi_stub.c"
r=$(rg -c 'FBIOGTYPE' $SRC_WS 2>/dev/null | head -1); [ -n "$r" ]; chk ws-fbiogtype-discovery "$([ $? = 0 ] && echo ok)"
rg -q 'FBIO_GETLINEWIDTH' $SRC_WS; chk ws-linewidth-discovery "$([ $? = 0 ] && echo ok)"
r=$(rg -n '\b(800x600|1024x768|800|600)\b' $SRC_WS $SRC_FB $SRC_GOP 2>/dev/null | grep -v '800000\|0x800\|6000' | head -3)
chk no-resolution-literals "$([ -z "$r" ] && echo ok)"
rg -q 'fbdev_video_ok' $SRC_FB; chk fbdev-video-validation "$([ $? = 0 ] && echo ok)"
rg -q 'v_baseAddr & ~' $SRC_FB; chk fbdev-base-mask "$([ $? = 0 ] && echo ok)"
rg -q 'presentPixels' $SRC_WS; chk ws-row-present "$([ $? = 0 ] && echo ok)"
rg -q 'mapSize' $SRC_WS; chk ws-mapsize-split "$([ $? = 0 ] && echo ok)"
rg -q 'exceeds framebuffer backing' $ROOT/CoreServices/WindowServer/WindowServer.m; chk ws-window-bounds "$([ $? = 0 ] && echo ok)"
rg -q 'boxH' $ROOT/CoreServices/WindowServer/LoginWindow/LoginBox.m; chk loginbox-clamp "$([ $? = 0 ] && echo ok)"
rg -q 'FrameBufferBase' $ROOT/tools/bootloader/uefi_stub_arm64.c; chk loader-gop-arm64 "$([ $? = 0 ] && echo ok)"
rg -q 'PixelsPerScanLine' $ROOT/tools/bootloader/uefi_stub.c; chk loader-gop-x86 "$([ $? = 0 ] && echo ok)"
rg -q 'v_rowBytes' $ROOT/Kernel/Extensions/IOGraphics/IOGOPFramebuffer.cpp; chk iogop-rowbytes "$([ $? = 0 ] && echo ok)"
if [ "$fail" = 0 ]; then echo "X14-AUDIT PASS"; else echo "X14-AUDIT FAIL"; fi
exit $fail
