#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

void sec_unimpl_once(const char *sym) {
    static char seen[256][64];
    static int nseen = 0;
    for (int i = 0; i < nseen; i++) if (strcmp(seen[i], sym) == 0) return;
    if (nseen < 256) { strncpy(seen[nseen], sym, 63); seen[nseen][63] = 0; nseen++; }
    fprintf(stderr, "[EDEN-UNIMPL] Security %s\n", sym);
    fflush(stderr);
}

OSStatus SecRandomCopyBytes(void *rnd, size_t count, uint8_t *bytes) {
    (void)rnd;
    if (count == 0) return 0;
    if (!bytes) return -4300;
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) fd = open("/dev/random", O_RDONLY);
    if (fd < 0) return -4;
    size_t done = 0;
    while (done < count) {
        ssize_t r = read(fd, bytes + done, count - done);
        if (r <= 0) { close(fd); return -4; }
        done += (size_t)r;
    }
    close(fd);
    return 0;
}

static const struct { int code; const char *msg; } secErrorStrings[] = {
    {-67904, "A qualified certificate statement was expected but missing."},
    {-67903, "The certificate contains multiple extensions with the same extension ID."},
    {-67902, "The verified certificate is a CA rather than an end-entity"},
    {-67901, "The validity period in the certificate exceeds the maximum allowed."},
    {-67900, "The requested name is not allowed for this certificate."},
    {-67899, "The requested policy is not allowed for this certificate."},
    {-67898, "A timestamp authority revocation notification was issued."},
    {-67897, "A timestamp authority revocation warning was issued."},
    {-67896, "A timestamp transaction is waiting."},
    {-67895, "A timestamp transaction was rejected."},
    {-67894, "A signing time was expected but was not found."},
    {-67893, "The timestamp request cannot be handled due to system failure."},
    {-67892, "The additional information requested is not available."},
    {-67891, "The requested extension is not supported by the Timestamp Authority."},
    {-67890, "The requested policy is not supported by the Timestamp Authority."},
    {-67889, "The time source for the Timestamp Authority is not available."},
    {-67888, "The timestamp data submitted has the wrong format."},
    {-67887, "The timestamp transaction is not permitted or supported."},
    {-67886, "An unrecognized or unsupported Algorithm Identifier in timestamp."},
    {-67885, "The timestamp service is not available."},
    {-67884, "The timestamp was not trusted."},
    {-67883, "The timestamp was not valid."},
    {-67882, "A timestamp was expected but was not found."},
    {-67881, "The extended key usage extension was not marked critical."},
    {-67880, "A required certificate extension is missing."},
    {-67879, "The modify mode is not valid."},
    {-67878, "The new owner is not valid."},
    {-67877, "The index information is not valid."},
    {-67876, "The access request is not valid."},
    {-67875, "The database location is not valid."},
    {-67874, "The operator is not supported."},
    {-67873, "The number of selection predicates is not supported."},
    {-67872, "The query limits are not supported."},
    {-67871, "A missing value was detected."},
    {-67870, "The data store is open."},
    {-67869, "The database is locked."},
    {-67868, "The parsing module was not valid."},
    {-67867, "The field format was incompatible."},
    {-67866, "Too many fields were specified."},
    {-67865, "The number of record types is not supported."},
    {-67864, "The number of indexes is not supported."},
    {-67863, "The number of attributes is not supported."},
    {-67862, "The locality is not supported."},
    {-67861, "The index information is not supported."},
    {-67860, "The field format is not supported."},
    {-67859, "No field values were detected."},
    {-67858, "The CRL index was not valid."},
    {-67857, "The bundle information was not valid."},
    {-67856, "The request descriptor was not valid."},
    {-67855, "The requestor was not valid."},
    {-67854, "The validity period was not valid."},
    {-67853, "The encoding was not valid."},
    {-67852, "The tuple credentials are not valid."},
    {-67851, "The base ACLs are not valid."},
    {-67850, "The tuple group was not valid."},
    {-67849, "The service is not supported."},
    {-67848, "The address type is not supported."},
    {-67847, "The request was rejected."},
    {-67846, "The request was lost."},
    {-67845, "The trust policy had a rejected form."},
    {-67844, "No default authority was detected."},
    {-67843, "The certificate was not trusted."},
    {-67842, "Multiple values are not supported."},
    {-67841, "The tuple was not valid."},
    {-67840, "The stop-on policy was not valid."},
    {-67839, "The response vector was not valid."},
    {-67838, "The request inputs are not valid."},
    {-67837, "The trust policy reason was not valid."},
    {-67836, "The time specified was not valid."},
    {-67835, "The policy identifiers are not valid."},
    {-67834, "The index was not valid."},
    {-67833, "The identifier was not valid."},
    {-67832, "The ID was not valid."},
    {-67831, "The form type was not valid."},
    {-67830, "The CRL was not valid."},
    {-67829, "The CRL type was not valid."},
    {-67828, "The CRL encoding was not valid."},
    {-67827, "The CRL authority was not valid."},
    {-67826, "The certificate authority was not valid."},
    {-67825, "A verify action has failed."},
    {-67824, "The authority was not valid."},
    {-67823, "The action was not valid."},
    {-67822, "Insufficient credentials were detected."},
    {-67821, "The certificate was suspended."},
    {-67820, "The certificate was revoked."},
    {-67819, "The certificate is not yet valid."},
    {-67818, "An expired certificate was detected."},
    {-67817, "The certificate cannot operate."},
    {-67816, "An invalid CRL group was detected."},
    {-67815, "An invalid digest algorithm was detected."},
    {-67814, "The user is already logged in."},
    {-67813, "An invalid login name was detected."},
    {-67812, "A device verification failure has occurred."},
    {-67811, "The public key was inconsistent."},
    {-67810, "A block size mismatch occurred."},
    {-67809, "The query size is unknown."},
    {-67808, "A cryptographic verification failure has occurred."},
    {-67807, "A staged operation was not started."},
    {-67806, "A staged operation is in progress."},
    {-67805, "A wrapped key format attribute was missing."},
    {-67804, "A wrapped key format attribute was not valid."},
    {-67803, "A symmetric key format attribute was missing."},
    {-67802, "A symmetric key format attribute was not valid."},
    {-67801, "A private key format attribute was missing."},
    {-67800, "A private key format attribute was not valid."},
    {-26275, "Unable to decode the provided data."},
    {-26267, "A certificate was not signed by its proposed parent."},
    {-25320, "In dark wake, no UI possible"},
    {-25319, "The specified preferences domain is not valid."},
    {-25318, "One or more certificates required to validate this certificate cannot be found."},
    {-25317, "The contents of this item cannot be modified."},
    {-25316, "The contents of this item cannot be retrieved."},
    {-25315, "User interaction is required, but is currently not allowed."},
    {-25314, "A required component (policy module) could not be loaded. You may need to restart your computer."},
    {-25313, "A required component (certificate module) could not be loaded. You may need to restart your computer."},
    {-25312, "A required component (data storage module) could not be loaded. You may need to restart your computer."},
    {-25311, "This item specifies a key size which is too large or too small."},
    {-25310, "This keychain was created by a different version of the system software and cannot be opened."},
    {-25309, "The specified attribute could not be modified."},
    {-25308, "User interaction is not allowed."},
    {-25307, "A default keychain could not be found."},
    {-25306, "The specified item does not appear to be a valid keychain item."},
    {-25305, "Unable to search the current keychain."},
    {-25304, "The specified item is no longer valid. It may have been deleted from the keychain."},
    {-25303, "The specified attribute does not exist."},
    {-25302, "This item contains information which is too large or in a format that cannot be displayed."},
    {-25301, "There is not enough memory available to use the specified item."},
    {-25300, "The specified item could not be found in the keychain."},
    {-25299, "The specified item already exists in the keychain."},
    {-25298, "The specified callback function is not valid."},
    {-25297, "The specified callback function is already installed."},
    {-25296, "A keychain with the same name already exists."},
    {-25295, "The specified keychain is not a valid keychain file."},
    {-25294, "The specified keychain could not be found."},
    {-25293, "The user name or passphrase you entered is not correct."},
    {-25292, "This keychain cannot be modified."},
    {-25291, "No keychain is available. You may need to restart your computer."},
    {-25264, "MAC verification failed during PKCS12 import (wrong password?)"},
    {-25263, "No Trust Settings were found."},
    {-25262, "The Trust Settings Record was corrupted."},
    {-25261, "The password reference was invalid."},
    {-25260, "Passphrase is required for import/export."},
    {-25259, "An attempt was made to import multiple private keys."},
    {-25258, "Key material must be wrapped for export."},
    {-25257, "Unknown format in import."},
    {-25256, "Import/Export format unsupported."},
    {-25245, "No trust results are available."},
    {-25244, "Invalid attempt to change the owner of this item."},
    {-25243, "The specified item has no access control."},
    {-25242, "The specified trust setting is invalid."},
    {-25241, "The specified policy cannot be found."},
    {-25240, "The specified access control list is not in standard (simple) form."},
    {-20053, "OSStatus -20053"},
    {-20052, "OSStatus -20052"},
    {-9890, "Early application data rejected by peer"},
    {-9886, "ATS violation: peer certificate is not issued by trusted peer"},
    {-9885, "ATS violation: peer certificate hash algorithm is not ATS compliant"},
    {-9884, "ATS violation: peer leaf certificate hash algorithm is not ATS compliant"},
    {-9883, "ATS violation: peer key size is not ATS compliant"},
    {-9882, "ATS violation: selected ciphersuite is not ATS compliant"},
    {-9881, "ATS violation: minimum protocol version is not ATS compliant"},
    {-9880, "ATS violation"},
    {-9865, "unknown or unrecognized name"},
    {-9864, "unknown PSK identity"},
    {-9863, "certificate required"},
    {-9862, "bad OCSP response"},
    {-9861, "missing extension"},
    {-9860, "inappropriate fallback"},
    {-9859, "decode failed"},
    {-9858, "handshake failed"},
    {-9857, "decompression failed"},
    {-9856, "peer rejected unexpected message"},
    {-9855, "unsupported TLS extension"},
    {-9854, "TLS configuration failed"},
    {-9853, "network timeout triggered"},
    {-9852, "transport (socket) shutdown, e.g., TCP RST or FIN."},
    {-9851, "SNI"},
    {-9850, "weak ephemeral dh key"},
    {-9849, "unexpected (skipped) record in DTLS"},
    {-9848, "configuration error"},
    {-9847, "record overflow"},
    {-9846, "bad MAC"},
    {-9845, "decryption failure"},
    {-9844, "peer dropped connection before responding"},
    {-9843, "peer host name mismatch"},
    {-9842, "server has requested a client cert"},
    {-9841, "peer cert is valid, or was ignored if verification disabled"},
    {-9840, "no renegotiation allowed"},
    {-9839, "user canceled"},
    {-9838, "internal error"},
    {-9837, "insufficient security"},
    {-9836, "bad protocol version"},
    {-9835, "export restriction"},
    {-9834, "decryption error"},
    {-9833, "decoding error"},
    {-9832, "access denied"},
    {-9831, "unknown Cert Authority"},
    {-9830, "illegal parameter"},
    {-9829, "unknown certificate"},
    {-9828, "certificate expired"},
    {-9827, "certificate revoked"},
    {-9826, "bad unsupported cert format"},
    {-9825, "misc. bad certificate"},
    {-9824, "handshake failure"},
    {-9823, "decompression failure"},
    {-9822, "record overflow"},
    {-9821, "decryption failed"},
    {-9820, "bad MAC"},
    {-9819, "unexpected message received"},
    {-9818, "bad SSLCipherSuite"},
    {-9817, "insufficient buffer provided"},
    {-9816, "server closed session with no notification"},
    {-9815, "chain had a cert not yet valid"},
    {-9814, "chain had an expired cert"},
    {-9813, "cert chain not verified by root"},
    {-9812, "valid cert chain, untrusted root"},
    {-9811, "module attach failure"},
    {-9810, "Internal error"},
    {-9809, "underlying cryptographic error"},
    {-9808, "bad certificate format"},
    {-9807, "invalid certificate chain"},
    {-9806, "connection closed via error"},
    {-9805, "connection closed gracefully"},
    {-9804, "attempt to restore an unknown session"},
    {-9803, "I/O would block (not fatal)"},
    {-9802, "Fatal alert"},
    {-9801, "Cipher Suite negotiation failure"},
    {-9800, "SSL protocol error"},
    {-4960, "errSecCoreFoundationUnknown"},
    {-2070, "errSecInternalComponent"},
    {-909, "Bad parameter or invalid state for operation."},
    {-128, "User canceled the operation."},
    {-108, "Failed to allocate memory."},
    {-61, "Write permissions error."},
    {-50, "One or more parameters passed to a function were not valid."},
    {-49, "File already open with write permission."},
    {-36, "I/O error."},
    {-34, "The disk is full."},
    {-4, "Function or operation not implemented."},
    {0, "No error."},
    {-2147409654, "CSSMERR_TP_CERT_EXPIRED"},
    {-2147409622, "CSSMERR_TP_NOT_TRUSTED"},
    {-2147408896, "Host name mismatch"},
    {-2147408889, "Invalid Extended Key Usage for policy"},
    {-2147409651, "CSSMERR_TP_CERT_SUSPENDED"},
    {-2147408890, "Invalid Key Usage for policy"},
    {-2147408893, "Invalid BasicConstraints.CA"},
    {-2147408887, "PathLengthConstraint exceeded"},
    {-2147409652, "CSSMERR_TP_CERT_REVOKED"},
    {-2147408842, "Trust Setting: deny"},
    {-2147408894, "Basic Constraints extension required per policy, but not present"},
    {-2147408840, "Unknown critical Qualified Cert Statement ID"},
    {-2147408841, "Invalid empty SubjectName"},
    {-2147408892, "Invalid Authority Key ID"},
    {-2147409643, "CSSMERR_TP_INVALID_CERTIFICATE"},
    {-2147408895, "Non-understood extension with Critical flag true"},
    {-2147408849, "Illegal cert chain length for Code Signing"},
    {-2147408891, "Invalid Subject Key ID"},
    {-2147408888, "Invalid Subject/Authority Key ID Linkage"},
    {-2147408886, "Cert group terminated at a root cert which did not self-verify"},
    {-67799, "A public key format attribute was missing."},
    {-67798, "A public key format attribute was not valid."},
    {-67797, "An access credentials attribute was missing."},
    {-67796, "An access credentials attribute was not valid."},
    {-67795, "A database handle attribute was missing."},
    {-67794, "A database handle attribute was not valid."},
    {-67793, "An iteration count attribute was missing."},
    {-67792, "An iteration count attribute was not valid."},
    {-67791, "A subprime attribute was missing."},
    {-67790, "A subprime attribute was not valid."},
    {-67789, "A base attribute was missing."},
    {-67788, "A base attribute was not valid."},
    {-67787, "A prime attribute was missing."},
    {-67786, "A prime attribute was not valid."},
    {-67785, "A version attribute was missing."},
    {-67784, "A version attribute was not valid."},
    {-67783, "An end date attribute was missing."},
    {-67782, "An end date attribute was not valid."},
    {-67781, "A start date attribute was missing."},
    {-67780, "A start date attribute was not valid."},
    {-67779, "An effective bits attribute was missing."},
    {-67778, "An effective bits attribute was not valid."},
    {-67777, "A mode attribute was missing."},
    {-67776, "A mode attribute was not valid."},
    {-67775, "A key type attribute was missing."},
    {-67774, "A key type attribute was not valid."},
    {-67773, "A label attribute was missing."},
    {-67772, "A label attribute was not valid."},
    {-67771, "An algorithm parameters attribute was missing."},
    {-67770, "An algorithm parameters attribute was not valid."},
    {-67769, "The number of rounds attribute was missing."},
    {-67768, "The number of rounds attribute was not valid."},
    {-67767, "An output size attribute was missing."},
    {-67766, "An output size attribute was not valid."},
    {-67765, "A block size attribute was missing."},
    {-67764, "A block size attribute was not valid."},
    {-67763, "A key length attribute was missing."},
    {-67762, "A key length attribute was not valid."},
    {-67761, "A passphrase attribute was missing."},
    {-67760, "A passphrase attribute was not valid."},
    {-67759, "A seed attribute was missing."},
    {-67758, "A seed attribute was not valid."},
    {-67757, "A random number attribute was missing."},
    {-67756, "A random number attribute was not valid."},
    {-67755, "A padding attribute was missing."},
    {-67754, "A padding attribute was not valid."},
    {-67753, "A salt attribute was missing."},
    {-67752, "A salt attribute was not valid."},
    {-67751, "An init vector attribute was missing."},
    {-67750, "An init vector attribute was not valid."},
    {-67749, "A key attribute was missing."},
    {-67748, "A key attribute was not valid."},
    {-67747, "An invalid algorithm was encountered."},
    {-67746, "An invalid context was encountered."},
    {-67745, "The output vector is not valid."},
    {-67744, "The input vector is not valid."},
    {-67743, "The vector of buffers is not supported."},
    {-67742, "The key format is not valid."},
    {-67741, "The key label is not supported."},
    {-67740, "The key label is not valid."},
    {-67739, "The key attribute mask is not supported."},
    {-67738, "The key attribute mask is not valid."},
    {-67737, "The key usage mask is not supported."},
    {-67736, "The key usage mask is not valid."},
    {-67735, "The key size is not supported."},
    {-67734, "The key header format is not supported."},
    {-67733, "The key header is inconsistent."},
    {-67732, "The key blob type is incorrect."},
    {-67731, "The key usage is incorrect."},
    {-67730, "An algorithm mismatch was encountered."},
    {-67729, "You are not logged in."},
    {-67728, "The CSP handle was busy."},
    {-67727, "A device error was encountered."},
    {-67726, "The privilege is not supported."},
    {-67725, "An output length error was encountered."},
    {-67724, "An input length error was encountered."},
    {-67723, "An event notification callback was not found."},
    {-67722, "A module was not found."},
    {-67721, "A module failed to initialize."},
    {-67720, "An attribute was not in the context."},
    {-67719, "An invalid subservice ID was encountered."},
    {-67718, "A module was not loaded."},
    {-67717, "An invalid service mask was encountered."},
    {-67716, "An invalid add-in function table was encountered."},
    {-67715, "A library reference was not found."},
    {-67714, "The add-in unload operation has failed."},
    {-67713, "An invalid key hierarchy was encountered."},
    {-67712, "An invalid key was encountered."},
    {-67711, "The add-in load operation has failed."},
    {-67710, "The EMM unload has failed."},
    {-67709, "The EMM load has failed."},
    {-67708, "An invalid PVC was encountered."},
    {-67707, "The PVC is already configured."},
    {-67706, "An invalid scope was encountered."},
    {-67705, "The privilege was not granted."},
    {-67704, "An incompatible version was encountered."},
    {-67703, "An invalid sample value was encountered."},
    {-67702, "An invalid ACL was encountered."},
    {-67701, "An invalid record was encountered."},
    {-67700, "Invalid access credentials were encountered."},
    {-67699, "An ACL change operation has failed."},
    {-67698, "An ACL add operation has failed."},
    {-67697, "An ACL replace operation has failed."},
    {-67696, "An ACL delete operation has failed."},
    {-67695, "A callback has failed."},
    {-67694, "An invalid value was detected."},
    {-67693, "The specified query was not valid."},
    {-67692, "The specified tag was not found."},
    {-67691, "An invalid certificate group was encountered."},
    {-67690, "An invalid certificate reference was encountered."},
    {-67689, "An invalid name was encountered."},
    {-67688, "An invalid signature was encountered."},
    {-67687, "An unknown tag was encountered."},
    {-67686, "A verification failure occurred."},
    {-67685, "An invalid number of fields were encountered."},
    {-67684, "The certificate revocation list is already signed."},
    {-67683, "An invalid network address was encountered."},
    {-67682, "An invalid passthrough ID was encountered."},
    {-67681, "An invalid DB list was encountered."},
    {-67680, "An invalid handle was encountered."},
    {-67679, "An invalid GUID was encountered."},
    {-67678, "A module manifest verification failure has occurred."},
    {-67677, "A function has failed."},
    {-67676, "Self-check has failed."},
    {-67675, "An invalid pointer was encountered."},
    {-67674, "A Module Directory Service error has occurred."},
    {-67673, "Invalid data was encountered."},
    {-67672, "A memory error has occurred."},
    {-67671, "An internal error has occurred."},
    {-67670, "A function address was not within the verified module."},
    {-67669, "A reference to the calling module was not found in the list of authorized callers."},
    {-67668, "The CSSM handle does not match with the service type."},
    {-67667, "A function was called without initializing CSSM."},
    {-67666, "errSecMobileMeFailedConsistencyCheck"},
    {-67665, "errSecMobileMeCSRVerifyFailure"},
    {-67664, "errSecMobileMeNoRequestPending"},
    {-67663, "errSecMobileMeRequestAlreadyPending"},
    {-67662, "errSecMobileMeServerServiceErr"},
    {-67661, "errSecMobileMeServerAlreadyExists"},
    {-67660, "errSecMobileMeServerNotAvailable"},
    {-67659, "errSecMobileMeServerError"},
    {-67658, "errSecMobileMeRequestRedirected"},
    {-67657, "errSecMobileMeRequestQueued"},
    {-67656, "An unknown qualified certificate statement was encountered."},
    {-67655, "An invalid certificate subject name was encountered."},
    {-67654, "The trust setting for this policy was set to Deny."},
    {-67653, "Resource signing has encountered an error in the extended key usage."},
    {-67652, "Resource signing has encountered an incorrect certificate chain length."},
    {-67651, "Code signing indicated use of a development-only certificate."},
    {-67650, "Code signing found no extended key usage."},
    {-67649, "Code signing encountered an incorrect path length constraint."},
    {-67648, "Code signing found no basic constraints."},
    {-67647, "Code signing encountered an incorrect certificate chain length."},
    {-67646, "The OCSP response nonce did not match the request."},
    {-67645, "The OCSP responder rejected this request as unauthorized."},
    {-67644, "The OCSP responder requires a signature."},
    {-67643, "The OCSP responder is busy, try again later."},
    {-67642, "The OCSP responder encountered an internal error."},
    {-67641, "The OCSP responder was given a malformed request."},
    {-67640, "The OCSP response had no signer."},
    {-67639, "The OCSP response had an invalid signature."},
    {-67638, "The record was modified."},
    {-67637, "The OCSP response was not trusted to a root or anchor certificate."},
    {-67636, "A network failure occurred."},
    {-67635, "An incomplete certificate revocation check occurred."},
    {-67634, "An end-of-data was detected."},
    {-67633, "The OCSP server did not recognize this certificate."},
    {-67632, "OCSP service is unavailable."},
    {-67631, "The OCSP request was incorrect or could not be parsed."},
    {-67630, "The OCSP response was incorrect or could not be parsed."},
    {-67629, "The appropriate extended key usage for SSL was not found."},
    {-67628, "The subject alternative name extension is not marked as critical."},
    {-67627, "No email address was found in the certificate."},
    {-67626, "The key usage extension is not marked as critical."},
    {-67625, "The key usage is not compatible with SMIME."},
    {-67624, "The appropriate extended key usage for SMIME was not found."},
    {-67623, "An email address mismatch was encountered."},
    {-67622, "The issuing distribution point was not valid."},
    {-67621, "The CRL policy failed."},
    {-67620, "The CRL is not trusted."},
    {-67619, "An unknown CRL extension was encountered."},
    {-67618, "An unknown certificate extension was encountered."},
    {-67617, "The CRL has a bad Uniform Resource Identifier."},
    {-67616, "The CRL server is down."},
    {-67615, "The CRL was not found."},
    {-67614, "The CRL is not yet valid."},
    {-67613, "The CRL has expired."},
    {-67612, "The root or anchor certificate is not valid."},
    {-67611, "The path length constraint was exceeded."},
    {-67610, "The ID linkage is not valid."},
    {-67609, "The extended key usage is not valid."},
    {-67608, "The key usage is not valid for the specified policy."},
    {-67607, "The subject key ID is not valid."},
    {-67606, "The authority key ID is not valid."},
    {-67605, "No basic CA constraints were found."},
    {-67604, "No basic constraints were found."},
    {-67603, "There is an unknown critical extension flag."},
    {-67602, "A host name mismatch has occurred."},
    {-67601, "The specified database has an incompatible key blob."},
    {-67600, "The specified database has an incompatible blob."},
    {-67599, "The specified database has an invalid key blob."},
    {-67598, "The specified database has an invalid blob."},
    {-67597, "The file is too big."},
    {-67596, "The quota was exceeded."},
    {-67595, "A SSLv2 rollback error has occurred."},
    {-67594, "A conversion error has occurred."},
    {-67593, "The specified key has an invalid end date."},
    {-67592, "The specified key has an invalid start date."},
    {-67591, "A signature mismatch has occurred."},
    {-67590, "The public key is incomplete."},
    {-67589, "Adding an application ACL subject failed."},
    {-67588, "A device failure has occurred."},
    {-67587, "A device reset has occurred."},
    {-67586, "The client ID is not correct."},
    {-67585, "The required service is not available."},
    {-34020, "Client is restricted and is not permitted to perform this operation."},
    {-34018, "A required entitlement isn't present."},
};

