# D5: guest-side equivalent of `col -b` plus the man gate's whitespace
# normalisation.  mandoc's -Tascii text uses X^HX for bold and _^HX for
# italic; Apple's col -b prints only the final glyph in both cases.  After
# that, collapse horizontal whitespace and strip trailing whitespace so the
# byte stream can be hashed and compared with the host reference.  Bytes >=
# 0x80 are passed through untouched (UTF-8 typography from chars.c).
BEGIN { BS = sprintf("%c", 8) }
NR > 40 { next }
{
	line = ""
	for (i = 1; i <= length($0); i++) {
		c = substr($0, i, 1)
		if (c == "_" && substr($0, i + 1, 1) == BS) {
			i++
			continue
		}
		if (substr($0, i + 1, 1) == BS && substr($0, i + 2, 1) == c) {
			line = line c
			i += 2
			continue
		}
		if (c == BS)
			continue
		line = line c
	}
	gsub(/[ \t]+/, " ", line)
	sub(/[ \t]+$/, "", line)
	print line
}
