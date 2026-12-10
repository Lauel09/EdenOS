#!/bin/sh
# D2: host ground truth for the rendition-list gate.  assetutil -I (Apple,
# host) reduced to the six facts the guest reader reports: name, idiom, scale,
# appearance, pixel size and pixel-format encoding.  Writes the committed
# D2-car.host.txt.  No Apple bytes are stored; only this script is committed.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-$ROOT/tools/tests/D2-car.host.txt}
python3 - "$OUT" <<'PY'
import json, subprocess, sys
paths = [
 ('c0','/System/Library/ExtensionKit/Extensions/GameControllerMacSettings.appex/Contents/Resources/Assets.car'),
 ('c1','/System/Library/CoreServices/Automator Application Stub.app/Contents/Resources/Assets.car'),
 ('c2','/System/Library/CoreServices/Accessibility Reader.app/Contents/Resources/Assets.car'),
]
lines=[]
for label,path in paths:
    data=json.loads(subprocess.check_output(['assetutil','-I',path],stderr=subprocess.DEVNULL))
    for x in data:
        if 'PixelWidth' not in x or 'Name' not in x: continue
        enc=x.get('Encoding')
        if enc not in ('ARGB','Gray','GA16'): continue
        idiom=x.get('Idiom',0)
        if not isinstance(idiom,int): idiom=0
        lines.append('D2R %s %s %d %d %s %dx%d %s' % (
            label, x['Name'], idiom, x.get('Scale',1),
            x.get('Appearance') or 'System',
            x['PixelWidth'], x['PixelHeight'], enc))
lines.sort()
open(sys.argv[1],'w').write('\n'.join(lines)+'\n')
print('D2-car-host: %d facts -> %s' % (len(lines), sys.argv[1]))
PY
