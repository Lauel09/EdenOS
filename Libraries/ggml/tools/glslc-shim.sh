#!/bin/sh
# EdenOS build-time glslc -> glslangValidator shim for ggml-vulkan shader compilation.
# Runs ONLY on the build host during cross-compilation; never shipped to EdenOS sysroots.
set -eu

GLSLANG="${GLSLANG_VALIDATOR:-/opt/homebrew/bin/glslangValidator}"
if [ ! -x "$GLSLANG" ]; then
    GLSLANG="$(command -v glslangValidator || true)"
fi
if [ -z "$GLSLANG" ] || [ ! -x "$GLSLANG" ]; then
    echo "glslc-shim: glslangValidator not found" >&2
    exit 1
fi

STAGE=""
TARGET_ENV="vulkan1.2"
OUT_FILE=""
DEP_FILE=""
INPUT_FILE=""
EXTRA_ARGS=""

# Use positional array via set -- at the end; collect defines/flags carefully.
# Since defines may contain spaces (e.g. -DUNROLL=[[unroll]] or empty -DUNROLL=),
# use bash if available; re-exec under /bin/bash for safe array handling.
if [ -z "${BASH_VERSION:-}" ]; then
    exec /bin/bash "$0" "$@"
fi

ARGS=("-V" "--preamble-text" "#extension GL_GOOGLE_include_directive : enable")
while [ "$#" -gt 0 ]; do
    case "$1" in
        -fshader-stage=compute)
            ARGS+=("-S" "comp")
            ;;
        -fshader-stage=*)
            STAGE="${1#-fshader-stage=}"
            ARGS+=("-S" "$STAGE")
            ;;
        --target-env=*)
            TARGET_ENV="${1#--target-env=}"
            ARGS+=("--target-env" "$TARGET_ENV")
            ;;
        --target-env)
            shift
            TARGET_ENV="$1"
            ARGS+=("--target-env" "$TARGET_ENV")
            ;;
        -o)
            shift
            OUT_FILE="$1"
            ;;
        -o*)
            OUT_FILE="${1#-o}"
            ;;
        -MD)
            ;;
        -MF)
            shift
            DEP_FILE="$1"
            ;;
        -O|-O0|-Os)
            # glslangValidator has no -O flag; SPIR-V emitted by -V is valid directly
            ;;
        -g)
            ARGS+=("-g")
            ;;
        -D*|-I*)
            ARGS+=("$1")
            ;;
        -*)
            ;;
        *)
            INPUT_FILE="$1"
            ;;
    esac
    shift
done

if [ -z "$INPUT_FILE" ]; then
    echo "glslc-shim: missing input shader file" >&2
    exit 1
fi

TMP_OUT=""
if [ "$OUT_FILE" = "-" ] || [ -z "$OUT_FILE" ]; then
    TMP_OUT="$(mktemp /tmp/ggml-spv-XXXXXX.spv)"
    trap 'rm -f "$TMP_OUT"' EXIT
    ARGS+=("-o" "$TMP_OUT")
else
    ARGS+=("-o" "$OUT_FILE")
fi

ARGS+=("$INPUT_FILE")

OUTPUT="$("$GLSLANG" "${ARGS[@]}" 2>&1)" && RC=0 || RC=$?
if [ "$RC" -ne 0 ]; then
    # Forward diagnostics to stderr so both CMake feature checks and vulkan-shaders-gen see them
    printf '%s\n' "$OUTPUT" >&2
    exit "$RC"
fi

if [ -n "$DEP_FILE" ] && [ -n "$OUT_FILE" ] && [ "$OUT_FILE" != "-" ]; then
    printf '%s: %s\n' "$OUT_FILE" "$INPUT_FILE" > "$DEP_FILE"
fi

if [ -n "$TMP_OUT" ]; then
    cat "$TMP_OUT"
fi
exit 0
