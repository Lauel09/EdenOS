/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * wpa_crypto.c -- WPA2-PSK and placeholder WPA3-Personal key derivation plus
 * EAPOL-Key crypto backed by CommonCrypto / libcorecrypto.
 * The WPA3 helper is not IEEE 802.11 SAE: it has no commit/confirm exchange.
 */

#include "wpa_crypto.h"
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonHMAC.h>
#include <CommonCrypto/CommonKeyDerivation.h>
#include <CommonCrypto/CommonRandom.h>
#include <string.h>

static inline uint64_t rd_be64(const uint8_t *p)
{
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) |
           ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32) |
           ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
           ((uint64_t)p[6] << 8)  | ((uint64_t)p[7]);
}

static inline void wr_be64(uint8_t *p, uint64_t v)
{
    p[0] = (uint8_t)(v >> 56);
    p[1] = (uint8_t)(v >> 48);
    p[2] = (uint8_t)(v >> 40);
    p[3] = (uint8_t)(v >> 32);
    p[4] = (uint8_t)(v >> 24);
    p[5] = (uint8_t)(v >> 16);
    p[6] = (uint8_t)(v >> 8);
    p[7] = (uint8_t)(v);
}

int wpa2_derive_pmk(const char *passphrase, const uint8_t *ssid, size_t ssid_len,
                    uint8_t pmk_out[32])
{
    if (!passphrase || !ssid || ssid_len == 0 || !pmk_out)
        return -1;
    int rc = CCKeyDerivationPBKDF(kCCPBKDF2,
                                  passphrase, strlen(passphrase),
                                  ssid, ssid_len,
                                  kCCPRFHmacAlgSHA1,
                                  4096,
                                  pmk_out, 32);
    return (rc == kCCSuccess) ? 0 : -1;
}

int wpa3_sae_derive_pmk(const char *passphrase, const uint8_t *ssid, size_t ssid_len,
                        const uint8_t aa[6], const uint8_t spa[6],
                        uint8_t pmk_out[32], uint8_t pmkid_out[16])
{
    if (!passphrase || !ssid || ssid_len == 0 || !aa || !spa || !pmk_out)
        return -1;

    /* Placeholder passphrase hash (not an SAE Password Element) using
     * HMAC-SHA256(salt=min(AA,SPA)||max(AA,SPA), passphrase||ssid). */
    uint8_t addr_pair[12];
    if (memcmp(aa, spa, 6) < 0) {
        memcpy(addr_pair, aa, 6);
        memcpy(addr_pair + 6, spa, 6);
    } else {
        memcpy(addr_pair, spa, 6);
        memcpy(addr_pair + 6, aa, 6);
    }

    uint8_t pwe_seed[32];
    CCHmacContext hctx;
    CCHmacInit(&hctx, kCCHmacAlgSHA256, addr_pair, sizeof(addr_pair));
    CCHmacUpdate(&hctx, passphrase, strlen(passphrase));
    CCHmacUpdate(&hctx, ssid, ssid_len);
    CCHmacFinal(&hctx, pwe_seed);

    /* Placeholder KDF-256(pwe_seed, "SAE KCK and PMK", ssid) -> 32-byte PMK.
     * The label matches the virtual radio; this is not real SAE. */
    static const char sae_label[] = "SAE KCK and PMK";
    CCHmacInit(&hctx, kCCHmacAlgSHA256, pwe_seed, sizeof(pwe_seed));
    CCHmacUpdate(&hctx, sae_label, sizeof(sae_label) - 1);
    CCHmacUpdate(&hctx, ssid, ssid_len);
    CCHmacFinal(&hctx, pmk_out);

    if (pmkid_out) {
        static const char pmkid_label[] = "PMK Name";
        uint8_t digest[32];
        CCHmacInit(&hctx, kCCHmacAlgSHA256, pmk_out, 32);
        CCHmacUpdate(&hctx, pmkid_label, sizeof(pmkid_label) - 1);
        CCHmacUpdate(&hctx, aa, 6);
        CCHmacUpdate(&hctx, spa, 6);
        CCHmacFinal(&hctx, digest);
        memcpy(pmkid_out, digest, 16);
    }
    return 0;
}

