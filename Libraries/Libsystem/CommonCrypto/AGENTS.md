# CommonCrypto

These rules add to the root `AGENTS.md`.

- CommonCrypto here is a **clean-room ravynOS implementation**. Apple's
  `corecrypto` cannot be redistributed: never read, copy, compile or link it.
- Do not build Apple's vendored `lib/*.c` in this directory: they need
  corecrypto.
- Write each `CC*` function from, in order: the SDK headers and
  `CommonCrypto.tbd`, Apple documentation, host probes, and public standards
  (FIPS, NIST SP, RFC). Cite the standard and section in the commit.
- In-tree BearSSL (MIT) may back primitives such as AES. Keep its license.
- Follow the existing file pattern: one lane-prefixed source per group of
  functions (`C10CommonCrypto.c`, `D3BLOWFISH.c`, ...).
- Every new function is fuzzed against the host's CommonCrypto with chunked
  input (multiple `Update` calls of random sizes, empty updates, block-boundary
  and long-tail lengths) in addition to standard vectors. Known-answer vectors
  alone missed the `CC_MD5`/`CC_SHA1` partial-block bugs.
- Status codes, output lengths and context sizes must match the host exactly,
  including the error returned for each invalid argument.
