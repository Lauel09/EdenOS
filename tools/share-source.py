#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Share a checkout's unchanged source files with the main checkout (APFS clones).

Usage: share-source.py [--dry] MAIN CHECKOUT

`git worktree add` writes a full second copy of the source. Each tracked file that is byte for
byte the same as in MAIN is replaced by a copy-on-write clone: same content, mode and time, no
extra disk space, and a later edit in either checkout stays in that checkout. Everything else
(changed, untracked and ignored files) is left alone.
"""
import ctypes
import os
import shutil
import stat
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

libc = ctypes.CDLL(None, use_errno=True)
CLONE_NOFOLLOW = 1
BLOCK = 1 << 20


def git(repo, *args):
    out = subprocess.run(["git", "-C", repo, *args], capture_output=True, check=True).stdout
    return [x for x in out.split(b"\0") if x]


def clean_files(repo):
    # diff, not diff-files: a file whose time alone changed (track.sh sets times) is not a change
    changed = set(git(repo, "diff", "--no-ext-diff", "--name-only", "-z"))
    rows = (r.split(b"\t", 1) for r in git(repo, "ls-files", "-s", "-z"))
    return {path: meta for meta, path in rows if meta.startswith(b"100") and path not in changed}


def key(st):
    return st.st_ino, st.st_size, st.st_mtime_ns, st.st_ctime_ns, st.st_mode


def same_bytes(a, b):
    with open(a, "rb", buffering=0) as fa, open(b, "rb", buffering=0) as fb:
        while True:
            x, y = fa.read(BLOCK), fb.read(BLOCK)
            if x != y:
                return False
            if not x:
                return True


def share(job):
    src, dst, tmp = job
    try:
        old = os.lstat(dst)
        if not stat.S_ISREG(old.st_mode) or old.st_nlink != 1 or old.st_size == 0:
            return 0
        if os.lstat(src).st_size != old.st_size:
            return 0
        if libc.clonefile(src, tmp, CLONE_NOFOLLOW):
            raise OSError(ctypes.get_errno(), "clonefile")
        # the clone is compared, not the original, so an edit in MAIN meanwhile cannot slip in
        if same_bytes(tmp, dst):
            os.chmod(tmp, stat.S_IMODE(old.st_mode))
            os.utime(tmp, ns=(old.st_atime_ns, old.st_mtime_ns))
            if key(os.lstat(dst)) == key(old):
                os.rename(tmp, dst)
                return old.st_blocks * 512
        os.unlink(tmp)
        return 0
    except FileNotFoundError:
        # a sparse checkout, or removed meanwhile: nothing to share. Only the clone may be left over
        if os.path.lexists(tmp):
            os.unlink(tmp)
        return 0
    except OSError as e:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        return e


def main():
    args = sys.argv[1:]
    dry = "--dry" in args
    args = [a for a in args if a != "--dry"]
    if len(args) != 2:
        sys.exit(__doc__)
    top, checkout = (os.path.realpath(a) for a in args)
    if top == checkout or os.stat(top).st_dev != os.stat(checkout).st_dev:
        sys.exit("share-source: need two checkouts on the same volume")
    ours, theirs = clean_files(top), clean_files(checkout)
    paths = [p for p in theirs if ours.get(p) == theirs[p]]
    if dry:
        print(f"share-source: would share {len(paths)} of {len(theirs)} files in {checkout}")
        return 0
    # beside the checkout, not in it: a killed run leaves nothing in the source tree
    work = os.path.join(os.path.dirname(checkout), ".share-source." + os.path.basename(checkout))
    shutil.rmtree(work, ignore_errors=True)
    os.mkdir(work)
    try:
        b = os.fsencode
        jobs = ((os.path.join(b(top), p), os.path.join(b(checkout), p), os.path.join(b(work), b(str(i))))
                for i, p in enumerate(paths))
        with ThreadPoolExecutor(4) as pool:
            results = list(pool.map(share, jobs))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    errors = [r for r in results if isinstance(r, OSError)]
    sizes = [r for r in results if not isinstance(r, OSError)]
    # the files have new inode numbers; let git record them now
    subprocess.run(["git", "-C", checkout, "update-index", "-q", "--refresh"], capture_output=True)
    print(f"share-source: {sum(1 for s in sizes if s)} of {len(theirs)} files shared, "
          f"{sum(sizes) / 2**30:.1f} GiB, {len(errors)} errors in {checkout}")
    if errors:
        print(f"share-source: first error: {errors[0]}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
