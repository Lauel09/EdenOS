# SPDX-License-Identifier: MPL-2.0
# Compile and stage Darwin hex-directory terminfo database (/usr/share/terminfo)
# from BSD/lib/ncurses/misc/terminfo.src into ${SYSROOT_DIR}/usr/share/terminfo.

TIC ?=
INFOCMP ?=
TERMINFO_SRC ?= ${.CURDIR}${CURDIR}/../../lib/ncurses/misc/terminfo.src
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
		if [ -z "$$_nc_pfx" ] || [ ! -x "$$_nc_pfx/bin/tic" ]; then \
			for _p in $${HOMEBREW_PREFIX:+"$$HOMEBREW_PREFIX/opt/ncurses"} /opt/homebrew/opt/ncurses /usr/local/opt/ncurses; do \
				if [ -x "$$_p/bin/tic" ] && [ -x "$$_p/bin/infocmp" ]; then \
					_nc_pfx="$$_p"; \
					break; \
				fi; \
			done; \
		fi; \
		[ -z "$$tic_bin" ] && [ -n "$$_nc_pfx" ] && [ -x "$$_nc_pfx/bin/tic" ] && tic_bin="$$_nc_pfx/bin/tic"; \
		[ -z "$$infocmp_bin" ] && [ -n "$$_nc_pfx" ] && [ -x "$$_nc_pfx/bin/infocmp" ] && infocmp_bin="$$_nc_pfx/bin/infocmp"; \
		[ -z "$$tic_bin" ] && tic_bin="$$(command -v tic 2>/dev/null || echo /usr/bin/tic)"; \
		[ -z "$$infocmp_bin" ] && infocmp_bin="$$(command -v infocmp 2>/dev/null || echo /usr/bin/infocmp)"; \
	fi; \
	if [ ! -x "$$tic_bin" ] || [ ! -x "$$infocmp_bin" ]; then \
		echo "terminfo: required ncurses tic (>= 6.1) and infocmp not found (resolved tic=$$tic_bin infocmp=$$infocmp_bin); install ncurses >= 6.1 or pass TIC=<path> INFOCMP=<path>" >&2; \
		exit 1; \
	fi; \
	_tic_ver="$$("$$tic_bin" -V 2>/dev/null || true)"; \
	_tic_ok=0; \
	case "$$_tic_ver" in \
		*"ncurses "*) \
			_tic_num="$$(printf '%s\n' "$$_tic_ver" | sed -n 's/.*ncurses \([0-9][0-9]*\.[0-9][0-9]*\).*/\1/p')"; \
			_tic_maj="$${_tic_num%%.*}"; \
			_tic_min="$${_tic_num#*.}"; \
			if [ -n "$$_tic_maj" ] && [ -n "$$_tic_min" ]; then \
				if [ "$$_tic_maj" -gt 6 ] || { [ "$$_tic_maj" -eq 6 ] && [ "$$_tic_min" -ge 1 ]; }; then \
					_tic_ok=1; \
				fi; \
			fi; \
			;; \
	esac; \
	if [ "$$_tic_ok" -ne 1 ]; then \
		echo "terminfo: $$tic_bin ($${_tic_ver:-unknown version}) is too old to compile ${TERMINFO_SRC}; ncurses tic >= 6.1 is required (install ncurses or pass TIC=<path> INFOCMP=<path>)" >&2; \
		exit 1; \
	fi; \
	_tmp_dir="$$(mktemp -d "$${TMPDIR:-/tmp}/eden-terminfo.XXXXXX")"; \
	trap 'rm -rf "$$_tmp_dir"' EXIT INT TERM; \
	"$$tic_bin" -x -o "$$_tmp_dir" -e "${TERMINFO_ENTRIES}" "${TERMINFO_SRC}" && \
	"$$infocmp_bin" -x -A "$$_tmp_dir" xterm-256color \
		| sed -e 's/smcup=\\E\[?1049h\\E\[22;0;0t/smcup=\\E[?1049h/g' \
		      -e 's/rmcup=\\E\[?1049l\\E\[23;0;0t/rmcup=\\E[?1049l/g' \
		| "$$tic_bin" -x -o "$$_tmp_dir" - && \
	mkdir -p "${SYSROOT_DIR}/usr/share" && \
	_stage_dir="${SYSROOT_DIR}/usr/share/.terminfo.new.$$$$" && \
	rm -rf "$$_stage_dir" && \
	cp -R "$$_tmp_dir" "$$_stage_dir" && \
	rm -rf "${SYSROOT_DIR}/usr/share/terminfo" && \
	mv "$$_stage_dir" "${SYSROOT_DIR}/usr/share/terminfo"
