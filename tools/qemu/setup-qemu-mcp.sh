#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu

REPO_URL="git+https://github.com/EarzuChan/EarzuQemuMcp"
export PATH="$HOME/.local/bin:/opt/homebrew/bin:/usr/local/bin:$PATH"

if ! command -v earzu-qemu-mcp >/dev/null 2>&1; then
    if command -v uv >/dev/null 2>&1; then
        uv tool install "$REPO_URL"
    elif command -v pipx >/dev/null 2>&1; then
        pipx install "$REPO_URL"
    else
        echo "setup-qemu-mcp: install uv (https://docs.astral.sh/uv/) or pipx first" >&2
        exit 1
    fi
fi

MCP_BIN=$(command -v earzu-qemu-mcp)
echo "setup-qemu-mcp: earzu-qemu-mcp -> $MCP_BIN"

for bin in qemu-system-aarch64 qemu-system-x86_64; do
    if command -v "$bin" >/dev/null 2>&1; then
        echo "setup-qemu-mcp: $bin -> $(command -v "$bin")"
    else
        echo "setup-qemu-mcp: warning: $bin not found (install via 'brew install qemu' or your OS package manager)" >&2
    fi
done

echo "setup-qemu-mcp: ready (repo MCP configs: .mcp.json, .gemini/settings.json, opencode.json)"
echo "setup-qemu-mcp: emit qemu_boot args with: sh tools/qemu/eden-desktop.sh --arch arm64 --reuse-img --prepare-img --print-mcp-args"
