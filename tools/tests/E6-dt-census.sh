#!/bin/sh
# E6-dt-census.sh -- census of every IODeviceTree node and property that XNU
# 19.6.0 and the in-tree Apple kexts look up, with a file:line source for each.
#
#   sh tools/tests/E6-dt-census.sh            check citations + committed files
#   sh tools/tests/E6-dt-census.sh --emit     regenerate expected + query files
#
# Source order: Apple open source first (`Apple: xnu-6153.141.1/<file>:<line>`,
# `Apple: IOACPIFamily-main/<file>:<line>`), then PureDarwin's BSD-3-Clause
# boot loader for the boot.efi DT facts no Apple source publishes here
# (`PD-main xnu-loader/src/devtree.c:<line>`).  Every citation is verified by
# reading that exact line back, so the census cannot drift.
#
# Output rows: `E6DT NODE <path> | <source>` or
#              `E6DT PROP <path> <name> <type> <value> | <source>`.
# type/value: `data <byte-length>`, `string "<text>"`, `number <decimal>`.
# A value of `-` means the type is fixed but the value is firmware-dependent.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
RT=$(sh tools/find-rt.sh "$ROOT")
XNU=$RT/research/xnu-10.15.6
PD=$RT/research/puredarwin/xnu-loader/src
EXPECTED=tools/tests/E6-dt-census.expected.txt
QUERIES=tools/tests/E6-dt-census.queries
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode/E6
mkdir -p "$TMP"

# path|property|type|value|source|token
# A NODE row has property `-`; a PROP row has the property name.
ROWS='/|-|node|-|Apple: xnu-6153.141.1/iokit/Kernel/IODeviceTreeSupport.cpp:194|gIODTCompatibleKey
/chosen|-|node|-|Apple: xnu-6153.141.1/iokit/Kernel/IOService.cpp:6286|gIODTPlane
/chosen|random-seed|data|64|Apple: xnu-6153.141.1/pexpert/gen/pe_gen.c:148|random-seed
/chosen|boot-args|data|-|PD-main xnu-loader/src/devtree.c:835|boot-args
/chosen|boot-uuid|data|optional|Apple: xnu-6153.141.1/iokit/bsddev/IOKitBSDInit.cpp:451|boot-uuid
/chosen/memory-map|-|node|-|Apple: xnu-6153.141.1/iokit/bsddev/IOKitBSDInit.cpp:480|memory-map
/chosen/memory-map|Driver-|data|boot-time|Apple: xnu-6153.141.1/libsa/bootstrap.cpp:573|Driver-
/chosen/memory-map|RAMDisk|data|16|Apple: xnu-6153.141.1/iokit/bsddev/IOKitBSDInit.cpp:481|RAMDisk
/efi|-|node|-|PD-main xnu-loader/src/devtree.c:1273|firmware-abi
/efi|firmware-vendor|data|-|PD-main xnu-loader/src/devtree.c:1266|firmware-vendor
/efi|firmware-revision|data|4|PD-main xnu-loader/src/devtree.c:1270|firmware-revision
/efi|firmware-abi|data|-|PD-main xnu-loader/src/devtree.c:1273|firmware-abi
/efi/platform|-|node|-|Apple: xnu-6153.141.1/osfmk/i386/tsc.c:105|/efi/platform
/efi/platform|FSBFrequency|data|8|Apple: xnu-6153.141.1/osfmk/i386/tsc.c:234|FSBFrequency
/efi/platform|InitialTSC|data|8|Apple: xnu-6153.141.1/osfmk/i386/tsc.c:113|InitialTSC
/efi/platform|ARTFrequency|data|optional|Apple: xnu-6153.141.1/osfmk/i386/tsc.c:184|ARTFrequency
/efi/platform|TSCFrequency|data|optional|PD-main xnu-loader/src/devtree.c:1155|TSCFrequency
/efi/platform|apple-coprocessor-version|data|optional|Apple: xnu-6153.141.1/iokit/Kernel/IOPlatformExpert.cpp:1299|apple-coprocessor-version
/efi/platform|system-id|data|optional|Apple: xnu-6153.141.1/iokit/Kernel/IOPlatformExpert.cpp:1375|system-id
/efi/runtime-services|-|node|-|PD-main xnu-loader/src/devtree.c:1226|runtime-services
/efi/runtime-services|table|data|8|PD-main xnu-loader/src/devtree.c:1239|table
/efi/kernel-compatibility|-|node|-|PD-main xnu-loader/src/devtree.c:1243|kernel-compatibility
/efi/kernel-compatibility|x86_64|data|4|PD-main xnu-loader/src/devtree.c:1245|x86_64
/efi/configuration-table|-|node|-|PD-main xnu-loader/src/devtree.c:1182|configuration-table
/efi/configuration-table|guid|data|boot-time|PD-main xnu-loader/src/devtree.c:1212|guid
/options|-|node|-|Apple: xnu-6153.141.1/iokit/Kernel/IOPlatformExpert.cpp:1062|/options
/ACPI|-|node|-|Apple: IOACPIFamily-main/ACPIPlatformExpert.cpp:288|/ACPI
/ACPI|RSDP|data|8|Apple: IOACPIFamily-main/ACPIPlatformExpert.cpp:294|RSDP'

