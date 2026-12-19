/* SPDX-License-Identifier: MPL-2.0 */
/*
 * GSS.framework — Thin Apple CoreFoundation ABI helpers over upstream Heimdal
 * libgssapi (BSD-3-Clause).
 */

#include <gssapi/gssapi.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdlib.h>
#include <string.h>

/* Heimdal 7.8.0 --disable-pk-init leaves an unreachable reference in init_creds_pw.c. */
__attribute__((visibility("hidden")))
int _krb5_pk_kx_confirm(void *context, void *ctx, void *reply_key, void *as_rep) {
    (void)context; (void)ctx; (void)reply_key; (void)as_rep;
    return 0;
}

CFErrorRef GSSCreateError(gss_const_OID mech, OM_uint32 major_status, OM_uint32 minor_status) {
    OM_uint32 mctx = 0, dummy = 0;
    gss_buffer_desc buf = GSS_C_EMPTY_BUFFER;
    gss_display_status(&dummy, major_status, GSS_C_GSS_CODE, (gss_OID)(uintptr_t)mech, &mctx, &buf);
    CFStringRef desc = (buf.value && buf.length > 0)
        ? CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8 *)buf.value,
                                  (CFIndex)buf.length, kCFStringEncodingUTF8, false)
        : CFSTR("GSS error");
    gss_release_buffer(&dummy, &buf);
    CFTypeRef keys[1] = { kCFErrorLocalizedDescriptionKey };
    CFTypeRef vals[1] = { desc ? desc : CFSTR("GSS error") };
    CFDictionaryRef info = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 1,
                                              &kCFTypeDictionaryKeyCallBacks,
                                              &kCFTypeDictionaryValueCallBacks);
    CFErrorRef err = CFErrorCreate(kCFAllocatorDefault, CFSTR("org.h5l.GSS"),
                                   (CFIndex)(minor_status ? (int32_t)minor_status : (int32_t)major_status),
                                   info);
    if (info) CFRelease(info);
    if (desc) CFRelease(desc);
    return err;
}

gss_name_t GSSCreateName(CFTypeRef name, gss_const_OID name_type, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!name) {
        if (error) *error = GSSCreateError(GSS_C_NO_OID, GSS_S_BAD_NAME, 0);
        return GSS_C_NO_NAME;
    }
    gss_buffer_desc buf = GSS_C_EMPTY_BUFFER;
    char *allocated = NULL;
    if (CFGetTypeID(name) == CFStringGetTypeID()) {
        CFStringRef str = (CFStringRef)name;
        CFIndex maxLen = CFStringGetMaximumSizeForEncoding(CFStringGetLength(str), kCFStringEncodingUTF8) + 1;
        allocated = (char *)malloc((size_t)maxLen);
        if (!allocated || !CFStringGetCString(str, allocated, maxLen, kCFStringEncodingUTF8)) {
            free(allocated);
            if (error) *error = GSSCreateError(GSS_C_NO_OID, GSS_S_FAILURE, 0);
            return GSS_C_NO_NAME;
        }
        buf.value = allocated;
        buf.length = strlen(allocated);
    } else if (CFGetTypeID(name) == CFDataGetTypeID()) {
        CFDataRef data = (CFDataRef)name;
        buf.value = (void *)CFDataGetBytePtr(data);
        buf.length = (size_t)CFDataGetLength(data);
    } else {
        if (error) *error = GSSCreateError(GSS_C_NO_OID, GSS_S_BAD_NAME, 0);
        return GSS_C_NO_NAME;
    }
    OM_uint32 min_stat = 0;
    gss_name_t out = GSS_C_NO_NAME;
    OM_uint32 maj = gss_import_name(&min_stat, &buf, (gss_OID)(uintptr_t)name_type, &out);
    free(allocated);
    if (maj != GSS_S_COMPLETE) {
        if (error) *error = GSSCreateError(GSS_C_NO_OID, maj, min_stat);
        return GSS_C_NO_NAME;
    }
    return out;
}

CFStringRef GSSNameCreateDisplayString(gss_name_t name) {
    if (name == GSS_C_NO_NAME) return NULL;
    OM_uint32 min_stat = 0;
    gss_buffer_desc buf = GSS_C_EMPTY_BUFFER;
    if (gss_display_name(&min_stat, name, &buf, NULL) != GSS_S_COMPLETE || !buf.value)
        return NULL;
    CFStringRef str = CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8 *)buf.value,
                                              (CFIndex)buf.length, kCFStringEncodingUTF8, false);
    gss_release_buffer(&min_stat, &buf);
    return str;
}

gss_name_t GSSCredentialCopyName(gss_cred_id_t cred) {
    if (cred == GSS_C_NO_CREDENTIAL) return GSS_C_NO_NAME;
    OM_uint32 min_stat = 0;
    gss_name_t name = GSS_C_NO_NAME;
    if (gss_inquire_cred(&min_stat, cred, &name, NULL, NULL, NULL) != GSS_S_COMPLETE)
        return GSS_C_NO_NAME;
    return name;
}

OM_uint32 GSSCredentialGetLifetime(gss_cred_id_t cred) {
    if (cred == GSS_C_NO_CREDENTIAL) return 0;
    OM_uint32 min_stat = 0;
    OM_uint32 lifetime = 0;
    if (gss_inquire_cred(&min_stat, cred, NULL, &lifetime, NULL, NULL) != GSS_S_COMPLETE)
        return 0;
    return lifetime;
}
