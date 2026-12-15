# SPDX-License-Identifier: MPL-2.0
# C83 multiset comparator (same algorithm as C83probe --check) with the
# volatile lines dropped: sysconf_200 is _SC_PHYS_PAGES, a free-page count
# that changes between boots. Usage: awk -f this golden actual variants
{
	if ($0 ~ /^c83\.sysconf_200=/) next
	if (FILENAME == ARGV[1]) g[++ng] = $0
	else if (FILENAME == ARGV[2]) a[++na] = $0
	else v[++nv] = $0
}
END {
	diffs = 0; variants = 0; matched = 0
	for (x = 1; x <= ng; x++)
		for (y = 1; y <= na; y++)
			if (!gu[x] && !au[y] && g[x] == a[y]) {
				gu[x] = au[y] = 1; matched++; break
			}
	for (y = 1; y <= na; y++) {
		if (au[y]) continue
		isv = 0
		for (k = 1; k <= nv; k++)
			if (v[k] == a[y]) { isv = 1; break }
		if (!isv) { print "C83-DIFF extra=" a[y]; diffs++; continue }
		eq = index(a[y], "=")
		len = eq ? eq - 1 : length(a[y])
		for (x = 1; x <= ng; x++)
			if (!gu[x] && substr(g[x], 1, len) == substr(a[y], 1, len) &&
			    substr(g[x], len + 1, 1) == "=")
				gu[x] = 1
		print "C83-VARIANT " a[y]; variants++
	}
	for (x = 1; x <= ng; x++)
		if (!gu[x]) { print "C83-DIFF missing=" g[x]; diffs++ }
	if (diffs) {
		printf "C83-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants
		exit 1
	}
	printf "C83-CHECK PASS n=%d matched=%d variants=%d\n",
	    ng, matched, variants
}
