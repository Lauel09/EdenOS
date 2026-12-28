/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * wpa_crypto.h -- WPA2-PSK (PBKDF2-SHA1 + PRF-384 + HMAC-SHA1-128 + AES Key Unwrap + AES-CCMP)
 * and a WPA3-Personal placeholder KDF (not SAE: no commit/confirm exchange) using
 * CommonCrypto / corecrypto.
 */

#ifndef _AIRPORTD_WPA_CRYPTO_H
#define _AIRPORTD_WPA_CRYPTO_H

#include <stddef.h>
#include <stdint.h>

/* WPA2-PSK: PBKDF2-HMAC-SHA1 (4096 iterations) -> 32-byte PMK */
int wpa2_derive_pmk(const char *passphrase, const uint8_t *ssid, size_t ssid_len,
                    uint8_t pmk_out[32]);

/* WPA3 placeholder PMK/PMKID KDF (not real SAE; hashes passphrase, SSID and addresses
 * without an SAE commit/confirm exchange) */
int wpa3_sae_derive_pmk(const char *passphrase, const uint8_t *ssid, size_t ssid_len,
                        const uint8_t aa[6], const uint8_t spa[6],
                        uint8_t pmk_out[32], uint8_t pmkid_out[16]);

/* IEEE 802.11i PRF-384 -> 48-byte PTK (KCK[16] || KEK[16] || TK[16]) */
void wpa2_derive_ptk(const uint8_t pmk[32],
                     const uint8_t aa[6], const uint8_t spa[6],
                     const uint8_t anonce[32], const uint8_t snonce[32],
                     uint8_t ptk_out[48]);

/* HMAC-SHA1-128 MIC over EAPOL-Key frame (caller zeros MIC field at offset 81..96) */
void wpa2_compute_mic(const uint8_t kck[16], const uint8_t *frame, size_t len,
                      uint8_t mic_out[16]);

/* Constant-time byte comparison */
int wpa_ct_memcmp(const uint8_t *a, const uint8_t *b, size_t len);

/* RFC 3394 AES-128 Key Unwrap: wrapped_len must be multiple of 8 >= 16 */
int wpa2_aes_key_unwrap(const uint8_t kek[16], const uint8_t *wrapped, size_t wrapped_len,
                        uint8_t *plain_out, size_t *plain_len_out);

/* Cryptographically secure random bytes */
int wpa_random_bytes(uint8_t *buf, size_t len);

/* Parse GTK (16 bytes) and key_id from unwrapped EAPOL M3 Key Data KDEs */
int wpa2_parse_gtk_kde(const uint8_t *key_data, size_t len,
                       uint8_t gtk_out[16], uint32_t *key_id_out);

#endif /* _AIRPORTD_WPA_CRYPTO_H */
