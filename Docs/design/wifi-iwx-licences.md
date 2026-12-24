# EdenIntelIwx licence and provenance audit

Audit date: 2026-12-25. Scope: every source file imported or added for the
Intel AX201 Wi-Fi driver and the shipped Intel firmware.

## Result

All compiled code is permissive or file-level MPL-2.0. No GPL-only,
AGPL or `itlwm` code is compiled. Three OpenBSD `if_iwx` files carry a
dual BSD-3-Clause/GPLv2 header; this port selects the **BSD-3-Clause**
option. No Linux `mac80211`, `itlwm`, or `iwlax` source was imported.
Original copyright and licence headers are retained in every imported file.

## OpenBSD `if_iwx` (BSD-3-Clause side selected)

Source: OpenBSD CVS, as mirrored for the PureDarwin reference import.

| File | Header revision / copyright | Licence used |
|---|---|---|
| `driver/if_iwx.c` | `if_iwx.c,v 1.230 2026/09/19`; genua, Fixup, Stefan Sperling, Intel | ISC + dual BSD-3-Clause/GPLv2; BSD-3-Clause selected |
| `driver/if_iwxreg.h` | `if_iwxreg.h,v 1.75 2026/05/28`; Intel | dual BSD-3-Clause/GPLv2; BSD-3-Clause selected |
| `driver/if_iwxvar.h` | `if_iwxvar.h,v 1.50 2026/03/20`; genua, Fixup, Intel | ISC + dual BSD-3-Clause/GPLv2; BSD-3-Clause selected |

## OpenBSD net80211 (ISC / BSD-2/3-Clause)

Each file below was checked at its first comment/header; all are
permissive OpenBSD ISC or BSD-2/3-Clause (some preserve NetBSD/FreeBSD
copyrights in the same header). No GPL text appears in these files.

```
net80211/ieee80211.c            1.92  2026/03/19    net80211/ieee80211.h            1.67  2026/05/28
net80211/ieee80211_var.h        1.115 2026/05/28    net80211/ieee80211_proto.c      1.113 2026/05/28
net80211/ieee80211_proto.h      1.51  2026/03/19    net80211/ieee80211_node.c       1.217 2026/09/19
net80211/ieee80211_node.h       1.103 2026/09/19    net80211/ieee80211_input.c      1.263 2026/05/28
net80211/ieee80211_output.c     1.148 2026/05/28    net80211/ieee80211_crypto.c     1.81  2025/12/03
net80211/ieee80211_crypto.h     1.28  2025/03/22    net80211/ieee80211_crypto_bip.c 1.10  2018/11/09
net80211/ieee80211_crypto_ccmp.c 1.22 2020/05/15    net80211/ieee80211_crypto_tkip.c 1.34 2026/07/15
net80211/ieee80211_crypto_wep.c 1.17  2018/11/09    net80211/ieee80211_pae_input.c  1.39  2026/05/24
net80211/ieee80211_pae_output.c 1.33  2022/01/05    net80211/ieee80211_amrr.c       1.12  2019/02/24
net80211/ieee80211_amrr.h       1.4   2007/06/16    net80211/ieee80211_ra.c         1.5   2022/03/19
net80211/ieee80211_ra.h         1.2   2021/10/11    net80211/ieee80211_ra_vht.c     1.3   2022/03/23
net80211/ieee80211_ra_vht.h     1.1   2022/03/19    net80211/ieee80211_rssadapt.c   1.11  2014/12/23
net80211/ieee80211_rssadapt.h   1.5   2010/07/17    net80211/ieee80211_regdomain.c  1.10  2015/11/24
net80211/ieee80211_regdomain.h  1.9   2016/01/12    net80211/ieee80211_radiotap.h   1.17  2022/03/14
net80211/ieee80211_priv.h       1.5   2009/01/26    net80211/ieee80211_ioctl.h      1.46  2026/05/28
```

## OpenBSD crypto (ISC / MIT-style permissive)

```
crypto/arc4.c       1.4  2026/10/09    crypto/arc4.h       1.4  2026/10/09
crypto/cmac.c       1.3  2017/05/02    crypto/cmac.h       1.3  2017/05/02
crypto/hmac.c       1.4  2016/09/19    crypto/hmac.h       1.3  2012/12/05
crypto/key_wrap.c   1.5  2017/05/02    crypto/key_wrap.h   1.3  2017/05/02
crypto/michael.c    1.2  2008/07/21    crypto/michael.h    1.2  2012/12/05
```

