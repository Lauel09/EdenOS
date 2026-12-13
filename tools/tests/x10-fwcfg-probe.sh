#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT="$REPO/out/X10"
SRC="$REPO/tools/bootloader/uefi_stub_arm64.c"
mkdir -p "$OUT/probe-tmp"
fail=0
say() { printf '%s\n' "$*"; }
if ! command -v dtc >/dev/null 2>&1; then say "FAIL dtc-missing host probe needs dtc"; exit 1; fi
if ! command -v cc >/dev/null 2>&1; then say "FAIL cc-missing host probe needs cc"; exit 1; fi
sed -n '/x10-probe:begin/,/x10-probe:end/p' "$SRC" > "$OUT/probe-tmp/slice.c"
if ! grep -q 'fdt_fwcfg_reg' "$OUT/probe-tmp/slice.c"; then say "FAIL slice-missing no x10 walker in $SRC"; exit 1; fi
cat > "$OUT/probe-tmp/harness-head.c" <<'EOF'
#include <stdio.h>
#include <stdlib.h>
typedef unsigned char UINT8;
typedef unsigned int UINT32;
typedef unsigned long long UINT64;
typedef unsigned long long UINTN;
#define FDT_MAGIC 0xD00DFEEDu
#define FDT_BEGIN_NODE 1u
#define FDT_END_NODE 2u
#define FDT_PROP 3u
#define FDT_NOP 4u
#define FDT_END 9u
static UINT32 fdt_be32(const UINT8 *p)
{
    return ((UINT32)p[0] << 24) | ((UINT32)p[1] << 16) | ((UINT32)p[2] << 8) | (UINT32)p[3];
}
EOF
cat > "$OUT/probe-tmp/harness-tail.c" <<'EOF'
int main(int argc, char **argv)
{
    FILE *f;
    UINT8 *buf;
    long n;
    UINT64 a = 0, s = 0;
    int r;
    if (argc != 2) { return 2; }
    f = fopen(argv[1], "rb");
    if (!f) { return 2; }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 2; }
    n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 2; }
    buf = malloc(n > 0 ? (size_t)n : 1);
    if (!buf) { fclose(f); return 2; }
    if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 2; }
    fclose(f);
    r = fdt_fwcfg_reg(buf, &a, &s);
    if (r) { printf("addr=0x%llx size=0x%llx\n", a, s); }
    else { printf("NONE\n"); }
    free(buf);
    return 0;
}
EOF
cat "$OUT/probe-tmp/harness-head.c" "$OUT/probe-tmp/slice.c" "$OUT/probe-tmp/harness-tail.c" > "$OUT/probe-tmp/harness.c"
if ! cc -O1 -Wall -Werror -o "$OUT/probe-tmp/harness" "$OUT/probe-tmp/harness.c" 2> "$OUT/probe-tmp/cc.log"; then
    say "FAIL harness-build see $OUT/probe-tmp/cc.log"; cat "$OUT/probe-tmp/cc.log"; exit 1
fi
H="$OUT/probe-tmp/harness"
cat > "$OUT/probe-tmp/virt.dts" <<'EOF'
/dts-v1/;
/ {
    #address-cells = <2>;
    #size-cells = <2>;
    fw-cfg@9020000 {
        dma-coherent;
        reg = <0x00 0x9020000 0x00 0x18>;
        compatible = "qemu,fw-cfg-mmio";
    };
};
EOF
cat > "$OUT/probe-tmp/moved1.dts" <<'EOF'
/dts-v1/;
/ {
    #address-cells = <1>;
    #size-cells = <1>;
    fw-cfg@12340000 {
        reg = <0x12340000 0x18>;
        compatible = "qemu,fw-cfg-mmio";
    };
};
EOF
cat > "$OUT/probe-tmp/none.dts" <<'EOF'
/dts-v1/;
/ {
    #address-cells = <2>;
    #size-cells = <2>;
    chosen { };
};
EOF
cat > "$OUT/probe-tmp/disabled.dts" <<'EOF'
/dts-v1/;
/ {
    #address-cells = <2>;
    #size-cells = <2>;
    fw-cfg@9020000 {
        status = "disabled";
        reg = <0x00 0x9020000 0x00 0x18>;
        compatible = "qemu,fw-cfg-mmio";
    };
};
EOF
for v in virt moved1 none disabled; do
    dtc -I dts -O dtb -o "$OUT/probe-tmp/$v.dtb" "$OUT/probe-tmp/$v.dts" 2> "$OUT/probe-tmp/dtc-$v.log" || { say "FAIL dtc-$v see $OUT/probe-tmp/dtc-$v.log"; fail=1; }
done
got=$($H "$OUT/probe-tmp/virt.dtb"); [ "$got" = "addr=0x9020000 size=0x18" ] && say "PASS virt-2cell got=$got" || { say "FAIL virt-2cell want=addr=0x9020000 size=0x18 got=$got"; fail=1; }
got=$($H "$OUT/probe-tmp/moved1.dtb"); [ "$got" = "addr=0x12340000 size=0x18" ] && say "PASS moved-1cell got=$got" || { say "FAIL moved-1cell want=addr=0x12340000 size=0x18 got=$got"; fail=1; }
got=$($H "$OUT/probe-tmp/none.dtb"); [ "$got" = "NONE" ] && say "PASS no-node got=$got" || { say "FAIL no-node want=NONE got=$got"; fail=1; }
got=$($H "$OUT/probe-tmp/disabled.dtb"); [ "$got" = "NONE" ] && say "PASS disabled-node got=$got" || { say "FAIL disabled-node want=NONE got=$got"; fail=1; }
head -c 100 "$OUT/probe-tmp/virt.dtb" > "$OUT/probe-tmp/trunc.dtb"
got=$($H "$OUT/probe-tmp/trunc.dtb"); [ "$got" = "NONE" ] && say "PASS truncated got=$got" || { say "FAIL truncated want=NONE got=$got"; fail=1; }
printf 'not a dtb at all........' > "$OUT/probe-tmp/garbage.dtb"
got=$($H "$OUT/probe-tmp/garbage.dtb"); [ "$got" = "NONE" ] && say "PASS garbage got=$got" || { say "FAIL garbage want=NONE got=$got"; fail=1; }
if [ -f "$REPO/out/X7/virt-r3.dtb" ]; then
    got=$($H "$REPO/out/X7/virt-r3.dtb"); [ "$got" = "addr=0x9020000 size=0x18" ] && say "PASS real-virt-dtb got=$got" || { say "FAIL real-virt-dtb want=addr=0x9020000 size=0x18 got=$got"; fail=1; }
else
    say "SKIP real-virt-dtb absent (out/X7/virt-r3.dtb)"
fi
if [ "$fail" = 0 ]; then say "X10-PROBE PASS"; else say "X10-PROBE FAIL"; fi
exit "$fail"
