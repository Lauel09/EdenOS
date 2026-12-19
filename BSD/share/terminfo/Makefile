# SPDX-License-Identifier: MPL-2.0
# Compile and stage Darwin hex-directory terminfo database (/usr/share/terminfo)
# from BSD/lib/ncurses/misc/terminfo.src into ${SYSROOT_DIR}/usr/share/terminfo.

TIC ?= /opt/homebrew/opt/ncurses/bin/tic
INFOCMP ?= /opt/homebrew/opt/ncurses/bin/infocmp
TERMINFO_SRC ?= ${.CURDIR}/../../lib/ncurses/misc/terminfo.src
TERMINFO_ENTRIES ?= xterm,xterm-256color,xterm-color,xterm-16color,xterm-88color,xterm-new,xterm-direct,screen,screen-256color,tmux,tmux-256color,vt100,vt100-am,vt102,vt220,dumb,ansi,linux,rxvt,rxvt-256color,alacritty,unknown

all: install

install:
	@test -n "${SYSROOT_DIR}" || (echo "SYSROOT_DIR not set" >&2; exit 1)
	mkdir -p "${SYSROOT_DIR}/usr/share/terminfo"
	"${TIC}" -x -o "${SYSROOT_DIR}/usr/share/terminfo" -e "${TERMINFO_ENTRIES}" "${TERMINFO_SRC}"
	"${INFOCMP}" -x -A "${SYSROOT_DIR}/usr/share/terminfo" xterm-256color \
		| sed -e 's/smcup=\\E\[?1049h\\E\[22;0;0t/smcup=\\E[?1049h/g' \
		      -e 's/rmcup=\\E\[?1049l\\E\[23;0;0t/rmcup=\\E[?1049l/g' \
		| "${TIC}" -x -o "${SYSROOT_DIR}/usr/share/terminfo" -