## PureDarwin and OpenBSD compatibility helpers

| File(s) | Header licence | Origin |
|---|---|---|
| `compat/pd80211_compat.c`, `compat/pd80211_compat.h`, `crypto/aes.c`, `crypto/aes.h`, `crypto/md5.h`, `crypto/sha1.h`, `crypto/sha2.h` | `SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause` (Copyright 2026 The PureDarwin Project) | PureDarwin IO80211Family runtime/crypto adapters |
| `compat/pd_if_media.c`, `compat/pd_if_media.h` | OpenBSD `if_media` 1.40 / 1.47, NetBSD Foundation BSD-2/3-Clause | OpenBSD/NetBSD |
| `compat/pd_subr_tree.c`, `compat/pd_tree.h` | OpenBSD `subr_tree` 1.10 / `tree.h` 1.31; Niels Provos BSD-style | OpenBSD |

## Eden-original files (MPL-2.0)

Contributor: **Siddharth Upadhyay <siddharthu333@gmail.com>**, 2026.

`EdenIntelIwx.cpp`, `Makefile`, `Info.plist`, `compat/eden_iwx_compat.h`,
`compat/eden_iwx_glue.c`, `compat/EdenIntelIwxIokit.cpp`,
`Docs/design/wifi-iwx.md`, `Docs/design/wifi-iwx-licences.md`.

`compat/EdenIntelIwxIokit.cpp` adapts the approach of PureDarwin's
MIT-licensed `PDQwx.cpp` (Copyright 2026 The PureDarwin Project); no
GPL code was used.

## Changes made to imported files (licences unchanged)

* `driver/if_iwx.c`: include block points at the local compatibility and
  net80211 headers; `m_pkthdr.ph_cookie` became `m_cookie(m)` (XNU mbuf
  KPI); `iwx_endscan()` calls `eden_iwx_note_scan_done(sc)` so
  `IO80211_IOC_SCAN_REQ` can wait for a complete scan.
* `driver/if_iwxvar.h`: device-config descriptors made `static const`
  because the header is included by both the driver and glue translation
  units.
* `net80211/*.c`: `<crypto/x.h>` includes made relative to the local
  `crypto/` directory so SDK headers do not shadow them.
* `crypto/*.c`: local `"x.h"` includes; no algorithm changes.
* `compat/pd*`: PureDarwin compatibility files, renamed `eden_iwx_*` for
  the two Eden bridge files; headers kept.

## Intel firmware (proprietary, unmodified)

`LICENCE.iwlwifi_firmware` was fetched from linux-firmware main,
`LICENSES/LICENCE.iwlwifi-firmware` (2046 bytes, SHA256
`16d5040c7cf851fc693b7542e20870935b99802533ea1bfd231c377a2305e5c5`).
It is Copyright (c) 2006-2021 Intel Corporation; redistribution in binary
form without modification is permitted with the copyright notice,
disclaimer, no reverse engineering, and a limited patent licence.

Firmware files in `SystemLibrary/Firmware/non-oss/intel-wifi/` are
byte-for-byte copies from linux-firmware `main` (WHENCE version
74.3cda2a2c.0), with `README` and the licence alongside:

| File | Size | SHA256 |
|---|---|---|
| `iwlwifi-Qu-b0-hr-b0-77.ucode` | 1,406,576 | `5e53c77a19f0cfabe039541bad814f90f47a6fec75ca6e3274610167c25897de` |
| `iwlwifi-Qu-c0-hr-b0-77.ucode` | 1,406,592 | `71bfd1f64299dcc32a6b3ff068a3b7c189f56a78d9d90add4b79cd463506700e` |
| `iwlwifi-QuZ-a0-hr-b0-77.ucode` | 1,406,720 | `8f1b9bb98739a402d8414b7855b2c42256550ede329d06947d0f431f538dde77` |

The files are stored separately from open-source code, marked non-OSS,
and staged into the sysroot/installer by `SystemLibrary/Makefile`.
