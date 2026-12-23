/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_uttypes_test.c -- APP-SHARED-UTTYPES-1
 * Strictly macOS-clean CoreServices/LaunchServices UTType parity probe.
 * Emits deterministic CHECK <key>: <val> lines for host-vs-EdenOS diff oracle.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static bool cfstr_to_cstr(CFStringRef s, char *buf, size_t buf_sz) {
    if (s == NULL || buf == NULL || buf_sz == 0) {
        return false;
    }
    return CFStringGetCString(s, buf, (CFIndex)buf_sz, kCFStringEncodingUTF8) != false;
}

static void check_int(const char *key, int got, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

static void check_str_eq(const char *key, CFStringRef got, const char *expected) {
    char buf[256];
    g_checks++;
    if (got != NULL && cfstr_to_cstr(got, buf, sizeof(buf))) {
        printf("CHECK %s: %s\n", key, buf);
        if (strcasecmp(buf, expected) != 0) {
            fprintf(stderr, "FAIL %s: got='%s' expected='%s'\n", key, buf, expected);
            g_fails++;
        }
    } else {
        printf("CHECK %s: NULL\n", key);
        fprintf(stderr, "FAIL %s: got=NULL expected='%s'\n", key, expected);
        g_fails++;
    }
}

static void check_nonempty_str(const char *key, CFStringRef got) {
    char buf[256];
    int ok = (got != NULL && cfstr_to_cstr(got, buf, sizeof(buf)) && buf[0] != '\0') ? 1 : 0;
    check_int(key, ok, 1);
}

int main(void) {
    /* 1. Standard filename extension -> UTI */
    CFStringRef u_html =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("html"), NULL);
    CFStringRef u_png =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("png"), NULL);
    CFStringRef u_txt =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("txt"), NULL);
    CFStringRef u_json =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("json"), NULL);
    CFStringRef u_pdf =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("pdf"), NULL);

    check_str_eq("ext_html", u_html, "public.html");
    check_str_eq("ext_png", u_png, "public.png");
    check_str_eq("ext_txt", u_txt, "public.plain-text");
    check_str_eq("ext_json", u_json, "public.json");
    check_str_eq("ext_pdf", u_pdf, "com.adobe.pdf");

    /* 2. Standard MIME type -> UTI */
    CFStringRef m_html =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("text/html"), NULL);
    CFStringRef m_png =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("image/png"), NULL);
    CFStringRef m_json =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("application/json"), NULL);
    CFStringRef m_pdf =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("application/pdf"), NULL);

    check_str_eq("mime_html", m_html, "public.html");
    check_str_eq("mime_png", m_png, "public.png");
    check_str_eq("mime_json", m_json, "public.json");
    check_str_eq("mime_pdf", m_pdf, "com.adobe.pdf");

    /* 3. Reverse lookup: UTTypeCopyPreferredTagWithClass */
    CFStringRef rev_html_ext =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.html"), kUTTagClassFilenameExtension);
    CFStringRef rev_html_mime =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.html"), kUTTagClassMIMEType);
    CFStringRef rev_png_ext =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.png"), kUTTagClassFilenameExtension);
    CFStringRef rev_png_mime =
        UTTypeCopyPreferredTagWithClass(CFSTR("public.png"), kUTTagClassMIMEType);
    CFStringRef rev_pdf_ext =
        UTTypeCopyPreferredTagWithClass(CFSTR("com.adobe.pdf"), kUTTagClassFilenameExtension);

    check_str_eq("rev_html_ext", rev_html_ext, "html");
    check_str_eq("rev_html_mime", rev_html_mime, "text/html");
    check_str_eq("rev_png_ext", rev_png_ext, "png");
    check_str_eq("rev_png_mime", rev_png_mime, "image/png");
    check_str_eq("rev_pdf_ext", rev_pdf_ext, "pdf");

    /* 4. UTTypeConformsTo: self, direct, transitive, negative */
    check_int("conforms_self_html",
              UTTypeConformsTo(CFSTR("public.html"), CFSTR("public.html")) ? 1 : 0, 1);
    check_int("conforms_direct_png_image",
              UTTypeConformsTo(CFSTR("public.png"), CFSTR("public.image")) ? 1 : 0, 1);
    check_int("conforms_trans_png_data",
              UTTypeConformsTo(CFSTR("public.png"), CFSTR("public.data")) ? 1 : 0, 1);
    check_int("conforms_trans_png_item",
              UTTypeConformsTo(CFSTR("public.png"), CFSTR("public.item")) ? 1 : 0, 1);
    check_int("conforms_trans_folder_item",
              UTTypeConformsTo(CFSTR("public.folder"), CFSTR("public.item")) ? 1 : 0, 1);
    check_int("conforms_trans_csource_plaintext",
              UTTypeConformsTo(CFSTR("public.c-source"), CFSTR("public.plain-text")) ? 1 : 0, 1);
    check_int("conforms_pdf_data",
              UTTypeConformsTo(CFSTR("com.adobe.pdf"), CFSTR("public.data")) ? 1 : 0, 1);
    check_int("conforms_neg_png_text",
              UTTypeConformsTo(CFSTR("public.png"), CFSTR("public.text")) ? 1 : 0, 0);

    /* 5. UTTypeEqual: case-insensitivity and negative */
    check_int("equal_case_html", UTTypeEqual(CFSTR("public.html"), CFSTR("PUBLIC.HTML")) ? 1 : 0,
              1);
    check_int("equal_neg_html_png", UTTypeEqual(CFSTR("public.html"), CFSTR("public.png")) ? 1 : 0,
              0);

    /* 6. Dynamic UTI synthesis & round-trip for unknown extension */
    CFStringRef dyn_ext = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension,
                                                                CFSTR("edencustomext"), NULL);
    int dyn_nonnull = (dyn_ext != NULL) ? 1 : 0;
    int dyn_prefix = (dyn_ext != NULL && CFStringHasPrefix(dyn_ext, CFSTR("dyn."))) ? 1 : 0;
    int dyn_is_dyn = (dyn_ext != NULL && UTTypeIsDynamic(dyn_ext)) ? 1 : 0;
    int dyn_is_decl = (dyn_ext != NULL && UTTypeIsDeclared(dyn_ext)) ? 1 : 0;
    check_int("dyn_nonnull", dyn_nonnull, 1);
    check_int("dyn_prefix", dyn_prefix, 1);
    check_int("dyn_is_dynamic", dyn_is_dyn, 1);
    check_int("dyn_is_declared", dyn_is_decl, 0);

    if (dyn_ext != NULL) {
        check_int("dyn_conforms_self", UTTypeConformsTo(dyn_ext, dyn_ext) ? 1 : 0, 1);
        check_int("dyn_equal_self", UTTypeEqual(dyn_ext, dyn_ext) ? 1 : 0, 1);
        CFStringRef dyn_tag =
            UTTypeCopyPreferredTagWithClass(dyn_ext, kUTTagClassFilenameExtension);
        check_str_eq("dyn_roundtrip_ext", dyn_tag, "edencustomext");
        if (dyn_tag != NULL) {
            CFRelease(dyn_tag);
        }
    }

    CFStringRef dyn_data = UTTypeCreatePreferredIdentifierForTag(
        kUTTagClassFilenameExtension, CFSTR("edencustomext"), CFSTR("public.data"));
    int dyn_data_ok = (dyn_data != NULL && UTTypeIsDynamic(dyn_data)) ? 1 : 0;
    check_int("dyn_data_is_dynamic", dyn_data_ok, 1);
    if (dyn_data != NULL) {
        check_int("dyn_data_conforms_data",
                  UTTypeConformsTo(dyn_data, CFSTR("public.data")) ? 1 : 0, 1);
        CFStringRef dyn_data_tag =
            UTTypeCopyPreferredTagWithClass(dyn_data, kUTTagClassFilenameExtension);
        check_str_eq("dyn_data_roundtrip_ext", dyn_data_tag, "edencustomext");
        if (dyn_data_tag != NULL) {
            CFRelease(dyn_data_tag);
        }
        CFRelease(dyn_data);
    }

    /* 7. UTTypeCopyDescription non-empty for standard UTIs */
    CFStringRef desc_html = UTTypeCopyDescription(CFSTR("public.html"));
    CFStringRef desc_png = UTTypeCopyDescription(CFSTR("public.png"));
    CFStringRef desc_pdf = UTTypeCopyDescription(CFSTR("com.adobe.pdf"));
    check_nonempty_str("desc_html_nonempty", desc_html);
    check_nonempty_str("desc_png_nonempty", desc_png);
    check_nonempty_str("desc_pdf_nonempty", desc_pdf);

    /* 8. NULL safety (via local vars to avoid -Wnonnull on macOS SDK) */
    CFStringRef null_cf = NULL;
    check_int("null_equal", UTTypeEqual(null_cf, null_cf) ? 1 : 0, 0);
    check_int("null_conforms", UTTypeConformsTo(null_cf, CFSTR("public.data")) ? 1 : 0, 0);
    check_int("null_is_dynamic", UTTypeIsDynamic(null_cf) ? 1 : 0, 0);
    check_int("null_is_declared", UTTypeIsDeclared(null_cf) ? 1 : 0, 0);
    CFStringRef null_pref = UTTypeCreatePreferredIdentifierForTag(null_cf, CFSTR("html"), null_cf);
    check_int("null_create_pref", (null_pref == NULL) ? 1 : 0, 1);
    CFStringRef null_tag = UTTypeCopyPreferredTagWithClass(null_cf, kUTTagClassFilenameExtension);
    check_int("null_copy_tag", (null_tag == NULL) ? 1 : 0, 1);
    CFStringRef null_desc = UTTypeCopyDescription(null_cf);
    check_int("null_copy_desc", (null_desc == NULL) ? 1 : 0, 1);

    if (u_html != NULL) {
        CFRelease(u_html);
    }
    if (u_png != NULL) {
        CFRelease(u_png);
    }
    if (u_txt != NULL) {
        CFRelease(u_txt);
    }
    if (u_json != NULL) {
        CFRelease(u_json);
    }
    if (u_pdf != NULL) {
        CFRelease(u_pdf);
    }
    if (m_html != NULL) {
        CFRelease(m_html);
    }
    if (m_png != NULL) {
        CFRelease(m_png);
    }
    if (m_json != NULL) {
        CFRelease(m_json);
    }
    if (m_pdf != NULL) {
        CFRelease(m_pdf);
    }
    if (rev_html_ext != NULL) {
        CFRelease(rev_html_ext);
    }
    if (rev_html_mime != NULL) {
        CFRelease(rev_html_mime);
    }
    if (rev_png_ext != NULL) {
        CFRelease(rev_png_ext);
    }
    if (rev_png_mime != NULL) {
        CFRelease(rev_png_mime);
    }
    if (rev_pdf_ext != NULL) {
        CFRelease(rev_pdf_ext);
    }
    if (dyn_ext != NULL) {
        CFRelease(dyn_ext);
    }
    if (desc_html != NULL) {
        CFRelease(desc_html);
    }
    if (desc_png != NULL) {
        CFRelease(desc_png);
    }
    if (desc_pdf != NULL) {
        CFRelease(desc_pdf);
    }
    if (null_pref != NULL) {
        CFRelease(null_pref);
    }
    if (null_tag != NULL) {
        CFRelease(null_tag);
    }
    if (null_desc != NULL) {
        CFRelease(null_desc);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-UTTYPES-1-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
