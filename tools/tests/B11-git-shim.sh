# SPDX-License-Identifier: MPL-2.0
# git entry for the Homebrew gate: answers Homebrew's `git --homebrew=print-path`
# (the real git rejects it) and runs the git staged in /tmp/b11-git.
d=/tmp/b11-git
for a in "$@"; do
	case $a in
	--homebrew=print-path)
		echo "$d/bin/git"
		exit 0
		;;
	esac
done
GIT_EXEC_PATH="$d/libexec/git-core" GIT_TEMPLATE_DIR="$d/share/git-core/templates" exec "$d/bin/git" "$@"