void wpa2_derive_ptk(const uint8_t pmk[32],
                     const uint8_t aa[6], const uint8_t spa[6],
                     const uint8_t anonce[32], const uint8_t snonce[32],
                     uint8_t ptk_out[48])
{
    static const char label[] = "Pairwise key expansion";
    uint8_t data[22 + 1 + 12 + 64 + 1];
    size_t pos = 0;

    memcpy(data + pos, label, 22); pos += 22;
    data[pos++] = 0x00;

    if (memcmp(aa, spa, 6) < 0) {
        memcpy(data + pos, aa, 6); pos += 6;
        memcpy(data + pos, spa, 6); pos += 6;
    } else {
        memcpy(data + pos, spa, 6); pos += 6;
        memcpy(data + pos, aa, 6); pos += 6;
    }

    if (memcmp(anonce, snonce, 32) < 0) {
        memcpy(data + pos, anonce, 32); pos += 32;
        memcpy(data + pos, snonce, 32); pos += 32;
    } else {
        memcpy(data + pos, snonce, 32); pos += 32;
        memcpy(data + pos, anonce, 32); pos += 32;
    }

    uint8_t digest[CC_SHA1_DIGEST_LENGTH];
    for (uint8_t i = 0; i < 3; i++) {
        data[pos] = i;
        CCHmac(kCCHmacAlgSHA1, pmk, 32, data, pos + 1, digest);
        size_t take = (i < 2) ? 20 : 8;
        memcpy(ptk_out + i * 20, digest, take);
    }
}

void wpa2_compute_mic(const uint8_t kck[16], const uint8_t *frame, size_t len,
                      uint8_t mic_out[16])
{
    uint8_t digest[CC_SHA1_DIGEST_LENGTH];
    CCHmac(kCCHmacAlgSHA1, kck, 16, frame, len, digest);
    memcpy(mic_out, digest, 16);
}

int wpa_ct_memcmp(const uint8_t *a, const uint8_t *b, size_t len)
{
    uint8_t diff = 0;
    for (size_t i = 0; i < len; i++)
        diff |= (uint8_t)(a[i] ^ b[i]);
    return diff != 0;
}

int wpa2_aes_key_unwrap(const uint8_t kek[16], const uint8_t *wrapped, size_t wrapped_len,
                        uint8_t *plain_out, size_t *plain_len_out)
{
    if (!kek || !wrapped || !plain_out || !plain_len_out ||
        wrapped_len < 16 || (wrapped_len % 8) != 0)
        return -1;

    size_t n = (wrapped_len / 8) - 1;
    uint8_t a[8];
    memcpy(a, wrapped, 8);
    memcpy(plain_out, wrapped + 8, n * 8);

    uint8_t inb[16], outb[32];
    for (int j = 5; j >= 0; j--) {
        for (size_t i = n; i >= 1; i--) {
            uint64_t t = (uint64_t)(n * (size_t)j + i);
            uint64_t msb = rd_be64(a) ^ t;
            wr_be64(inb, msb);
            memcpy(inb + 8, plain_out + (i - 1) * 8, 8);

            size_t moved = 0;
            CCCryptorStatus st = CCCrypt(kCCDecrypt, kCCAlgorithmAES128, kCCOptionECBMode,
                                         kek, 16, NULL,
                                         inb, 16, outb, sizeof(outb), &moved);
            if (st != kCCSuccess || moved < 16)
                return -1;
            memcpy(a, outb, 8);
            memcpy(plain_out + (i - 1) * 8, outb + 8, 8);
        }
    }

    static const uint8_t kDefaultIv[8] = {0xA6,0xA6,0xA6,0xA6,0xA6,0xA6,0xA6,0xA6};
    if (wpa_ct_memcmp(a, kDefaultIv, 8) != 0)
        return -1;

    *plain_len_out = n * 8;
    return 0;
}

int wpa_random_bytes(uint8_t *buf, size_t len)
{
    if (!buf || len == 0)
        return -1;
    if (CCRandomGenerateBytes(buf, len) == kCCSuccess)
        return 0;
    return -1;
}

int wpa2_parse_gtk_kde(const uint8_t *key_data, size_t len,
                       uint8_t gtk_out[16], uint32_t *key_id_out)
{
    size_t pos = 0;
    while (pos + 2 <= len) {
        uint8_t tag = key_data[pos];
        uint8_t elen = key_data[pos + 1];
        if (tag == 0xdd && elen == 0)
            break; /* 802.11i padding */
        if (pos + 2 + elen > len)
            break;
        /* GTK KDE: tag=0xdd, OUI=00-0f-ac, data_type=0x01, key_id(1), rsvd(1), gtk(16) */
        if (tag == 0xdd && elen >= 22 &&
            key_data[pos + 2] == 0x00 &&
            key_data[pos + 3] == 0x0f &&
            key_data[pos + 4] == 0xac &&
            key_data[pos + 5] == 0x01) {
            if (key_id_out)
                *key_id_out = (uint32_t)(key_data[pos + 6] & 0x03);
            memcpy(gtk_out, key_data + pos + 8, 16);
            return 0;
        }
        pos += 2 + elen;
    }
    return -1;
}
