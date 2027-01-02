#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
"""Host link of all x86_64 kexts with the kernel's KXLD.

Usage: run.py <xnu work tree> <System/Library/Extensions> <kernel>

Builds libkern/kxld from the work tree with KERNEL=1 for x86_64, with address
sanitizer and a heap that checks every free, and links the kexts of the folder
in dependency order as OSKext::loadExecutable passes them. Needs Rosetta on an
arm64 Mac.
"""
import importlib.util
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent

# What the KXLD sources take from kernel headers.
SHIMS = {
    'kern/kalloc.h': '''#pragma once
#include <stddef.h>
typedef struct kalloc_heap *kalloc_heap_t;
extern kalloc_heap_t KHEAP_DEFAULT, KHEAP_DATA_PRIVATE;
void *test_alloc(kalloc_heap_t, size_t);
void test_free(kalloc_heap_t, void *, size_t);
#define Z_WAITOK 0
#define Z_ZERO 0
#define VM_KERN_MEMORY_OSKEXT 0
#define kheap_alloc_tag(heap, size, flags, tag) test_alloc(heap, size)
#define kheap_free(heap, ptr, size) test_free(heap, ptr, size)
''',
    'kern/assert.h': '#include <assert.h>\n',
    'libkern/libkern.h': '''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
''',
    'vm/vm_kern.h': '',
    'libkern/kernel_mach_header.h': '#include <mach/kmod.h>\n',
    'libkern/OSKextLibPrivate.h': '''#include <mach/kmod.h>
void kext_weak_symbol_referenced(void);
''',
    'mach/vm_param.h': '''#pragma once
#include <stdint.h>
#define PAGE_SIZE 4096UL
#define PAGE_MASK (PAGE_SIZE - 1)
#define round_page(x) (((uintptr_t)(x) + PAGE_MASK) & ~PAGE_MASK)
#define trunc_page(x) ((uintptr_t)(x) & ~PAGE_MASK)
''',
}


def bundle_loader():
    spec = importlib.util.spec_from_file_location(
        'deps', HERE.parent / 'check-kext-deps.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.staged


def link_list(extensions):
    """Every kext with an executable, dependencies first."""
    kexts = {}
    for bundle, plist in bundle_loader()(extensions):
        name = plist.get('CFBundleExecutable')
        path = None
        if name:
            path = bundle / 'Contents/MacOS' / name
            if not path.is_file():
                path = bundle / name
        libraries = list(plist.get('OSBundleLibraries_x86_64',
                                   plist.get('OSBundleLibraries', {})))
        interface = 'System.kext' in str(bundle)
        kexts[plist['CFBundleIdentifier']] = (path, libraries, interface)

    def indirect(ident, found):
        # OSKext::addBleedthroughDependencies
        for library in kexts.get(ident, (None, [], False))[1]:
            if library not in found:
                found.append(library)
            indirect(library, found)

    lines, seen = [], set()

    def visit(ident):
        if ident in seen or ident not in kexts:
            return
        seen.add(ident)
        path, libraries, interface = kexts[ident]
        for library in libraries:
            visit(library)
        if not path:
            return
        if interface:
            lines.append(f'interface\t{ident}\t{path}')
            return
        every = list(libraries)
        for library in libraries:
            indirect(library, every)
        fields = ['link', ident, str(path)]
        for library in every:
            # A codeless bundle gives the linker nothing to read.
            if library == 'com.apple.kernel' or kexts[library][0]:
                kind = 'd' if library in libraries else 'i'
                fields.append(f'{library}:{kind}')
        lines.append('\t'.join(fields))

    for ident in sorted(kexts):
        visit(ident)
    return ''.join(line + '\n' for line in lines)


def sanitizer(tmp):
    """The sanitizer flag, or nothing where Rosetta cannot start such programs."""
    (tmp / 'probe.c').write_text('int main(void) { return 0; }\n')
    subprocess.run(['clang', '-arch', 'x86_64', '-fsanitize=address',
                    str(tmp / 'probe.c'), '-o', str(tmp / 'probe')], check=True)
    if subprocess.run([str(tmp / 'probe')], stderr=subprocess.DEVNULL).returncode == 0:
        return ['-fsanitize=address']
    print('kxld-test: this host cannot run x86_64 address sanitizer programs; '
          'linking without it', file=sys.stderr)
    return []


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    work, extensions, kernel = map(pathlib.Path, sys.argv[1:])
    kxld = work / 'libkern/kxld'
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        include = tmp / 'include'
        for name, text in SHIMS.items():
            (include / name).parent.mkdir(parents=True, exist_ok=True)
            (include / name).write_text(text)
        for name in ('kxld.h', 'kxld_types.h'):
            shutil.copy(work / 'libkern/libkern' / name, include / 'libkern')
        binary = tmp / 'link-test'
        subprocess.run(
            ['clang', '-arch', 'x86_64', '-g', '-O1', '-w',
             *sanitizer(tmp), '-DKERNEL=1',
             '-D__ASSERT_MACROS_DEFINE_VERSIONS_WITHOUT_UNDERSCORES=1', '-I', str(include),
             '-I', str(kxld), str(HERE / 'link-test.c'),
             *map(str, sorted(kxld.glob('kxld*.c'))), '-o', str(binary)],
            check=True)
        (tmp / 'list').write_text(link_list(extensions))
        return subprocess.run([str(binary), str(kernel), str(tmp / 'list')],
                              env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'}).returncode


if __name__ == '__main__':
    sys.exit(main())
