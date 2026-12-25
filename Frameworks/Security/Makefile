MK_WERROR = no

FRAMEWORK = Security
FMWK_VERSION = A
VERSION = 61901.80.25

HEADERS = eden/Security.h
SRCS = eden/SecEdenTrust.c eden/SecEdenX509.c eden/SecEdenCertExt.c eden/SecEdenPolicyConsts.c eden/SecEdenRSA.c eden/SecEdenEC.c eden/SecEdenKeys.c eden/SecEdenKeychain.c eden/SecEdenStore.c eden/SecEdenSqlite.c eden/SecEdenTLS.c eden/SecEdenCode.c eden/SecEdenAuthorization.c eden/SecEdenCMS.c eden/SecEdenCmsApi.c eden/SecEdenCertFind.c eden/SecEdenTransform.c eden/SecEdenTransformKinds.c eden/SecEdenTransformCrypto.c eden/SecEdenCssm.c eden/SecEdenConstants.c eden/SecEdenStubs.c eden/SecEdenOIDs.c eden/SecEdenAsn1.c eden/SecEdenImportExport.c eden/SecEdenB66Data.c eden/SecEdenB68Policy.c eden/SecEdenB70Asn1.c eden/SecEdenB71Signer.c eden/SecEdenB73Protocol.c eden/SecEdenB75Session.c eden/SecEdenB80Framework.c eden/SecEdenB83Cert.c

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS = -O2 -fblocks -I${.CURDIR:H}/CoreFoundation \
	-I${.CURDIR}/../../Services/securityd \
	-I${.CURDIR}/../../contrib/sqlite3 \
	-I${SYSROOT_DIR}/usr/include \
	-DSQLITE_THREADSAFE=1 -DUSE_PREAD=1 -DHAVE_USLEEP=1
LDFLAGS = -Wl,-current_version,61901.80.25 -Wl,-compatibility_version,1.0.0 \
	-L${SYSROOT_DIR}/usr/lib -lssl -lcrypto \
	-framework CoreFoundation -lSystem -lz

_copy_headers: ${.CURDIR}/eden/Security.h

SECURITY_SUBHEADERS = SecureTransport.h SecTrust.h SecPolicy.h SecBase.h \
	SecCertificate.h SecKey.h SecRandom.h SecItem.h SecCode.h

fmwk-install-hook:
.for h in ${SECURITY_SUBHEADERS}
	printf '#include <Security/Security.h>\n' > ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/${h}
.endfor
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks/
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "Security" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
	if [ "$$_sdk_ok" = "1" ]; then \
		mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
		cp -Rf "${.OBJDIR}/${FRAMEWORK}.framework" "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
	fi

.include <rvn.framework.mk>
