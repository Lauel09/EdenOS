#!/bin/sh
# Uniform host-side logging channel for tools/*.sh.
#
# One line format everywhere:
#
#     HH:MM:SS LEVEL  component  message
#     12:03:41 INFO   xnu-boot   staged test job /System/Library/LaunchDaemons/x.plist
#     12:03:58 ERROR  xnu-boot   no kernel at /path (build it: tools/macbuild.sh --stage Kernel)
#
# Levels: DEBUG INFO NOTE WARN ERROR FATAL.  INFO and above go to the terminal
# (DEBUG only with LOG_LEVEL=debug); WARN and above go to stderr.  When
# LOG_FILE is set every line, including DEBUG, is also appended there, without
# colour, so a run always leaves a complete record next to its serial.log.
#
# Usage:
#     . "$(dirname "$0")/lib/log.sh"
#     LOG_COMPONENT=xnu-boot
#     LOG_FILE=$OUT/host.log        # optional
#     log_info  "booting kernel $k"
#     log_warn  "no qemu-int.log"
#     log_fatal "no kernel at $k" 2 # prints, then exits with status 2
#
# Environment: LOG_LEVEL=debug|info|warn|error, NO_COLOR=1, LOG_COMPONENT.
# POSIX sh only; safe to source from scripts that use `set -eu`.

: "${LOG_COMPONENT:=${0##*/}}"
: "${LOG_LEVEL:=info}"
LOG_FILE=${LOG_FILE:-}

if [ -z "${NO_COLOR:-}" ] && { [ -t 1 ] || [ -n "${LOG_FORCE_COLOR:-}" ]; }; then
    _LC_RESET=$(printf '\033[0m');  _LC_DIM=$(printf '\033[2m')
    _LC_RED=$(printf '\033[31m');   _LC_GREEN=$(printf '\033[32m')
    _LC_YELLOW=$(printf '\033[33m'); _LC_CYAN=$(printf '\033[36m')
    _LC_BOLDRED=$(printf '\033[1;31m')
else
    _LC_RESET= _LC_DIM= _LC_RED= _LC_GREEN= _LC_YELLOW= _LC_CYAN= _LC_BOLDRED=
fi

# _log_rank LEVEL  numeric rank so thresholds compare with -ge.
_log_rank() {
    case $1 in
        DEBUG|debug) echo 0 ;;
        INFO|info|NOTE) echo 1 ;;
        WARN|warn) echo 2 ;;
        ERROR|error) echo 3 ;;
        FATAL|fatal) echo 4 ;;
        *) echo 1 ;;
    esac
}

# _log_emit LEVEL MESSAGE...  the single place that formats and routes a line.
_log_emit() {
    _lvl=$1; shift
    _ts=$(date +%H:%M:%S)
    if [ -n "$LOG_FILE" ]; then
        printf '%s %-5s %-10s %s\n' "$_ts" "$_lvl" "$LOG_COMPONENT" "$*" >> "$LOG_FILE"
    fi
    [ "$(_log_rank "$_lvl")" -ge "$(_log_rank "$LOG_LEVEL")" ] || return 0
    case $_lvl in
        DEBUG) _col=$_LC_DIM ;;
        INFO)  _col=$_LC_CYAN ;;
        NOTE)  _col=$_LC_GREEN ;;
        WARN)  _col=$_LC_YELLOW ;;
        ERROR) _col=$_LC_RED ;;
        FATAL) _col=$_LC_BOLDRED ;;
        *)     _col= ;;
    esac
    if [ "$(_log_rank "$_lvl")" -ge 2 ]; then _fd=2; else _fd=1; fi
    printf '%s%s%s %s%-5s%s %-10s %s\n' \
        "$_LC_DIM" "$_ts" "$_LC_RESET" "$_col" "$_lvl" "$_LC_RESET" \
        "$LOG_COMPONENT" "$*" >&"$_fd"
}

log_debug() { _log_emit DEBUG "$*"; }
log_info()  { _log_emit INFO  "$*"; }
log_note()  { _log_emit NOTE  "$*"; }   # a good outcome worth highlighting
log_warn()  { _log_emit WARN  "$*"; }
log_error() { _log_emit ERROR "$*"; }

# log_fatal MESSAGE [STATUS]  log at FATAL and exit (default status 1).
log_fatal() {
    _msg=$1
    _log_emit FATAL "$_msg"
    exit "${2:-1}"
}

# log_section TITLE  a visible phase divider (always shown, also in LOG_FILE).
log_section() {
    _log_emit INFO "---- $* ----"
}
