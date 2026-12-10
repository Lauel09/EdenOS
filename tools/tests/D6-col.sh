#!/bin/sh
# D6: minimal col(1) -b for the man-page gate.  Apple's col -b suppresses
# backspaces and prints only the last character written.  mandoc's text output
# uses X^HX for bold and _^HX for italic, so both reduce to X.
# This is a test helper installed by tools/tests/D6-man-gate.sh, not a shipped
# tool; it is not built or installed by world.
BS=$(printf '\b')
exec sed -e "s/_${BS}//g" -e "s/\(.\)${BS}\1/\1/g" -e "s/${BS}//g"
