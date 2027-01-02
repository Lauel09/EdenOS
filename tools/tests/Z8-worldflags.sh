# Z8: shared "same warnings as world" policy for the private build helpers.
# Source this from a helper; do not execute it directly.
#
# `world` does not apply one warning level to the whole tree: each component's
# own Makefile decides.  BSD leaf tools use the bmake default MK_WERROR=yes
# (with DEFAULTWARNS=6, i.e. -Werror + the WARNS=6 set from bsd.sys.mk), while
# the Objective-C frameworks deliberately set MK_WERROR=no:
#   Frameworks/CoreGraphics/Makefile:2   MK_WERROR = no
#   Frameworks/SkyLight/Makefile:6       MK_WERROR = no
#   Frameworks/AppKit/Makefile:4         MK_WERROR = no
#   CoreServices/WindowServer/Makefile:27 MK_WERROR= no
# A private helper must match its component, not be uniformly strict: adding
# -Werror to the framework helpers made them stricter than world and broke the
# build on EdenOS-original warnings.  Conversely w3-build.sh used to append
# -Wno-error to a BSD leaf build, letting a change pass the helper that world
# rejected -- three sprints running.
#
# z8_world_warn_flags DIR
#   Print -Werror iff `world` would compile DIR with -Werror (i.e. the
#   component Makefile does not set MK_WERROR=no); print nothing otherwise.
#   The component Makefile is the ground truth, so the answer tracks it if a
#   later sprint changes the policy.
z8_world_warn_flags() {
    _z8_dir=${1:-.}
    [ -f "$_z8_dir/Makefile" ] || return 0
    # The component Makefiles include rvn.framework.mk / rvn.app.mk, so bmake
    # needs the tree's -m path; without it the parse fails and -V is empty.
    _z8_mk=${ROOT:-.}/BSD/share/mk
    _z8_v=$(env -u SUBDIR bmake -m "$_z8_mk" -C "$_z8_dir" -V MK_WERROR 2>/dev/null | head -1)
    case $_z8_v in
      yes|no) ;;
      # Some Makefiles (WindowServer) cannot be evaluated standalone: bmake
      # writes "stopped making" to *stdout*, so -V is neither yes nor no.
      # Read the literal assignment; that is what bmake sees in the real tree.
      *)
        if grep -Eq '^[[:space:]]*MK_WERROR[[:space:]]*=[[:space:]]*no' "$_z8_dir/Makefile"; then
            _z8_v=no
        else
            _z8_v=yes
        fi
        ;;
    esac
    [ "$_z8_v" = no ] || printf '%s' '-Werror'
}
