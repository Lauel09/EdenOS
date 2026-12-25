#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Shadow API units: SLSSetWindowShadowAndRimParameters takes points; server scales.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../../.." && pwd -P)
H="$ROOT/Frameworks/SkyLight/SkyLight.h"
grep -q 'stdDev, offsetX and offsetY are in points; the server scales them' "$H"
grep -q 'Callers must pass points, never pixels' "$H"
# Packed 24-bit RGB floats must be converted without +0.5: 0xffffff + 0.5
# rounds to 2^24 and drops every byte through the 8-bit masks in the shader.
F="$ROOT/CoreServices/SkyLightServer/shaders/blit_sdf.frag"
grep -q 'int outer_packed = int(pc.colors.x);' "$F"
grep -q 'int inner_packed = int(pc.colors.y);' "$F"
if grep -qE 'int (outer|inner)_packed = int\(pc\.colors\.[xy] \+ 0\.5\)' "$F"; then
    echo "FAIL shadow_units_test: packed colors rounded with +0.5" >&2
    exit 1
fi
echo "PASS shadow_units_test"
