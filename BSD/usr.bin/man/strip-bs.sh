#!/bin/sh
# B3: strip roff backspace overstrike (e.g. N^HNA^HAM^HME^HE -> NAME).
# mandoc renders bold/italic with backspace overstrike, which a terminal
# displays correctly but a plain-text pager (MANPAGER=cat) shows as noise.
# This filter gives plain, readable output for non-interactive pagers.
BS=$(printf '\b')
exec sed "s/\\(.\\)${BS}\\1/\\1/g"
