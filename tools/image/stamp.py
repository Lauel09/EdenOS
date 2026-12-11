#!/usr/bin/env python3
"""A4: content stamp for everything xnu-boot.sh stages into root.img.

Prints one stable sha256 derived from the metadata (path, type, size, mtime_ns,
mode) of every file/dir/symlink that xnu-boot.sh copies into the HFS root
volume, plus the mtimes of the staging tools themselves.  One os.walk per
source tree and no file-content reads, so it is cheap enough to compute on
every boot; adding, removing or changing any staged input changes the stamp.

This is deliberately a *metadata* stamp: a file whose bytes change without a
size or mtime change is outside what bmake/cp produce in this workflow.  It is
used only to decide whether a previously built root.img can be reused.

Usage:
    stamp.py ROOT BUILD_DIR [--sysroot NAME] [--job PLIST ...]

--sysroot NAME names the sysroot directory under BUILD_DIR (default
"sysroot"; xnu-boot.sh passes "sysroot-arm64" for --arch arm64 so an arm64
root image never reuses an x86_64-stamped cache entry, or vice versa).
"""
import hashlib
import os
import sys

# Rel paths under BUILD_DIR/sysroot that xnu-boot.sh copies into ROOT_STAGE.
SYSROOT_TREES = (
    "bin", "usr/bin", "usr/libexec", "sbin", "usr/sbin", "usr/local/bin",
    "usr/lib", "usr/share/zsh",
    # B4: defect 6 / A1 cross-lane request -- xnu-boot.sh now stages these into
    # root.img, so a change in either must invalidate the cached image.
    "usr/share/man",
    # C2/D6: the Citrus esdb/csmapper data is staged at Apple's fixed path;
    # a change there must invalidate the cached root.img too.
    "usr/share/i18n",
    "System/Library/Colors",
    "System/Library/Frameworks",
    # D4/S10: SkyLight is staged from PrivateFrameworks at its Apple install
    # path; the Frameworks fallback copy is deliberately not staged.
    "System/Library/PrivateFrameworks",
    "System/Library/LaunchDaemons",
    "private/etc",
)
# Single files that may or may not exist.
SYSROOT_FILES = (
    "System/Library/CoreServices/SystemVersion.plist",
)
SYSROOT_DIRS = (
    "System/Library/CoreServices/WindowServer.app",
)
# Files from the source tree (BSD/etc distribution files) and the tools whose
# behaviour decides what lands in the image.
SOURCE_FILES = (
    "BSD/etc/master.passwd", "BSD/etc/passwd", "BSD/etc/group",
    "BSD/etc/hosts", "BSD/etc/shells", "BSD/etc/profile",
    "BSD/etc/zprofile", "BSD/etc/zshrc",
    "tools/xnu-boot.sh", "tools/image/hfs.py", "tools/symaudit.py",
)
# D6: Apple man pages staged straight from the source tree (see xnu-boot.sh).
SOURCE_DIRS = (
    "BSD/usr.bin/man/pages",
    "BSD/share/locale",
)


def add_path(h, path, rel):
    """Fold one filesystem object's identity into h."""
    try:
        st = os.lstat(path)
    except OSError as e:
        h.update(("MISSING %s %s\n" % (rel, e.errno)).encode())
        return
    kind = "l" if os.path.islink(path) else ("d" if os.path.isdir(path) else "f")
    target = os.readlink(path) if kind == "l" else ""
    h.update(("%s|%s|%s|%d|%d|%o\n" % (
        rel, kind, target, st.st_size, st.st_mtime_ns, st.st_mode & 0o7777,
    )).encode("utf-8", "replace"))
    # Metadata only: reading the full userland (~GB) on every boot would cost
    # as much as the image build we are trying to skip.  size + mtime_ns + mode
    # covers every change bmake/cp can make to a staged input.


def walk(h, base, rel):
    """Fold a whole tree into h with deterministic ordering."""
    path = os.path.join(base, rel)
    add_path(h, path, rel)
    if not os.path.isdir(path) or os.path.islink(path):
        return
    for root, dirs, files in os.walk(path, topdown=True):
        dirs.sort()
        files.sort()
        for name in files + dirs:
            full = os.path.join(root, name)
            r = os.path.relpath(full, base)
            add_path(h, full, r)


def main(argv):
    args = list(argv)
    if len(args) < 2:
        print("stamp.py: usage: ROOT BUILD_DIR [--sysroot NAME] [--job PLIST ...]",
              file=sys.stderr)
        return 2
    root, build = args[0], args[1]
    sysroot_name = "sysroot"
    jobs = []
    i = 2
    while i < len(args):
        if args[i] == "--sysroot" and i + 1 < len(args):
            sysroot_name = args[i + 1]; i += 2
        elif args[i] == "--job" and i + 1 < len(args):
            jobs.append(args[i + 1]); i += 2
        else:
            print("stamp.py: unknown arg %s" % args[i], file=sys.stderr)
            return 2
    sysroot = os.path.join(build, sysroot_name)

    h = hashlib.sha256()
    # The sysroot name is part of the stamp: identical metadata in sysroot
    # and sysroot-arm64 must not collide across architectures.  The default
    # name keeps the exact v1 bytes so existing x86_64 cache entries still hit.
    if sysroot_name == "sysroot":
        h.update(b"ravyn-rootimg-stamp-v1\n")
    else:
        h.update(("ravyn-rootimg-stamp-v1 sysroot=%s\n" % sysroot_name).encode())
    for rel in SYSROOT_TREES:
        walk(h, sysroot, rel)
    for rel in SYSROOT_FILES:
        add_path(h, os.path.join(sysroot, rel), "sysroot:" + rel)
    for rel in SYSROOT_DIRS:
        walk(h, sysroot, rel)
    for rel in SOURCE_FILES:
        add_path(h, os.path.join(root, rel), "source:" + rel)
    for rel in SOURCE_DIRS:
        walk(h, root, rel)
    for job in jobs:
        add_path(h, job, "job:" + os.path.basename(job))
    print(h.hexdigest())
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
