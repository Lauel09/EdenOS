# `cache_hash_byte_string` (sprint 10)

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: SDK `usr/include/cache.h` (public dictionary API; no declaration of this
helper); host `dyld_info -exports` of `/usr/lib/system/libcache.dylib` and
`/usr/lib/system/libsystem_darwin.dylib`; Apple open-source
`Libraries/Libsystem/libsystem_darwin/stdlib.c` (Apple Public Source License 2.0,
with the comment that MurmurHash2 was placed in the public domain by Austin
Appleby) — the algorithm facts below are **reused from that published source**,
not reverse engineered, and are re-stated here as observable behaviour; host
`dlsym` probes `re/probes/D0-cache1.c` and `D0-cache2.c`. Contains no Apple code,
assembly or decompiler text.

## 1. Interface facts

- The symbol is exported by `/usr/lib/system/libcache.dylib` (`dyld_info -exports`).
- It takes **two** arguments: a pointer to the byte buffer and a byte count
  (`size_t`). A third register was varied (0…4) in the host probe and did not
  change the result, so there is no caller-visible seed argument (**P**).
- The result is **64 bits wide**, not 32: for the three-byte string `abc` the
  host returns `0x9cc9c33498a95efb`; the 32-bit value in the sprint-9 request
  (`0x98a95efb`) is its low word (**P**).
- An empty buffer (or a NULL pointer with length 0) returns 0 (**P**).
- The buffer need not be NUL-terminated; embedded zero bytes and all byte
  values 0x00–0xff were hashed successfully (**P**).
- In the host binary this entry point is a thunk to the `os_simple_hash`
  routine exported by `libsystem_darwin`, which is the unseeded form of
  `os_simple_hash_with_seed(buff, len, seed)` with `seed == 0`
  (**E, Apple OSS, P**).

## 2. Hash computation (facts from Apple OSS, verified on the host)

All arithmetic is on unsigned 64-bit words, modulo 2^64. The multiplier is
`m = 0xc6a4a7935bd1e995` and the shift is `r = 47` (**Apple OSS**).

1. The initial state is `seed XOR (len × m)`, with `seed = 0` for
   `cache_hash_byte_string` (**Apple OSS, P**).
2. The buffer is consumed as consecutive 8-byte little-endian words. For each
   word: multiply the word by `m`; XOR it with itself shifted right 47 bits;
   multiply by `m` again; XOR that into the state; multiply the state by `m`
   (**Apple OSS**).
3. If the length is not a multiple of 8, the remaining 1–7 bytes are combined
   into one little-endian word, XORed into the state, and the state is
   multiplied once more by `m` (**Apple OSS**).
4. Finalization consists of two rounds of "XOR the state with itself shifted
   right 47 bits, then multiply by `m`" (**Apple OSS**).

A host differential probe compared the dylib result with this computation for
12,000 inputs (lengths 0–259, pseudorandom bytes, a fixed seed), plus 12,000
checks of `os_simple_hash_with_seed` with pseudorandom 64-bit seeds: **zero
mismatches in either series** (**P**). Short-input and boundary values also
agreed, including 8-byte and 9-byte inputs where the word loop and the tail
path both execute.

## 3. Observed host values

Values below are full 64-bit host results on macOS 26.0 (25A354), arm64 (**P**).
Each is a separate checked observation, not a total.

| Input (bytes) | Length | Result |
|---|---:|---|
| `""` | 0 | `0x0000000000000000` |
| `"a"` | 1 | `0x71717d2d36b6b11` |
| `"b"` | 1 | `0xea8bfc7d922a2a37` |
| `"c"` | 1 | `0xd8788d18ba82e0b5` |
| `"\x00"` | 1 | `0x5825f5f3bd962979` |
| `"\xff"` | 1 | `0x35a929b9e9362122` |
| `"ab"` | 2 | `0x62be85b2fe53d1f8` |
| `"ac"` | 2 | `0x68694dfec1447fb2` |
| `"ba"` | 2 | `0xc1152bfe8b057adf` |
| `"bb"` | 2 | `0x459ecf5eeab9cc87` |
| `"abc"` | 3 | `0x9cc9c33498a95efb` |
| `"abcd"` | 4 | `0xec1044c45cc5097a` |
| `"abcde"` | 5 | `0x1182974836d6dbb7` |
| `"abcdefgh"` | 8 | `0xafdb0257ff41aa98` |
| `"abcdefghi"` | 9 | `0xc9b9d84356146ac2` |
| `"hello"` | 5 | `0x1e68d17c457bf117` |
| `"Hello"` | 5 | `0x6051a5adb1ca71b3` |
| `"aa"` | 2 | `0x76dc384b5a6870d2` |
| `"aaa"` | 3 | `0xf9028ac09db831e1` |
| `"aaaaaaaa"` | 8 | `0x67acbd89aa304e11` |

The low word of `"abc"` above is the value quoted in the sprint-9 RE request.
The full 256-entry single-byte table and the `a`-repeated length series are in
the raw probe output under `/Users/ariya/Documents/ravyn-os-test/re/`.

## 4. Seeded variant (for implementers, not part of `cache_hash_byte_string`)

`os_simple_hash_with_seed(buff, len, seed)` uses the same computation but starts
from `seed XOR (len × m)` with the caller's 64-bit seed. The host differential
probe checked 12,000 random (buffer, seed) pairs against the published
computation with zero mismatches (**P**). `os_simple_hash_string` and
`os_simple_hash_string_with_seed` first take `strlen(string)` and then call the
same routine (**Apple OSS**).

## 5. Facts not settled

None for the requested item: algorithm, width, seed, empty-input and error-free
behaviour were all established from Apple OSS and confirmed per check on the
host. No REA analysis was needed for this item.
