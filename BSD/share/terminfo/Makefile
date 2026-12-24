# SPDX-License-Identifier: MPL-2.0
# Compile and stage Darwin hex-directory terminfo database (/usr/share/terminfo)
# from BSD/lib/ncurses/misc/terminfo.src into ${SYSROOT_DIR}/usr/share/terminfo.

TIC ?=
INFOCMP ?=
TERMINFO_SRC ?= ${.CURDIR}/../../lib/ncurses/misc/terminfo.src
TERMINFO_ENTRIES ?= xterm,xterm-256color,xterm-color,xterm-16color,xterm-88color,xterm-new,xterm-direct,screen,screen-256color,tmux,tmux-256color,vt100,vt100-am,vt102,vt220,dumb,ansi,linux,rxvt,rxvt-256color,alacritty,unknown

all: install

install:
	@test -n "${SYSROOT_DIR}" || (echo "SYSROOT_DIR not set" >&2; exit 1)
	@tic_bin="${TIC}"; infocmp_bin="${INFOCMP}"; \
	if [ -z "$$tic_bin" ] || [ -z "$$infocmp_bin" ]; then \
		_nc_pfx=""; \
		if command -v brew >/dev/null 2>&1; then \
			_nc_pfx="$$(brew --prefix ncurses 2>/dev/null || true)"; \
		fi; \
		[ -z "$$tic_bin" ] && [ -n "$$_nc_pfx" ] && [ -x "$$_nc_pfx/bin/tic" ] && tic_bin="$$_nc_pfx/bin/tic"; \
		[ -z "$$infocmp_bin" ] && [ -n "$$_nc_pfx" ] && [ -x "$$_nc_pfx/bin/infocmp" ] && infocmp_bin="$$_nc_pfx/bin/infocmp"; \
		[ -z "$$tic_bin" ] && tic_bin="$$(command -v tic 2>/dev/null || echo /usr/bin/tic)"; \
		[ -z "$$infocmp_bin" ] && infocmp_bin="$$(command -v infocmp 2>/dev/null || echo /usr/bin/infocmp)"; \
	fi; \
	mkdir -p "${SYSROOT_DIR}/usr/share/terminfo" && \
	"$$tic_bin" -x -o "${SYSROOT_DIR}/usr/share/terminfo" -e "${TERMINFO_ENTRIES}" "${TERMINFO_SRC}" && \
	"$$infocmp_bin" -x -A "${SYSROOT_DIR}/usr/share/terminfo" xterm-256color \
		| sed -e 's/smcup=\\E\[?1049h\\E\[22;0;0t/smcup=\\E[?1049h/g' \
		      -e 's/rmcup=\\E\[?1049l\\E\[23;0;0t/rmcup=\\E[?1049l/g' \
		| "$$tic_bin" -x -o "${SYSROOT_DIR}/usr/share/terminfo" -
