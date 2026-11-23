/*-
 * ravynOS B3: CommonCrypto symbol stubs.
 *
 * Apple's libarchive uses CommonCrypto for encrypted-zip AES/HMAC/PBKDF2.
 * ravynOS's libsystem does not export CommonCrypto.  These stubs let Apple's
 * archive_cryptor.c/archive_hmac.c compile and link unchanged; they report
 * "unsupported", which makes libarchive reject encrypted archives cleanly
 * instead of failing to load.  Unencrypted tar/zip (the Apple-fidelity gates)
 * is unaffected.  A real CommonCrypto port is a separate cross-lane task.
 */
#include <stddef.h>
#include <stdint.h>
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonKeyDerivation.h>
#include <CommonCrypto/CommonHMAC.h>

CCCryptorStatus
CCCryptorCreateWithMode(CCOperation op, CCMode mode, CCAlgorithm alg,
    CCPadding padding, const void *iv, const void *key, size_t keyLength,
    const void *tweak, size_t tweakLength, int numRounds,
    CCModeOptions options, CCCryptorRef *cryptorRef)
{
	(void)op; (void)mode; (void)alg; (void)padding; (void)iv; (void)key;
	(void)keyLength; (void)tweak; (void)tweakLength; (void)numRounds;
	(void)options;
	if (cryptorRef) *cryptorRef = NULL;
	return kCCParamError;
}

CCCryptorStatus
CCCryptorRelease(CCCryptorRef cryptorRef)
{
	(void)cryptorRef;
	return kCCParamError;
}

CCCryptorStatus
CCCryptorReset(CCCryptorRef cryptorRef, const void *iv)
{
	(void)cryptorRef; (void)iv;
	return kCCParamError;
}

CCCryptorStatus
CCCryptorUpdate(CCCryptorRef cryptorRef, const void *dataIn,
    size_t dataInLength, void *dataOut, size_t dataOutAvailable,
    size_t *dataOutMoved)
{
	(void)cryptorRef; (void)dataIn; (void)dataInLength; (void)dataOut;
	(void)dataOutAvailable;
	if (dataOutMoved) *dataOutMoved = 0;
	return kCCParamError;
}

CCCryptorStatus
CCKeyDerivationPBKDF(CCPBKDFAlgorithm algorithm, const char *password,
    size_t passwordLen, const uint8_t *salt, size_t saltLen,
    CCPseudoRandomAlgorithm prf, unsigned rounds, uint8_t *derivedKey,
    size_t derivedKeyLen)
{
	(void)algorithm; (void)password; (void)passwordLen; (void)salt;
	(void)saltLen; (void)prf; (void)rounds; (void)derivedKey;
	(void)derivedKeyLen;
	return kCCParamError;
}

void
CCHmacInit(CCHmacContext *ctx, CCHmacAlgorithm algorithm, const void *key,
    size_t keyLength)
{
	(void)ctx; (void)algorithm; (void)key; (void)keyLength;
}

void
CCHmacUpdate(CCHmacContext *ctx, const void *data, size_t dataLength)
{
	(void)ctx; (void)data; (void)dataLength;
}

void
CCHmacFinal(CCHmacContext *ctx, void *macOut)
{
	(void)ctx; (void)macOut;
}
