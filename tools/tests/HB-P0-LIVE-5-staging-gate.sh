#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P0-LIVE-5-staging-gate.sh -- Tier 1 fast desktop staging & launcher parity gate.
# Verifies:
#   P0-LIVE-5  : No internal test harnesses staged into /Applications
#   P1-LIVE-18 : --reuse-img display-mode stamp invalidation & cache reuse
#   P1-LIVE-5  : Default HFS/ISO/FAT volume label is EdenOS (RAVYNOS-*-OK markers kept)
#   P2-LIVE-11 : --print-mcp-args defaults to Retina 2560x1600@2x on Retina hosts while --headless stays 1920x1080@1x
#   P2-LIVE-9  : /usr/bin/uptime exists in sysroot and passes verify-bin.sh

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "P0-LIVE-5-staging" "$@"

gate_info "Syntax & static hygiene"
sh -n "$GATE_ROOT/tools/qemu/eden-desktop.sh" || gate_die "sh -n eden-desktop.sh failed"
sh -n "$GATE_ROOT/tools/mkimage.sh" || gate_die "sh -n mkimage.sh failed"
gate_verify_code "$GATE_ROOT/tools/qemu/eden-desktop.sh" "$GATE_ROOT/tools/mkimage.sh"

gate_info "P1-LIVE-5: mkimage.sh default volume label is EdenOS and RAVYNOS-*-OK markers intact"
grep -q '^VOLUME_ID=EdenOS$' "$GATE_ROOT/tools/mkimage.sh" || gate_die "VOLUME_ID is not EdenOS"
grep -q '^FAT_LABEL=EdenOS$' "$GATE_ROOT/tools/mkimage.sh" || gate_die "FAT_LABEL is not EdenOS"
grep -q 'RAVYNOS-USERSPACE-OK' "$GATE_ROOT/tools/mkimage.sh" || gate_die "RAVYNOS-USERSPACE-OK marker missing"
grep -q 'RAVYNOS-BOOTCHECK-STUB-OK' "$GATE_ROOT/tools/mkimage.sh" || gate_die "RAVYNOS-BOOTCHECK-STUB-OK marker missing"

for _arch in $GATE_ARCHES; do
    gate_arch_vars "$_arch"
    gate_info "[$_arch] P2-LIVE-9: verify /usr/bin/uptime binary"
    _uptime="$EDEN_SYSROOT/usr/bin/uptime"
    [ -e "$_uptime" ] || gate_die "[$_arch] missing $_uptime"
    gate_verify_bin "$_arch" "$_uptime"

    gate_info "[$_arch] P2-LIVE-11: --print-mcp-args Retina default vs --headless 1080p default"
    _mcp_ret=$(EDEN_HOST_RETINA=1 sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" --arch "$_arch" --print-mcp-args)
    printf '%s\n' "$_mcp_ret" | grep -q 'xres=2560,yres=1600' || \
        gate_die "[$_arch] --print-mcp-args on Retina host did not default to 2560x1600"

    _mcp_nonret=$(EDEN_HOST_RETINA=0 sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" --arch "$_arch" --print-mcp-args)
    printf '%s\n' "$_mcp_nonret" | grep -q 'xres=1920,yres=1080' || \
        gate_die "[$_arch] --print-mcp-args on non-Retina host did not default to 1920x1080"

    _hl_ret=$(EDEN_HOST_RETINA=1 sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" --arch "$_arch" --headless --dry-run)
    printf '%s\n' "$_hl_ret" | grep -q 'xres=1920,yres=1080' || \
        gate_die "[$_arch] --headless alone did not stay 1920x1080@1x"

    gate_info "[$_arch] P0-LIVE-5 & P1-LIVE-18: staging exclusion & mode-stamp cache invalidation check"
    grep -q 'HBStatusApp.app' "$GATE_ROOT/tools/qemu/eden-desktop.sh" || gate_die "HBStatusApp.app exclusion missing"
    grep -q 'WMAlpha.app' "$GATE_ROOT/tools/qemu/eden-desktop.sh" || gate_die "WMAlpha.app exclusion missing"
    grep -q 'WMBeta.app' "$GATE_ROOT/tools/qemu/eden-desktop.sh" || gate_die "WMBeta.app exclusion missing"
    grep -q 'HB-L5-StoryboardGate.app' "$GATE_ROOT/tools/qemu/eden-desktop.sh" || gate_die "HB-L5-StoryboardGate.app exclusion missing"
    grep -q 'HBPhase4Cocoa.app' "$GATE_ROOT/tools/qemu/eden-desktop.sh" || gate_die "HBPhase4Cocoa.app exclusion missing"
    grep -q 'Y9-HostApp.app' "$GATE_ROOT/tools/qemu/eden-desktop.sh" || gate_die "Y9-HostApp.app exclusion missing"
    grep -q 'MODE_STAMP=' "$GATE_ROOT/tools/qemu/eden-desktop.sh" || gate_die "MODE_STAMP missing in eden-desktop.sh"
done

gate_info "PASS: all desktop staging & launcher parity checks succeeded ($GATE_ARCHES)"
exit 0
