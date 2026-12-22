# SPDX-License-Identifier: MPL-2.0
# git entry for the B32 Homebrew breadth probe: answers Homebrew's
# `git --homebrew=print-path` and runs the git staged in /tmp/b32-git.
d=/tmp/b32-git
for a in "$@"; do
	case $a in
	--homebrew=print-path)
		echo "$d/bin/git"
		exit 0
		;;
	esac
done
GIT_EXEC_PATH="$d/libexec/git-core" GIT_TEMPLATE_DIR="$d/share/git-core/templates" exec "$d/bin/git" "$@"
