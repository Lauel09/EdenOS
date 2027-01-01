#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
"""Host check of the kext dependency and version rules of a built kernel.

Usage: check-kext-deps.py <xnu work tree> <System/Library/Extensions> <arch> <kernel>

The extension folder is read as the UEFI loader reads it, with System.kext in
it. Version strings and compatibility are decided by the kernel's own code,
compiled from the work tree; the rest follows OSKext::setInfoDictionaryAndPath
and OSKext::resolveDependencies.
"""
import ctypes
import pathlib
import plistlib
import re
import subprocess
import sys
import tempfile

MAX_BOOTER_KEXTS = 64  # tools/bootloader/uefi_stub.c


def kernel_rules(work, tmp):
    """Compiles OSKextParseVersionString and isCompatibleWithVersion."""
    source = (work / 'libkern/c++/OSKext.cpp').read_text()
    body = re.search(r'^OSKext::isCompatibleWithVersion\(.*?\n(\{.*?\n\})',
                     source, re.S | re.M).group(1)
    for sub in ('libkern', 'System/libkern'):
        (tmp / sub).mkdir(parents=True)
        (tmp / sub / 'OSKextLibPrivate.h').write_text(
            (work / 'libkern/libkern/OSKextLibPrivate.h').read_text())
    (tmp / 'compat.c').write_text(
        '#include <stdbool.h>\n#include <stdint.h>\n'
        'bool eden_compatible(int64_t version, int64_t compatibleVersion,'
        ' int64_t aVersion)\n' + body + '\n')
    lib = tmp / 'rules.dylib'
    subprocess.run(['clang', '-shared', '-w', '-I', str(tmp),
                    '-include', 'stdio.h', '-Dscnprintf=snprintf',
                    '-include', 'CoreFoundation/CoreFoundation.h',
                    str(work / 'libkern/OSKextVersion.c'), str(tmp / 'compat.c'),
                    '-framework', 'CoreFoundation', '-o', str(lib)], check=True)
    rules = ctypes.CDLL(str(lib))
    rules.OSKextParseVersionString.restype = ctypes.c_int64
    rules.OSKextParseVersionString.argtypes = [ctypes.c_char_p]
    rules.eden_compatible.restype = ctypes.c_bool
    rules.eden_compatible.argtypes = [ctypes.c_int64] * 3
    return rules


def staged(extensions):
    """The bundles scan_kext_dir() stages: each kext and its plug-ins."""
    bundles = []
    for top in sorted(extensions.glob('*.kext')):
        bundles.append(top)
        for plugins in ('Contents/PlugIns', 'PlugIns'):
            bundles.extend(sorted((top / plugins).glob('*.kext')))
    for bundle in bundles:
        contents = bundle / 'Contents'
        info = contents / 'Info.plist'
        if not info.is_file():
            info = bundle / 'Info.plist'
        if not info.is_file():
            continue
        plist = plistlib.loads(info.read_bytes())
        name = plist.get('CFBundleExecutable')
        # The loader skips a bundle whose declared executable is missing.
        if name and not ((contents / 'MacOS' / name).is_file() or
                         (bundle / name).is_file()):
            continue
        yield bundle, plist


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    work, extensions = map(pathlib.Path, sys.argv[1:3])
    arch = sys.argv[3]
    release = re.search(rb'Darwin Kernel Version (\d+\.\d+\.\d+)',
                        pathlib.Path(sys.argv[4]).read_bytes()).group(1).decode()
    errors = []

    with tempfile.TemporaryDirectory() as tmp:
        rules = kernel_rules(work, pathlib.Path(tmp))

        def prop(plist, key):
            return plist.get(f'{key}_{arch}', plist.get(key))

        def parse(text):
            return rules.OSKextParseVersionString(str(text).encode())

        kexts = {}
        count = 0
        for bundle, plist in staged(extensions):
            count += 1
            ident = plist.get('CFBundleIdentifier')
            if not ident:
                errors.append(f'{bundle.name}: no CFBundleIdentifier')
                continue
            if ident in kexts:
                errors.append(f'{ident}: two bundles have this identifier')
            version = parse(prop(plist, 'CFBundleVersion'))
            text = prop(plist, 'OSBundleCompatibleVersion')
            compatible = parse(text) if text is not None else -1
            if version < 0:
                errors.append(f'{ident}: bad CFBundleVersion')
            if text is not None and not 0 <= compatible <= version:
                errors.append(f'{ident}: bad OSBundleCompatibleVersion {text}')
            component = prop(plist, 'OSKernelResource') is True
            kexts[ident] = (plist, version, compatible, component)
        if count > MAX_BOOTER_KEXTS:
            errors.append(f'{count} bundles, the loader stages '
                          f'{MAX_BOOTER_KEXTS}')

        def resolve(ident, stack):
            plist, _, _, component = kexts[ident]
            if component:
                return
            if ident in stack:
                errors.append(f'{ident}: dependency loop')
                return
            libraries = prop(plist, 'OSBundleLibraries')
            if not libraries:
                errors.append(f'{ident}: no OSBundleLibraries')
                return
            for library, wanted in libraries.items():
                if library == 'com.apple.kernel' or \
                        library.startswith('com.apple.kernel.'):
                    errors.append(f'{ident}: depends on {library}')
                if library not in kexts:
                    errors.append(f'{ident}: {library} not found')
                    continue
                _, version, compatible, _ = kexts[library]
                asked = parse(wanted)
                if asked < 0 or not rules.eden_compatible(version, compatible,
                                                          asked):
                    errors.append(f'{ident}: {library} {wanted} is not '
                                  'compatible')
                resolve(library, stack + [ident])

        used = set()
        for ident, (plist, _, _, component) in kexts.items():
            if component:
                continue
            # Codeless bundles without libraries are never loaded.
            if plist.get('CFBundleExecutable') or \
                    prop(plist, 'OSBundleLibraries'):
                resolve(ident, [])
                used.update(prop(plist, 'OSBundleLibraries') or {})
        # The symbol sets have to be the ones of this kernel.
        for library in sorted(used):
            if library.startswith('com.apple.kpi.') and library in kexts and \
                    kexts[library][1] != parse(release):
                errors.append(f'{library}: not version {release}')

        for error in sorted(set(errors)):
            print(f'FAIL {error}')
        print(f'CHECK kext_bundles: {count}')
        print(f'CHECK kext_dependency_errors: {len(set(errors))}')
    return 1 if errors or not kexts else 0


if __name__ == '__main__':
    sys.exit(main())
