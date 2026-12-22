/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Host-first differential parity test for QuickLook.framework (APP-MACVIM-QL).
 * Verifies exact macOS kQL* CFString constants, CFTypeID registration,
 * NULL-safe accessors, and dynamic symbol binding for all required APIs.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <QuickLook/QuickLook.h>
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, CFStringRef actual, const char *expected) {
    char buf[256];
    Boolean ok = false;

    g_checks++;
    memset(buf, 0, sizeof(buf));
    if (actual != NULL &&
        CFStringGetCString(actual, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8)) {
        ok = (strcmp(buf, expected) == 0);
    } else {
        snprintf(buf, sizeof(buf), "<null>");
    }

    printf("CHECK %s: %s\n", key, buf);
    if (!ok) {
        fprintf(stderr, "FAIL %s: expected='%s' got='%s'\n", key, expected, buf);
        g_fails++;
    }
}

static void check_int(const char *key, int actual, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", key, actual);
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: expected=%d got=%d\n", key, expected, actual);
        g_fails++;
    }
}

int main(void) {
    /* 8 required constants for macvim + transmission */
    check_str("const_preview_width", kQLPreviewPropertyWidthKey, "Width");
    check_str("const_preview_height", kQLPreviewPropertyHeightKey, "Height");
    check_str("const_preview_string_encoding", kQLPreviewPropertyStringEncodingKey,
              "StringEncoding");
    check_str("const_preview_mime_type", kQLPreviewPropertyMIMETypeKey, "MimeType");
    check_str("const_preview_text_encoding", kQLPreviewPropertyTextEncodingNameKey, "TextEncoding");
    check_str("const_preview_attachment_data", kQLPreviewPropertyAttachmentDataKey,
              "AttachmentData");
    check_str("const_preview_attachments", kQLPreviewPropertyAttachmentsKey, "Attachments");
    check_str("const_thumb_extension", kQLThumbnailPropertyExtensionKey, "Extension");

    /* Additional canonical QLGenerator.h constants */
    check_str("const_preview_display_name", kQLPreviewPropertyDisplayNameKey, "DisplayName");
    check_str("const_preview_base_bundle_path", kQLPreviewPropertyBaseBundlePathKey,
              "BaseBundlePath");
    check_str("const_preview_pdf_style", kQLPreviewPropertyPDFStyleKey, "PDFStyle");
    check_str("const_preview_option_cursor", kQLPreviewOptionCursorKey, "Cursor");
    check_str("const_preview_prop_cursor", kQLPreviewPropertyCursorKey, "Cursor");
    check_str("const_preview_cid_scheme", kQLPreviewContentIDScheme, "cid");
    check_str("const_thumb_badge", kQLThumbnailPropertyBadgeImageKey, "Badge");
    check_str("const_thumb_base_bundle_path", kQLThumbnailPropertyBaseBundlePathKey,
              "BaseBundlePath");

    /* CFRuntime TypeID registration & descriptions */
    CFTypeID preview_tid1 = QLPreviewRequestGetTypeID();
    CFTypeID preview_tid2 = QLPreviewRequestGetTypeID();
    CFTypeID thumb_tid1 = QLThumbnailRequestGetTypeID();
    CFTypeID thumb_tid2 = QLThumbnailRequestGetTypeID();

    check_int("preview_tid_nonzero", preview_tid1 != 0 ? 1 : 0, 1);
    check_int("preview_tid_stable", preview_tid1 == preview_tid2 ? 1 : 0, 1);
    check_int("thumb_tid_nonzero", thumb_tid1 != 0 ? 1 : 0, 1);
    check_int("thumb_tid_stable", thumb_tid1 == thumb_tid2 ? 1 : 0, 1);
    check_int("tids_distinct", preview_tid1 != thumb_tid1 ? 1 : 0, 1);

    CFStringRef preview_desc = CFCopyTypeIDDescription(preview_tid1);
    CFStringRef thumb_desc = CFCopyTypeIDDescription(thumb_tid1);
    check_str("preview_type_desc", preview_desc, "QLPreviewRequest");
    check_str("thumb_type_desc", thumb_desc, "QLThumbnailRequest");
    if (preview_desc != NULL) {
        CFRelease(preview_desc);
    }
    if (thumb_desc != NULL) {
        CFRelease(thumb_desc);
    }

    /* NULL-safe cancellation and accessor checks */
    check_int("preview_is_cancelled_null", QLPreviewRequestIsCancelled(NULL) ? 1 : 0, 0);
    check_int("thumb_is_cancelled_null", QLThumbnailRequestIsCancelled(NULL) ? 1 : 0, 0);
    check_int("preview_copy_url_null", QLPreviewRequestCopyURL(NULL) == NULL ? 1 : 0, 1);
    check_int("preview_copy_options_null", QLPreviewRequestCopyOptions(NULL) == NULL ? 1 : 0, 1);
    check_int("preview_copy_uti_null", QLPreviewRequestCopyContentUTI(NULL) == NULL ? 1 : 0, 1);
    check_int("preview_get_bundle_null", QLPreviewRequestGetGeneratorBundle(NULL) == NULL ? 1 : 0,
              1);
    check_int("preview_get_docobj_null", QLPreviewRequestGetDocumentObject(NULL) == NULL ? 1 : 0,
              1);
    check_int("thumb_copy_url_null", QLThumbnailRequestCopyURL(NULL) == NULL ? 1 : 0, 1);
    check_int("thumb_copy_options_null", QLThumbnailRequestCopyOptions(NULL) == NULL ? 1 : 0, 1);
    check_int("thumb_copy_uti_null", QLThumbnailRequestCopyContentUTI(NULL) == NULL ? 1 : 0, 1);
    check_int("thumb_get_bundle_null", QLThumbnailRequestGetGeneratorBundle(NULL) == NULL ? 1 : 0,
              1);
    check_int("thumb_get_docobj_null", QLThumbnailRequestGetDocumentObject(NULL) == NULL ? 1 : 0,
              1);

    /* Dynamic symbol binding checks for setters & size accessor */
    void (*volatile fn_set_data)(QLPreviewRequestRef, CFDataRef, CFStringRef, CFDictionaryRef) =
        QLPreviewRequestSetDataRepresentation;
    void (*volatile fn_set_url)(QLPreviewRequestRef, CFURLRef, CFStringRef, CFDictionaryRef) =
        QLPreviewRequestSetURLRepresentation;
    void (*volatile fn_thumb_set_url)(QLThumbnailRequestRef, CFURLRef, CFStringRef, CFDictionaryRef,
                                      CFDictionaryRef) =
        QLThumbnailRequestSetThumbnailWithURLRepresentation;
    void (*volatile fn_thumb_set_data)(QLThumbnailRequestRef, CFDataRef, CFStringRef,
                                       CFDictionaryRef, CFDictionaryRef) =
        QLThumbnailRequestSetThumbnailWithDataRepresentation;
    CGSize (*volatile fn_thumb_max_size)(QLThumbnailRequestRef) = QLThumbnailRequestGetMaximumSize;

    check_int("sym_preview_set_data", fn_set_data != NULL ? 1 : 0, 1);
    check_int("sym_preview_set_url", fn_set_url != NULL ? 1 : 0, 1);
    check_int("sym_thumb_set_url", fn_thumb_set_url != NULL ? 1 : 0, 1);
    check_int("sym_thumb_set_data", fn_thumb_set_data != NULL ? 1 : 0, 1);
    check_int("sym_thumb_max_size", fn_thumb_max_size != NULL ? 1 : 0, 1);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-MACVIM-QL-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}

#pragma clang diagnostic pop
