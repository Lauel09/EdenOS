.include "${.CURDIR}/Makefile"
kseq: .PHONY
	REPO=${.CURDIR} BUILD=${.CURDIR:H}/build sh ${.CURDIR}/tools/kbuild-safe.sh
