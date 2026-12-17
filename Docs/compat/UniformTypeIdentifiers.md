# UniformTypeIdentifiers.framework

- Eden-original implementation of `UTType` (MPL-2.0) in `Frameworks/UniformTypeIdentifiers/`.
- Declarations come from a compiled-in table generated from a macOS host UTI dump (`tools/tests/F174-uttype-consts.host.tsv` via `F174-uttype-gen.py`), not from the LaunchServices daemon; the daemon is not needed at lookup time.
- Covered: `typeWithIdentifier:`, `typeWithFilenameExtension:[conformingToType:]`, `typeWithMIMEType:[conformingToType:]`, `typeWithTag:tagClass:conformingToType:`, `typesWithTag:tagClass:conformingToType:`, `conformsToType:`, `isSupertypeOfType:`, `isSubtypeOfType:`, `supertypes`, `tags`, `identifier`, `preferredFilenameExtension`, `preferredMIMEType`, `dynamic`, `declared`, `publicType`, `NSCopying`, `NSSecureCoding`, and all 140 `UTType*` constants from the host SDK plus `UTTagClassFilenameExtension`/`UTTagClassMIMEType`.
- Dynamic identifiers use Apple's encoding: `dyn.a` + base32 of `<class>=<tag>` or `?0=<parent>:<class>=<tag>`.
- Not yet: `localizedDescription`, `version`, `referenceURL` return nil; `exportedTypeWithIdentifier:`/`importedTypeWithIdentifier:` do not register new declarations in the table.
- Probe: `tools/tests/F174-uttype-probe.m` (host golden `F174-uttype-probe.host.txt`, two host runs identical), guest gate `tools/tests/F174-gate.sh` diffs guest output against the golden.