# Resolve a citation to a line of text and verify its token.
line_of() {
    src=$1
    num=${src##*:}
    rest=${src%:*}
    case "$rest" in
        'Apple: xnu-6153.141.1/'*) f=$XNU/${rest#'Apple: xnu-6153.141.1/'} ;;
        'Apple: IOACPIFamily-main/'*) f=$ROOT/Kernel/Extensions/IOACPIFamily/${rest#'Apple: IOACPIFamily-main/'} ;;
        'PD-main xnu-loader/src/'*) f=$PD/${rest#'PD-main xnu-loader/src/'} ;;
        *) echo "E6-dt-census FAIL: unknown source $src" >&2; exit 1 ;;
    esac
    [ -f "$f" ] || { echo "E6-dt-census FAIL: no file $f" >&2; exit 1; }
    sed -n "${num}p" "$f"
}

: > "$TMP/expected.new"
: > "$TMP/queries.new"
while IFS='|' read -r path prop type value source token; do
    [ -n "$path" ] || continue
    text=$(line_of "$source")
    case "$text" in
        *"$token"*) ;;
        *) echo "E6-dt-census FAIL: $source does not contain '$token': $text" >&2; exit 1 ;;
    esac
    if [ "$prop" = - ]; then
        echo "E6DT NODE $path | $source" >> "$TMP/expected.new"
        echo "NODE $path" >> "$TMP/queries.new"
    else
        echo "E6DT PROP $path $prop $type $value | $source" >> "$TMP/expected.new"
        echo "PROP $path $prop" >> "$TMP/queries.new"
    fi
done <<EOF
$ROWS
EOF

if [ "${1:-}" = --emit ]; then
    cp "$TMP/expected.new" "$EXPECTED"
    cp "$TMP/queries.new" "$QUERIES"
    echo "E6-dt-census: emitted $(wc -l < "$TMP/expected.new") rows to $EXPECTED"
    exit 0
fi
diff -u "$EXPECTED" "$TMP/expected.new" > "$TMP/census.diff" || {
    echo "E6-dt-census FAIL: expected file differs from cited census"
    sed -n '1,40p' "$TMP/census.diff"; exit 1; }
diff -u "$QUERIES" "$TMP/queries.new" > "$TMP/queries.diff" || {
    echo "E6-dt-census FAIL: query file differs from cited census"
    sed -n '1,40p' "$TMP/queries.diff"; exit 1; }
echo "E6-dt-census PASS: $(wc -l < "$TMP/expected.new") cited node/property rows"