CFStringRef SecCopyErrorMessageString(OSStatus err, void *reserved) {
    (void)reserved;
    for (size_t i = 0; i < sizeof(secErrorStrings) / sizeof(secErrorStrings[0]); i++) {
        if (secErrorStrings[i].code == (int)err) return CFStringCreateWithCString(kCFAllocatorDefault, secErrorStrings[i].msg, kCFStringEncodingUTF8);
    }
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("OSStatus %d"), (int)err);
}

/* Compile-time CFSTR constants (safe before/without __mod_init_func). */
CFStringRef kSecClass = CFSTR("class");
CFStringRef kSecReturnRef = CFSTR("r_Ref");
CFStringRef kSecReturnData = CFSTR("r_Data");
CFStringRef kSecReturnAttributes = CFSTR("r_Attributes");
CFStringRef kSecReturnPersistentRef = CFSTR("r_PersistentRef");
CFStringRef kSecMatchLimit = CFSTR("m_Limit");
CFStringRef kSecMatchLimitOne = CFSTR("m_LimitOne");
CFStringRef kSecMatchLimitAll = CFSTR("m_LimitAll");
CFStringRef kSecClassCertificate = CFSTR("cert");
CFStringRef kSecClassKey = CFSTR("keys");
CFStringRef kSecClassIdentity = CFSTR("idnt");
CFStringRef kSecClassGenericPassword = CFSTR("genp");
CFStringRef kSecClassInternetPassword = CFSTR("inet");
CFStringRef kSecAttrAccount = CFSTR("acct");
CFStringRef kSecAttrService = CFSTR("svce");
CFStringRef kSecAttrLabel = CFSTR("labl");
CFStringRef kSecValueRef = CFSTR("v_Ref");
CFStringRef kSecValueData = CFSTR("v_Data");
CFStringRef kSecAttrApplicationLabel = CFSTR("klbl");
CFStringRef kSecAttrPublicKeyHash = CFSTR("pkhh");
CFStringRef kSecImportItemIdentity = CFSTR("identity");
CFStringRef kSecMatchPolicy = CFSTR("m_Policy");
CFStringRef kSecImportItemLabel = CFSTR("label");
CFStringRef kSecImportItemKeyID = CFSTR("keyid");
CFStringRef kSecImportItemTrust = CFSTR("trust");
CFStringRef kSecImportItemCertChain = CFSTR("chain");
CFStringRef kSecImportExportPassphrase = CFSTR("passphrase");
CFStringRef kSecImportExportKeychain = CFSTR("keychain");
CFStringRef kSecImportExportAccess = CFSTR("access");
CFStringRef kSecMatchItemList = CFSTR("m_ItemList");
CFStringRef kSecMatchSearchList = CFSTR("m_SearchList");
CFStringRef kSecAttrServer = CFSTR("srvr");
CFStringRef kSecAttrProtocol = CFSTR("ptcl");
CFStringRef kSecAttrPort = CFSTR("port");
CFStringRef kSecAttrPath = CFSTR("path");
CFStringRef kSecAttrSecurityDomain = CFSTR("sdmn");
CFStringRef kSecAttrAuthenticationType = CFSTR("atyp");
CFStringRef kSecAttrAuthenticationTypeDefault = CFSTR("dflt");
CFStringRef kSecAttrAuthenticationTypeHTTPBasic = CFSTR("http");
CFStringRef kSecAttrAuthenticationTypeHTTPDigest = CFSTR("httd");
CFStringRef kSecAttrAuthenticationTypeNTLM = CFSTR("ntlm");
CFStringRef kSecAttrAuthenticationTypeRPA = CFSTR("rpaa");
CFStringRef kSecAttrAuthenticationTypeHTMLForm = CFSTR("form");
CFStringRef kSecAttrAuthenticationTypeMSN = CFSTR("msna");
CFStringRef kSecAttrAuthenticationTypeDPA = CFSTR("dpaa");
CFStringRef kSecAttrAccessible = CFSTR("pdmn");
CFStringRef kSecAttrAccessibleWhenUnlocked = CFSTR("ak");
CFStringRef kSecAttrAccessibleAfterFirstUnlock = CFSTR("ck");
CFStringRef kSecAttrAccessibleAlways = CFSTR("dk");
CFStringRef kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly = CFSTR("akpu");
CFStringRef kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly = CFSTR("cku");
CFStringRef kSecAttrAccessibleWhenUnlockedThisDeviceOnly = CFSTR("aku");
CFStringRef kSecAttrAccessibleAlwaysThisDeviceOnly = CFSTR("dku");
CFStringRef kSecAttrSynchronizable = CFSTR("sync");
CFStringRef kSecAttrSynchronizableAny = CFSTR("syna");
CFStringRef kSecAttrCreationDate = CFSTR("cdat");
CFStringRef kSecAttrModificationDate = CFSTR("mdat");
CFStringRef kSecAttrDescription = CFSTR("desc");
CFStringRef kSecAttrComment = CFSTR("icmt");
CFStringRef kSecAttrCreator = CFSTR("crtr");
CFStringRef kSecAttrType = CFSTR("type");
CFStringRef kSecAttrIsInvisible = CFSTR("invi");
CFStringRef kSecAttrIsNegative = CFSTR("nega");
CFStringRef kSecAttrGeneric = CFSTR("gena");
CFStringRef kSecAttrAccess = CFSTR("acls");
CFStringRef kSecAttrAccessControl = CFSTR("accc");
CFStringRef kSecAttrAccessGroup = CFSTR("agrp");
CFStringRef kSecAttrKeyType = CFSTR("type");
CFStringRef kSecAttrKeyClass = CFSTR("kcls");
CFStringRef kSecAttrKeyTypeRSA = CFSTR("42");
CFStringRef kSecAttrKeyTypeEC = CFSTR("73");
CFStringRef kSecAttrKeyTypeECSECPrimeRandom = CFSTR("73");
CFStringRef kSecAttrKeyTypeECDSA = CFSTR("73");
CFStringRef kSecAttrKeyTypeEd25519 = CFSTR("ed25519");
CFStringRef kSecAttrKeyTypeX25519 = CFSTR("x25519");
CFStringRef kSecAttrKeyTypeAES = CFSTR("2147483649");
CFStringRef kSecAttrKeyTypeDES = CFSTR("14");
CFStringRef kSecAttrKeyType3DES = CFSTR("17");
CFStringRef kSecAttrKeyTypeRC4 = CFSTR("25");
CFStringRef kSecAttrKeyTypeRC2 = CFSTR("23");
CFStringRef kSecAttrKeyTypeCAST = CFSTR("56");
CFStringRef kSecAttrKeyTypeDSA = CFSTR("43");
CFStringRef kSecAttrKeyClassPublic = CFSTR("0");
CFStringRef kSecAttrKeyClassPrivate = CFSTR("1");
CFStringRef kSecAttrKeyClassSymmetric = CFSTR("2");
CFStringRef kSecAttrKeySizeInBits = CFSTR("bsiz");
CFStringRef kSecAttrEffectiveKeySize = CFSTR("esiz");
CFStringRef kSecAttrIsPermanent = CFSTR("perm");
CFStringRef kSecAttrApplicationTag = CFSTR("atag");
CFStringRef kSecAttrIsSensitive = CFSTR("sens");
CFStringRef kSecAttrIsExtractable = CFSTR("extr");
CFStringRef kSecAttrCanEncrypt = CFSTR("encr");
CFStringRef kSecAttrCanDecrypt = CFSTR("decr");
CFStringRef kSecAttrCanDerive = CFSTR("drve");
CFStringRef kSecAttrCanSign = CFSTR("sign");
CFStringRef kSecAttrCanVerify = CFSTR("vrfy");
CFStringRef kSecAttrCanWrap = CFSTR("wrap");
CFStringRef kSecAttrCanUnwrap = CFSTR("unwp");
CFStringRef kSecAttrSubject = CFSTR("subj");
CFStringRef kSecAttrIssuer = CFSTR("issr");
CFStringRef kSecAttrSerialNumber = CFSTR("slnr");
CFStringRef kSecAttrSubjectKeyID = CFSTR("skid");
CFStringRef kSecAttrCertificateType = CFSTR("ctyp");
CFStringRef kSecAttrCertificateEncoding = CFSTR("cenc");
CFStringRef kSecAttrTokenID = CFSTR("tkid");
CFStringRef kSecAttrTokenIDSecureEnclave = CFSTR("com.apple.setoken");
CFStringRef kSecAttrPRF = CFSTR("prf");
CFStringRef kSecAttrPRFHmacAlgSHA1 = CFSTR("hsha1");
CFStringRef kSecAttrPRFHmacAlgSHA224 = CFSTR("hsha224");
CFStringRef kSecAttrPRFHmacAlgSHA256 = CFSTR("hsha256");
CFStringRef kSecAttrPRFHmacAlgSHA384 = CFSTR("hsha384");
CFStringRef kSecAttrPRFHmacAlgSHA512 = CFSTR("hsha512");
CFStringRef kSecAttrSalt = CFSTR("salt");
CFStringRef kSecAttrRounds = CFSTR("rounds");
CFStringRef kSecAttrSyncViewHint = CFSTR("vwht");
CFStringRef kSecAttrProtocolAFP = CFSTR("afp ");
CFStringRef kSecAttrProtocolAppleTalk = CFSTR("atlk");
CFStringRef kSecAttrProtocolDAAP = CFSTR("daap");
CFStringRef kSecAttrProtocolEPPC = CFSTR("eppc");
CFStringRef kSecAttrProtocolFTP = CFSTR("ftp ");
CFStringRef kSecAttrProtocolFTPAccount = CFSTR("ftpa");
CFStringRef kSecAttrProtocolFTPProxy = CFSTR("ftpx");
CFStringRef kSecAttrProtocolFTPS = CFSTR("ftps");
CFStringRef kSecAttrProtocolHTTP = CFSTR("http");
CFStringRef kSecAttrProtocolHTTPProxy = CFSTR("htpx");
CFStringRef kSecAttrProtocolHTTPS = CFSTR("htps");
CFStringRef kSecAttrProtocolHTTPSProxy = CFSTR("htsx");
CFStringRef kSecAttrProtocolIMAP = CFSTR("imap");
CFStringRef kSecAttrProtocolIMAPS = CFSTR("imps");
CFStringRef kSecAttrProtocolIPP = CFSTR("ipp ");
CFStringRef kSecAttrProtocolIRC = CFSTR("irc ");
CFStringRef kSecAttrProtocolIRCS = CFSTR("ircs");
CFStringRef kSecAttrProtocolLDAP = CFSTR("ldap");
CFStringRef kSecAttrProtocolLDAPS = CFSTR("ldps");
CFStringRef kSecAttrProtocolNNTP = CFSTR("nntp");
CFStringRef kSecAttrProtocolNNTPS = CFSTR("ntps");
CFStringRef kSecAttrProtocolPOP3 = CFSTR("pop3");
CFStringRef kSecAttrProtocolPOP3S = CFSTR("pops");
CFStringRef kSecAttrProtocolRTSP = CFSTR("rtsp");
CFStringRef kSecAttrProtocolRTSPProxy = CFSTR("rtsx");
CFStringRef kSecAttrProtocolSMB = CFSTR("smb ");
CFStringRef kSecAttrProtocolSMTP = CFSTR("smtp");
CFStringRef kSecAttrProtocolSOCKS = CFSTR("sox ");
CFStringRef kSecAttrProtocolSSH = CFSTR("ssh ");
CFStringRef kSecAttrProtocolTelnet = CFSTR("teln");
CFStringRef kSecAttrProtocolTelnetS = CFSTR("tels");
CFStringRef kSecValuePersistentRef = CFSTR("v_PersistentRef");
CFStringRef kSecUseKeychain = CFSTR("u_Keychain");
CFStringRef kSecUseDataProtectionKeychain = CFSTR("nleg");
CFStringRef kSecUseItemList = CFSTR("u_ItemList");
CFStringRef kSecUseAuthenticationUI = CFSTR("u_AuthUI");
CFStringRef kSecUseAuthenticationUIAllow = CFSTR("u_AuthUIA");
CFStringRef kSecUseAuthenticationUIFail = CFSTR("u_AuthUIF");
CFStringRef kSecUseAuthenticationUISkip = CFSTR("u_AuthUIS");
CFStringRef kSecUseNoAuthenticationUI = CFSTR("u_NoAuthUI");
CFStringRef kSecUseAuthenticationContext = CFSTR("u_AuthCtx");
CFStringRef kSecUseOperationPrompt = CFSTR("u_OpPrompt");
CFStringRef kSecMatchCaseInsensitive = CFSTR("m_CaseInsensitive");
CFStringRef kSecMatchDiacriticInsensitive = CFSTR("m_DiacriticInsensitive");
CFStringRef kSecMatchWidthInsensitive = CFSTR("m_WidthInsensitive");
CFStringRef kSecMatchSubjectContains = CFSTR("m_SubjectContains");
CFStringRef kSecMatchSubjectStartsWith = CFSTR("m_SubjectStartsWith");
CFStringRef kSecMatchSubjectEndsWith = CFSTR("m_SubjectEndsWith");
CFStringRef kSecMatchSubjectWholeString = CFSTR("m_SubjectWholeString");
CFStringRef kSecMatchIssuers = CFSTR("m_Issuers");
CFStringRef kSecMatchValidOnDate = CFSTR("m_ValidOnDate");
CFStringRef kSecMatchTrustedOnly = CFSTR("m_TrustedOnly");
CFStringRef kSecMatchEmailAddressIfPresent = CFSTR("m_EmailAddressIfPresent");
CFStringRef kSecMatchHostOrSubdomainOfHost = CFSTR("m_HostOrSubdomainOfHost");
CFStringRef kSecPolicyOid = CFSTR("SecPolicyOid");
CFStringRef kSecPolicyName = CFSTR("SecPolicyName");
CFStringRef kSecPolicyAppleSSL = CFSTR("1.2.840.113635.100.1.3");
CFStringRef kSecPolicyAppleX509Basic = CFSTR("1.2.840.113635.100.1.2");
CFStringRef kSecPolicyAppleRevocation = CFSTR("1.2.840.113635.100.1.21");
CFStringRef kSecPolicyClient = CFSTR("SecPolicyClient");
CFStringRef kSecPolicyRevocationFlags = CFSTR("SecPolicyRevocationFlags");
CFStringRef kSecPolicyTeamIdentifier = CFSTR("SecPolicyTeamIdentifier");
CFStringRef kSecPropertyKeyType = CFSTR("type");
CFStringRef kSecPropertyKeyLabel = CFSTR("label");
CFStringRef kSecPropertyKeyLocalizedLabel = CFSTR("localized label");
CFStringRef kSecPropertyKeyValue = CFSTR("value");
CFStringRef kSecPropertyTypeString = CFSTR("string");
CFStringRef kSecPropertyTypeData = CFSTR("data");
CFStringRef kSecPropertyTypeNumber = CFSTR("number");
CFStringRef kSecPropertyTypeArray = CFSTR("array");
CFStringRef kSecPropertyTypeDate = CFSTR("date");
CFStringRef kSecPropertyTypeURL = CFSTR("url");
CFStringRef kSecPropertyTypeSection = CFSTR("section");
CFStringRef kSecPropertyTypeTitle = CFSTR("title");
CFStringRef kSecPropertyTypeSuccess = CFSTR("success");
CFStringRef kSecPropertyTypeWarning = CFSTR("warning");
CFStringRef kSecPropertyTypeError = CFSTR("error");
CFStringRef kSecOIDCommonName = CFSTR("2.5.4.3");
CFStringRef kSecOIDCountryName = CFSTR("2.5.4.6");
CFStringRef kSecOIDLocalityName = CFSTR("2.5.4.7");
CFStringRef kSecOIDStateProvinceName = CFSTR("2.5.4.8");
CFStringRef kSecOIDOrganizationName = CFSTR("2.5.4.10");
CFStringRef kSecOIDOrganizationalUnitName = CFSTR("2.5.4.11");
CFStringRef kSecOIDSerialNumber = CFSTR("2.5.4.5");
CFStringRef kSecOIDEmailAddress = CFSTR("1.2.840.113549.1.9.1");
CFStringRef kSecTrustEvaluationDate = CFSTR("TrustEvaluationDate");
CFStringRef kSecTrustExtendedValidation = CFSTR("TrustExtendedValidation");
CFStringRef kSecTrustOrganizationName = CFSTR("Organization");
CFStringRef kSecTrustResultValue = CFSTR("TrustResultValue");
CFStringRef kSecTrustResultDetails = CFSTR("TrustResultDetails");
CFStringRef kSecTrustRevocationChecked = CFSTR("TrustRevocationChecked");
CFStringRef kSecTrustRevocationValidUntilDate = CFSTR("TrustExpirationDate");
CFStringRef kSecTrustCertificateTransparency = CFSTR("TrustCertificateTransparency");
CFStringRef kSecTrustCertificateTransparencyWhiteList = CFSTR("TrustCertificateTransparencyWhiteList");
CFStringRef kSecTrustQCStatements = CFSTR("TrustQCStatements");
CFStringRef kSecTrustQWACValidation = CFSTR("TrustQWACValidation");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1 = CFSTR("algid:sign:RSA:message-PKCS1v15:SHA1");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA224 = CFSTR("algid:sign:RSA:message-PKCS1v15:SHA224");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256 = CFSTR("algid:sign:RSA:message-PKCS1v15:SHA256");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA384 = CFSTR("algid:sign:RSA:message-PKCS1v15:SHA384");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA512 = CFSTR("algid:sign:RSA:message-PKCS1v15:SHA512");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePSSSHA1 = CFSTR("algid:sign:RSA:message-PSS:SHA1:SHA1:20");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePSSSHA224 = CFSTR("algid:sign:RSA:message-PSS:SHA224:SHA224:24");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePSSSHA256 = CFSTR("algid:sign:RSA:message-PSS:SHA256:SHA256:32");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePSSSHA384 = CFSTR("algid:sign:RSA:message-PSS:SHA384:SHA384:48");
CFStringRef kSecKeyAlgorithmRSASignatureMessagePSSSHA512 = CFSTR("algid:sign:RSA:message-PSS:SHA512:SHA512:64");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA1 = CFSTR("algid:sign:RSA:digest-PKCS1v15:SHA1");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA224 = CFSTR("algid:sign:RSA:digest-PKCS1v15:SHA224");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256 = CFSTR("algid:sign:RSA:digest-PKCS1v15:SHA256");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA384 = CFSTR("algid:sign:RSA:digest-PKCS1v15:SHA384");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA512 = CFSTR("algid:sign:RSA:digest-PKCS1v15:SHA512");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageX962SHA1 = CFSTR("algid:sign:ECDSA:message-X962:SHA1");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageX962SHA224 = CFSTR("algid:sign:ECDSA:message-X962:SHA224");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageX962SHA256 = CFSTR("algid:sign:ECDSA:message-X962:SHA256");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageX962SHA384 = CFSTR("algid:sign:ECDSA:message-X962:SHA384");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageX962SHA512 = CFSTR("algid:sign:ECDSA:message-X962:SHA512");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962SHA1 = CFSTR("algid:sign:ECDSA:digest-X962:SHA1");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962SHA224 = CFSTR("algid:sign:ECDSA:digest-X962:SHA224");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962SHA256 = CFSTR("algid:sign:ECDSA:digest-X962:SHA256");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962SHA384 = CFSTR("algid:sign:ECDSA:digest-X962:SHA384");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962SHA512 = CFSTR("algid:sign:ECDSA:digest-X962:SHA512");
CFStringRef kSecKeyAlgorithmRSAEncryptionPKCS1 = CFSTR("algid:encrypt:RSA:PKCS1");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA1 = CFSTR("algid:encrypt:RSA:OAEP:SHA1");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA224 = CFSTR("algid:encrypt:RSA:OAEP:SHA224");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA256 = CFSTR("algid:encrypt:RSA:OAEP:SHA256");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA384 = CFSTR("algid:encrypt:RSA:OAEP:SHA384");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA512 = CFSTR("algid:encrypt:RSA:OAEP:SHA512");
CFStringRef kSecKeyAlgorithmRSASignatureRaw = CFSTR("algid:sign:RSA:raw");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw = CFSTR("algid:sign:RSA:digest-PKCS1v15");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPSSSHA1 = CFSTR("algid:sign:RSA:digest-PSS:SHA1:SHA1:20");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPSSSHA224 = CFSTR("algid:sign:RSA:digest-PSS:SHA224:SHA224:28");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPSSSHA256 = CFSTR("algid:sign:RSA:digest-PSS:SHA256:SHA256:32");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPSSSHA384 = CFSTR("algid:sign:RSA:digest-PSS:SHA384:SHA384:48");
CFStringRef kSecKeyAlgorithmRSASignatureDigestPSSSHA512 = CFSTR("algid:sign:RSA:digest-PSS:SHA512:SHA512:64");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962 = CFSTR("algid:sign:ECDSA:digest-X962");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestRFC4754 = CFSTR("algid:sign:ECDSA:digest-RFC4754");
CFStringRef kSecKeyAlgorithmECDSASignatureRFC4754 = CFSTR("algid:sign:ECDSA:RFC4754");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA1 = CFSTR("algid:sign:ECDSA:digest-RFC4754:SHA1");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA224 = CFSTR("algid:sign:ECDSA:digest-RFC4754:SHA224");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA256 = CFSTR("algid:sign:ECDSA:digest-RFC4754:SHA256");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA384 = CFSTR("algid:sign:ECDSA:digest-RFC4754:SHA384");
CFStringRef kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA512 = CFSTR("algid:sign:ECDSA:digest-RFC4754:SHA512");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA1 = CFSTR("algid:sign:ECDSA:message-RFC4754:SHA1");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA224 = CFSTR("algid:sign:ECDSA:message-RFC4754:SHA224");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA256 = CFSTR("algid:sign:ECDSA:message-RFC4754:SHA256");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA384 = CFSTR("algid:sign:ECDSA:message-RFC4754:SHA384");
CFStringRef kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA512 = CFSTR("algid:sign:ECDSA:message-RFC4754:SHA512");
CFStringRef kSecKeyAlgorithmRSAEncryptionRaw = CFSTR("algid:encrypt:RSA:raw");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA1AESGCM = CFSTR("algid:encrypt:RSA:OAEP:SHA1:AESGCM");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA224AESGCM = CFSTR("algid:encrypt:RSA:OAEP:SHA224:AESGCM");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM = CFSTR("algid:encrypt:RSA:OAEP:SHA256:AESGCM");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA384AESGCM = CFSTR("algid:encrypt:RSA:OAEP:SHA384:AESGCM");
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA512AESGCM = CFSTR("algid:encrypt:RSA:OAEP:SHA512:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardX963SHA1AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA1:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardX963SHA224AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA224:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardX963SHA256AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA256:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardX963SHA384AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA384:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardX963SHA512AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA512:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorX963SHA1AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA1:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorX963SHA224AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA224:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorX963SHA256AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA256:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorX963SHA384AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA384:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorX963SHA512AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA512:AESGCM");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA224AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA224:AESGCM-KDFIV");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA256:AESGCM-KDFIV");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA384AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA384:AESGCM-KDFIV");
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA512AESGCM = CFSTR("algid:encrypt:ECIES:ECDH:KDFX963:SHA512:AESGCM-KDFIV");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA224AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA224:AESGCM-KDFIV");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA256AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA256:AESGCM-KDFIV");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA384AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA384:AESGCM-KDFIV");
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA512AESGCM = CFSTR("algid:encrypt:ECIES:ECDHC:KDFX963:SHA512:AESGCM-KDFIV");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeStandard = CFSTR("algid:keyexchange:ECDH");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA1 = CFSTR("algid:keyexchange:ECDH:KDFX963:SHA1");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA224 = CFSTR("algid:keyexchange:ECDH:KDFX963:SHA224");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256 = CFSTR("algid:keyexchange:ECDH:KDFX963:SHA256");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA384 = CFSTR("algid:keyexchange:ECDH:KDFX963:SHA384");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA512 = CFSTR("algid:keyexchange:ECDH:KDFX963:SHA512");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeCofactor = CFSTR("algid:keyexchange:ECDHC");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA1 = CFSTR("algid:keyexchange:ECDHC:KDFX963:SHA1");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA224 = CFSTR("algid:keyexchange:ECDHC:KDFX963:SHA224");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA256 = CFSTR("algid:keyexchange:ECDHC:KDFX963:SHA256");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA384 = CFSTR("algid:keyexchange:ECDHC:KDFX963:SHA384");
CFStringRef kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA512 = CFSTR("algid:keyexchange:ECDHC:KDFX963:SHA512");
CFStringRef kSecKeyAlgorithmEd25519SignatureMessage = CFSTR("algid:sign:Ed25519:message");
CFStringRef kSecKeyAlgorithmEdDSASignatureMessage = CFSTR("algid:sign:EdDSA:message");
CFStringRef kSecKeyAlgorithmX25519KeyExchangeStandard = CFSTR("algid:keyexchange:X25519");
CFStringRef kSecKeyKeyExchangeParameterRequestedSize = CFSTR("requestedSize");
CFStringRef kSecKeyKeyExchangeParameterSharedInfo = CFSTR("sharedInfo");
CFStringRef kSecACLAuthorizationAny = CFSTR("ACLAuthorizationAny");
CFStringRef kSecACLAuthorizationLogin = CFSTR("ACLAuthorizationLogin");
CFStringRef kSecACLAuthorizationGenKey = CFSTR("ACLAuthorizationGenKey");
CFStringRef kSecACLAuthorizationDelete = CFSTR("ACLAuthorizationDelete");
CFStringRef kSecACLAuthorizationExportWrapped = CFSTR("ACLAuthorizationExportWrapped");
CFStringRef kSecACLAuthorizationExportClear = CFSTR("ACLAuthorizationExportClear");
CFStringRef kSecACLAuthorizationImportWrapped = CFSTR("ACLAuthorizationImportWrapped");
CFStringRef kSecACLAuthorizationImportClear = CFSTR("ACLAuthorizationImportClear");
CFStringRef kSecACLAuthorizationSign = CFSTR("ACLAuthorizationSign");
CFStringRef kSecACLAuthorizationEncrypt = CFSTR("ACLAuthorizationEncrypt");
CFStringRef kSecACLAuthorizationDecrypt = CFSTR("ACLAuthorizationDecrypt");
CFStringRef kSecACLAuthorizationMAC = CFSTR("ACLAuthorizationMAC");
CFStringRef kSecACLAuthorizationDerive = CFSTR("ACLAuthorizationDerive");
CFStringRef kSecACLAuthorizationKeychainCreate = CFSTR("ACLAuthorizationKeychainCreate");
CFStringRef kSecACLAuthorizationKeychainDelete = CFSTR("ACLAuthorizationKeychainDelete");
CFStringRef kSecACLAuthorizationKeychainItemRead = CFSTR("ACLAuthorizationKeychainItemRead");
CFStringRef kSecACLAuthorizationKeychainItemInsert = CFSTR("ACLAuthorizationKeychainItemInsert");
CFStringRef kSecACLAuthorizationKeychainItemModify = CFSTR("ACLAuthorizationKeychainItemModify");
CFStringRef kSecACLAuthorizationKeychainItemDelete = CFSTR("ACLAuthorizationKeychainItemDelete");
CFStringRef kSecACLAuthorizationChangeACL = CFSTR("ACLAuthorizationChangeACL");
CFStringRef kSecACLAuthorizationChangeOwner = CFSTR("ACLAuthorizationChangeOwner");
CFStringRef kSecACLAuthorizationPartitionID = CFSTR("ACLAuthorizationPartitionID");
CFStringRef kSecACLAuthorizationIntegrity = CFSTR("ACLAuthorizationIntegrity");

__attribute__((constructor)) static void sec_init_constants(void) {
    /* All kSec* CFStringRef constants are compile-time CFSTR() values above. */
}


CFDataRef SecRandomCopyData(SecRandomRef rnd, size_t count) {
    CFMutableDataRef d = CFDataCreateMutable(kCFAllocatorDefault, (CFIndex)count);
    if (!d) return NULL;
    if (count) {
        CFDataSetLength(d, (CFIndex)count);
        uint8_t *p = CFDataGetMutableBytePtr(d);
        if (!p || SecRandomCopyBytes(rnd, count, p) != 0) { CFRelease(d); return NULL; }
    }
    return d;
}
