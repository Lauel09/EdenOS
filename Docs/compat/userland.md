# Userland CLI compatibility notes (macOS)

- Probe: tools/tests/B126-probe.sh <group> [gen|check], groups pboard, defaults,
  archive, file, vmstat; host golden tools/tests/B126-<group>-golden.txt.
- pbcopy/pbpaste: speak /usr/libexec/pboard (com.apple.pasteboard.1); -pboard
  accepts arbitrary pasteboard names; unknown options are ignored like Apple's.
- defaults: CFPreferences-backed; host help text, rc 255 for no/unknown command,
  rc 0 for help; "Domain X does not exist" when a domain has no keys.
- Diagnostics normalization: Apple prefixes messages with a timestamp and
  defaults[pid:tid]; the probe drops that line, so only the message is pinned.
- vm_stat: line layout is label + right-aligned value to column 48 (probed as
  %-30s%17llu.); page size comes from host_page_size.
- ditto: -c packs the source's contents (zip with -k, pax otherwise); -x
  extracts with libarchive; plain copy merges a directory into an existing
  destination directory like Apple ditto.
- Known gaps: defaults read with no domain (Apple dumps every domain) is not
  implemented; ditto -c without -k writes zip, Apple writes cpio.
