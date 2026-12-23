/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Differential macOS parity test for LaunchServices UTType* APIs
 * (APP-SHARED-UTTYPE-1: firefox, vscodium, sublime-text, coteditor,
 * transmission, vlc).
 */

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *key, int got, int expect) {
    g_checks++;
    printf("CHECK %s: %d\n", key, got ? 1 : 0);
    if ((got ? 1 : 0) != (expect ? 1 : 0)) {
        fprintf(stderr, "FAIL %s: got=%d expect=%d\n", key, got ? 1 : 0, expect ? 1 : 0);
        g_fails++;
    }
}

static void check_u32(const char *key, uint32_t got, uint32_t expect) {
    g_checks++;
    printf("CHECK %s: 0x%08x\n", key, got);
    if (got != expect) {
        fprintf(stderr, "FAIL %s: got=0x%08x expect=0x%08x\n", key, got, expect);
        g_fails++;
    }
}

static void cfstr_to_buf(CFStringRef s, char *buf, size_t cap) {
    if (!s) {
        snprintf(buf, cap, "<NULL>");
        return;
    }
    if (!CFStringGetCString(s, buf, (CFIndex)cap, kCFStringEncodingUTF8)) {
        snprintf(buf, cap, "<ERR>");
    }
}

static void check_cfstr(const char *key, CFStringRef got, const char *expect) {
    char buf[256];
    cfstr_to_buf(got, buf, sizeof(buf));
    g_checks++;
    printf("CHECK %s: %s\n", key, buf);
    if (strcmp(buf, expect) != 0) {
        fprintf(stderr, "FAIL %s: got='%s' expect='%s'\n", key, buf, expect);
        g_fails++;
    }
}

static void check_cfstr_ci(const char *key, CFStringRef got, const char *expect) {
    char buf[256];
    cfstr_to_buf(got, buf, sizeof(buf));
    g_checks++;
    printf("CHECK %s: %s\n", key, buf);
    if (strcasecmp(buf, expect) != 0) {
        fprintf(stderr, "FAIL %s: got='%s' expect='%s'\n", key, buf, expect);
        g_fails++;
    }
}

static int cfarray_contains_ci(CFArrayRef arr, const char *needle) {
    if (!arr)
        return 0;
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(arr, i);
        char buf[256];
        cfstr_to_buf(s, buf, sizeof(buf));
        if (strcasecmp(buf, needle) == 0)
            return 1;
    }
    return 0;
}

static void check_ext_to_uti(const char *key, const char *ext, const char *expect_uti) {
    CFStringRef tag = CFStringCreateWithCString(kCFAllocatorDefault, ext, kCFStringEncodingUTF8);
    CFStringRef uti =
        UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, tag, NULL);
    check_cfstr_ci(key, uti, expect_uti);
    if (uti)
        CFRelease(uti);
    CFRelease(tag);
}

static void check_mime_to_uti(const char *key, const char *mime, const char *expect_uti) {
    CFStringRef tag = CFStringCreateWithCString(kCFAllocatorDefault, mime, kCFStringEncodingUTF8);
    CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, tag, NULL);
    check_cfstr_ci(key, uti, expect_uti);
    if (uti)
        CFRelease(uti);
    CFRelease(tag);
}

static void check_conforms(const char *key, const char *u1, const char *u2, int expect) {
    CFStringRef s1 = CFStringCreateWithCString(kCFAllocatorDefault, u1, kCFStringEncodingUTF8);
    CFStringRef s2 = CFStringCreateWithCString(kCFAllocatorDefault, u2, kCFStringEncodingUTF8);
    Boolean r = UTTypeConformsTo(s1, s2);
    check_bool(key, r ? 1 : 0, expect);
    CFRelease(s1);
    CFRelease(s2);
}

int main(void) {
    /* 1. Standard kUTTagClass* and kUTType* constants */
    check_cfstr("const_tag_ext", kUTTagClassFilenameExtension, "public.filename-extension");
    check_cfstr("const_tag_mime", kUTTagClassMIMEType, "public.mime-type");
    check_cfstr("const_tag_ostype", kUTTagClassOSType, "com.apple.ostype");
    check_cfstr("const_item", kUTTypeItem, "public.item");
    check_cfstr("const_content", kUTTypeContent, "public.content");
    check_cfstr("const_data", kUTTypeData, "public.data");
    check_cfstr("const_directory", kUTTypeDirectory, "public.directory");
    check_cfstr("const_folder", kUTTypeFolder, "public.folder");
    check_cfstr("const_text", kUTTypeText, "public.text");
    check_cfstr("const_plain_text", kUTTypePlainText, "public.plain-text");
    check_cfstr("const_utf8_plain_text", kUTTypeUTF8PlainText, "public.utf8-plain-text");
    check_cfstr("const_source_code", kUTTypeSourceCode, "public.source-code");
    check_cfstr("const_html", kUTTypeHTML, "public.html");
    check_cfstr("const_xml", kUTTypeXML, "public.xml");
    check_cfstr("const_json", kUTTypeJSON, "public.json");
    check_cfstr("const_pdf", kUTTypePDF, "com.adobe.pdf");
    check_cfstr("const_image", kUTTypeImage, "public.image");
    check_cfstr("const_png", kUTTypePNG, "public.png");
    check_cfstr("const_jpeg", kUTTypeJPEG, "public.jpeg");
    check_cfstr("const_gif", kUTTypeGIF, "com.compuserve.gif");
    check_cfstr("const_svg", kUTTypeScalableVectorGraphics, "public.svg-image");
    check_cfstr("const_audio", kUTTypeAudio, "public.audio");
    check_cfstr("const_movie", kUTTypeMovie, "public.movie");
    check_cfstr("const_mpeg4", kUTTypeMPEG4, "public.mpeg-4");
    check_cfstr("const_mp3", kUTTypeMP3, "public.mp3");
    check_cfstr("const_archive", kUTTypeArchive, "public.archive");
    check_cfstr("const_zip", kUTTypeZipArchive, "public.zip-archive");
    check_cfstr("const_url", kUTTypeURL, "public.url");
    check_cfstr("const_file_url", kUTTypeFileURL, "public.file-url");
    check_cfstr("const_app_bundle", kUTTypeApplicationBundle, "com.apple.application-bundle");

    /* 2. UTTypeCreatePreferredIdentifierForTag: extensions */
    check_ext_to_uti("ext_txt", "txt", "public.plain-text");
    check_ext_to_uti("ext_html", "html", "public.html");
    check_ext_to_uti("ext_json", "json", "public.json");
    check_ext_to_uti("ext_xml", "xml", "public.xml");
    check_ext_to_uti("ext_pdf", "pdf", "com.adobe.pdf");
    check_ext_to_uti("ext_png", "png", "public.png");
    check_ext_to_uti("ext_jpg", "jpg", "public.jpeg");
    check_ext_to_uti("ext_gif", "gif", "com.compuserve.gif");
    check_ext_to_uti("ext_svg", "svg", "public.svg-image");
    check_ext_to_uti("ext_mp4", "mp4", "public.mpeg-4");
    check_ext_to_uti("ext_mp3", "mp3", "public.mp3");
    check_ext_to_uti("ext_zip", "zip", "public.zip-archive");
    check_ext_to_uti("ext_c", "c", "public.c-source");
    check_ext_to_uti("ext_h", "h", "public.c-header");
    check_ext_to_uti("ext_py", "py", "public.python-script");
    check_ext_to_uti("ext_sh", "sh", "public.shell-script");

    /* Markdown: check non-NULL and conforms to public.plain-text */
    {
        CFStringRef md_uti =
            UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR("md"), NULL);
        check_bool("ext_md_nonnull", md_uti != NULL, 1);
        check_bool("ext_md_conforms_plain_text",
                   md_uti && UTTypeConformsTo(md_uti, kUTTypePlainText), 1);
        if (md_uti)
            CFRelease(md_uti);
    }

    /* Case-insensitivity */
    check_ext_to_uti("ext_TXT_ci", "TXT", "public.plain-text");
    check_ext_to_uti("ext_Html_ci", "Html", "public.html");
    check_ext_to_uti("ext_PNG_ci", "PNG", "public.png");

    /* 3. UTTypeCreatePreferredIdentifierForTag: MIME types */
    check_mime_to_uti("mime_plain", "text/plain", "public.plain-text");
    check_mime_to_uti("mime_html", "text/html", "public.html");
    check_mime_to_uti("mime_json", "application/json", "public.json");
    check_mime_to_uti("mime_xml", "application/xml", "public.xml");
    check_mime_to_uti("mime_pdf", "application/pdf", "com.adobe.pdf");
    check_mime_to_uti("mime_png", "image/png", "public.png");
    check_mime_to_uti("mime_jpeg", "image/jpeg", "public.jpeg");
    check_mime_to_uti("mime_gif", "image/gif", "com.compuserve.gif");
    check_mime_to_uti("mime_svg", "image/svg+xml", "public.svg-image");
    check_mime_to_uti("mime_mp4", "video/mp4", "public.mpeg-4");
    check_mime_to_uti("mime_mp3", "audio/mpeg", "public.mp3");
    check_mime_to_uti("mime_zip", "application/zip", "public.zip-archive");
    check_mime_to_uti("mime_ci", "Application/PDF", "com.adobe.pdf");

    /* 4. inConformingToUTI filtering */
    {
        CFStringRef u_match = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension,
                                                                    CFSTR("txt"), kUTTypeText);
        check_cfstr_ci("conform_filter_txt_text", u_match, "public.plain-text");
        if (u_match)
            CFRelease(u_match);

        CFStringRef u_nomatch = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension,
                                                                      CFSTR("txt"), kUTTypeImage);
        check_bool("conform_filter_txt_image_is_dyn", u_nomatch && UTTypeIsDynamic(u_nomatch), 1);
        check_bool("conform_filter_txt_image_conforms_image",
                   u_nomatch && UTTypeConformsTo(u_nomatch, kUTTypeImage), 1);
        if (u_nomatch)
            CFRelease(u_nomatch);
    }

    /* 5. Dynamic dyn.* UTI creation & round-trip (unknown ext + unknown MIME) */
    {
        CFStringRef dyn_ext = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension,
                                                                    CFSTR("edenz99test"), NULL);
        char dbuf[256];
        cfstr_to_buf(dyn_ext, dbuf, sizeof(dbuf));
        check_bool("dyn_ext_nonnull", dyn_ext != NULL, 1);
        check_bool("dyn_ext_prefix", strncmp(dbuf, "dyn.", 4) == 0, 1);
        check_bool("dyn_ext_is_dynamic", dyn_ext && UTTypeIsDynamic(dyn_ext), 1);
        check_bool("dyn_ext_is_declared", dyn_ext && UTTypeIsDeclared(dyn_ext), 0);

        CFStringRef rt_ext =
            dyn_ext ? UTTypeCopyPreferredTagWithClass(dyn_ext, kUTTagClassFilenameExtension) : NULL;
        check_cfstr_ci("dyn_ext_roundtrip_pref", rt_ext, "edenz99test");
        if (rt_ext)
            CFRelease(rt_ext);

        CFArrayRef rt_all =
            dyn_ext ? UTTypeCopyAllTagsWithClass(dyn_ext, kUTTagClassFilenameExtension) : NULL;
        check_bool("dyn_ext_roundtrip_all", cfarray_contains_ci(rt_all, "edenz99test"), 1);
        if (rt_all)
            CFRelease(rt_all);

        CFStringRef rt_mime =
            dyn_ext ? UTTypeCopyPreferredTagWithClass(dyn_ext, kUTTagClassMIMEType) : NULL;
        check_bool("dyn_ext_wrong_class_null", rt_mime == NULL, 1);
        if (rt_mime)
            CFRelease(rt_mime);

        if (dyn_ext)
            CFRelease(dyn_ext);

        /* Dynamic UTI with explicit inConformingToUTI */
        CFStringRef dyn_conf = UTTypeCreatePreferredIdentifierForTag(
            kUTTagClassFilenameExtension, CFSTR("edenz99data"), kUTTypeData);
        check_bool("dyn_conf_is_dynamic", dyn_conf && UTTypeIsDynamic(dyn_conf), 1);
        check_bool("dyn_conf_conforms_data", dyn_conf && UTTypeConformsTo(dyn_conf, kUTTypeData),
                   1);
        check_bool("dyn_conf_conforms_item", dyn_conf && UTTypeConformsTo(dyn_conf, kUTTypeItem),
                   1);
        check_bool("dyn_conf_not_image", dyn_conf && UTTypeConformsTo(dyn_conf, kUTTypeImage), 0);
        CFStringRef rt_conf =
            dyn_conf ? UTTypeCopyPreferredTagWithClass(dyn_conf, kUTTagClassFilenameExtension)
                     : NULL;
        check_cfstr_ci("dyn_conf_roundtrip_ext", rt_conf, "edenz99data");
        if (rt_conf)
            CFRelease(rt_conf);
        if (dyn_conf)
            CFRelease(dyn_conf);

        /* Dynamic UTI from unknown MIME */
        CFStringRef dyn_mime = UTTypeCreatePreferredIdentifierForTag(
            kUTTagClassMIMEType, CFSTR("application/x-eden-z99-test"), NULL);
        check_bool("dyn_mime_is_dynamic", dyn_mime && UTTypeIsDynamic(dyn_mime), 1);
        CFStringRef rt_m =
            dyn_mime ? UTTypeCopyPreferredTagWithClass(dyn_mime, kUTTagClassMIMEType) : NULL;
        check_cfstr_ci("dyn_mime_roundtrip", rt_m, "application/x-eden-z99-test");
        if (rt_m)
            CFRelease(rt_m);
        if (dyn_mime)
            CFRelease(dyn_mime);
    }

    /* 6. UTTypeCopyPreferredTagWithClass, UTTypeCopyAllTagsWithClass, UTTypeCreateAllIdentifiersForTag */
    {
        CFStringRef p_ext =
            UTTypeCopyPreferredTagWithClass(kUTTypePNG, kUTTagClassFilenameExtension);
        check_cfstr_ci("pref_tag_png_ext", p_ext, "png");
        if (p_ext)
            CFRelease(p_ext);

        CFStringRef p_mime = UTTypeCopyPreferredTagWithClass(kUTTypePNG, kUTTagClassMIMEType);
        check_cfstr_ci("pref_tag_png_mime", p_mime, "image/png");
        if (p_mime)
            CFRelease(p_mime);

        CFArrayRef jpeg_exts =
            UTTypeCopyAllTagsWithClass(kUTTypeJPEG, kUTTagClassFilenameExtension);
        check_bool("all_tags_jpeg_has_jpg", cfarray_contains_ci(jpeg_exts, "jpg"), 1);
        check_bool("all_tags_jpeg_has_jpeg", cfarray_contains_ci(jpeg_exts, "jpeg"), 1);
        if (jpeg_exts)
            CFRelease(jpeg_exts);

        CFArrayRef html_exts =
            UTTypeCopyAllTagsWithClass(kUTTypeHTML, kUTTagClassFilenameExtension);
        check_bool("all_tags_html_has_html", cfarray_contains_ci(html_exts, "html"), 1);
        check_bool("all_tags_html_has_htm", cfarray_contains_ci(html_exts, "htm"), 1);
        if (html_exts)
            CFRelease(html_exts);

        CFArrayRef ids_txt =
            UTTypeCreateAllIdentifiersForTag(kUTTagClassFilenameExtension, CFSTR("txt"), NULL);
        check_bool("all_ids_txt_has_plain", cfarray_contains_ci(ids_txt, "public.plain-text"), 1);
        if (ids_txt)
            CFRelease(ids_txt);

        CFArrayRef ids_unk = UTTypeCreateAllIdentifiersForTag(kUTTagClassFilenameExtension,
                                                              CFSTR("edenz99test"), NULL);
        check_bool("all_ids_unk_count_1", ids_unk && CFArrayGetCount(ids_unk) == 1, 1);
        if (ids_unk && CFArrayGetCount(ids_unk) > 0) {
            CFStringRef first = (CFStringRef)CFArrayGetValueAtIndex(ids_unk, 0);
            check_bool("all_ids_unk_is_dyn", UTTypeIsDynamic(first), 1);
        } else {
            check_bool("all_ids_unk_is_dyn", 0, 1);
        }
        if (ids_unk)
            CFRelease(ids_unk);
    }

    /* 7. UTTypeEqual & UTTypeConformsTo transitive graph */
    {
        CFStringRef nil_str = NULL;
        check_bool("eq_same", UTTypeEqual(kUTTypePlainText, CFSTR("public.plain-text")), 1);
        check_bool("eq_ci", UTTypeEqual(kUTTypePlainText, CFSTR("PUBLIC.PLAIN-TEXT")), 1);
        check_bool("eq_diff", UTTypeEqual(kUTTypePlainText, kUTTypeHTML), 0);
        check_bool("eq_null", UTTypeEqual(nil_str, kUTTypePlainText), 0);
    }

    check_conforms("conf_utf8_plain", "public.utf8-plain-text", "public.plain-text", 1);
    check_conforms("conf_utf8_text", "public.utf8-plain-text", "public.text", 1);
    check_conforms("conf_utf8_data", "public.utf8-plain-text", "public.data", 1);
    check_conforms("conf_utf8_content", "public.utf8-plain-text", "public.content", 1);
    check_conforms("conf_utf8_item", "public.utf8-plain-text", "public.item", 1);

    check_conforms("conf_folder_dir", "public.folder", "public.directory", 1);
    check_conforms("conf_folder_item", "public.folder", "public.item", 1);
    check_conforms("conf_folder_not_data", "public.folder", "public.data", 0);
    check_conforms("conf_dir_not_data", "public.directory", "public.data", 0);

    check_conforms("conf_pdf_data", "com.adobe.pdf", "public.data", 1);
    check_conforms("conf_pdf_content", "com.adobe.pdf", "public.content", 1);
    check_conforms("conf_pdf_item", "com.adobe.pdf", "public.item", 1);
    check_conforms("conf_pdf_not_image", "com.adobe.pdf", "public.image", 0);

    check_conforms("conf_mp4_movie", "public.mpeg-4", "public.movie", 1);
    check_conforms("conf_mp4_av", "public.mpeg-4", "public.audiovisual-content", 1);
    check_conforms("conf_mp4_data", "public.mpeg-4", "public.data", 1);
    check_conforms("conf_mp3_audio", "public.mp3", "public.audio", 1);
    check_conforms("conf_mp3_av", "public.mp3", "public.audiovisual-content", 1);

    check_conforms("conf_c_source_code", "public.c-source", "public.source-code", 1);
    check_conforms("conf_c_plain_text", "public.c-source", "public.plain-text", 1);
    check_conforms("conf_py_source_code", "public.python-script", "public.source-code", 1);
    check_conforms("conf_sh_source_code", "public.shell-script", "public.source-code", 1);
    check_conforms("conf_json_text", "public.json", "public.text", 1);
    check_conforms("conf_xml_text", "public.xml", "public.text", 1);
    check_conforms("conf_zip_archive", "public.zip-archive", "public.archive", 1);
    check_conforms("conf_zip_data", "public.zip-archive", "public.data", 1);

    /* Unknown UTI must NOT conform to public.data or public.item */
    check_conforms("conf_unk_self", "com.eden.nonexistent.uti.xyz", "com.eden.nonexistent.uti.xyz",
                   1);
    check_conforms("conf_unk_not_data", "com.eden.nonexistent.uti.xyz", "public.data", 0);
    check_conforms("conf_unk_not_item", "com.eden.nonexistent.uti.xyz", "public.item", 0);
    check_conforms("conf_unk_not_content", "com.eden.nonexistent.uti.xyz", "public.content", 0);

    /* 8. UTTypeIsDynamic / UTTypeIsDeclared / UTTypeCopyDescription */
    check_bool("decl_plain_is_dyn", UTTypeIsDynamic(kUTTypePlainText), 0);
    check_bool("decl_plain_is_decl", UTTypeIsDeclared(kUTTypePlainText), 1);
    check_bool("decl_pdf_is_decl", UTTypeIsDeclared(kUTTypePDF), 1);
    check_bool("decl_unk_is_dyn", UTTypeIsDynamic(CFSTR("com.eden.nonexistent.uti.xyz")), 0);
    check_bool("decl_unk_is_decl", UTTypeIsDeclared(CFSTR("com.eden.nonexistent.uti.xyz")), 0);

    {
        CFStringRef desc = UTTypeCopyDescription(kUTTypePlainText);
        check_bool("desc_plain_nonempty", desc && CFStringGetLength(desc) > 0, 1);
        if (desc)
            CFRelease(desc);

        CFStringRef desc_unk = UTTypeCopyDescription(CFSTR("com.eden.nonexistent.uti.xyz"));
        check_bool("desc_unk_null", desc_unk == NULL, 1);
        if (desc_unk)
            CFRelease(desc_unk);
    }

    /* 9. UTCreateStringForOSType / UTGetOSTypeFromString */
    {
        CFStringRef s_text = UTCreateStringForOSType(0x54455854u); /* 'TEXT' */
        check_cfstr("ostype_to_str_TEXT", s_text, "TEXT");
        check_u32("str_to_ostype_TEXT", UTGetOSTypeFromString(s_text), 0x54455854u);
        if (s_text)
            CFRelease(s_text);

        CFStringRef s_appl = UTCreateStringForOSType(0x4150504Cu); /* 'APPL' */
        check_cfstr("ostype_to_str_APPL", s_appl, "APPL");
        check_u32("str_to_ostype_APPL", UTGetOSTypeFromString(s_appl), 0x4150504Cu);
        if (s_appl)
            CFRelease(s_appl);

        check_u32("str_to_ostype_empty", UTGetOSTypeFromString(CFSTR("")), 0);
        check_u32("str_to_ostype_long", UTGetOSTypeFromString(CFSTR("ABCDE")), 0x41424344u);
    }

    /* 10. NULL / empty-string edge cases */
    {
        CFStringRef nil_str = NULL;
        check_bool("edge_null_tag",
                   UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, nil_str,
                                                         NULL) == NULL,
                   1);
        check_bool("edge_null_cls",
                   UTTypeCreatePreferredIdentifierForTag(nil_str, CFSTR("txt"), NULL) == NULL, 1);
        CFStringRef empty_uti =
            UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, CFSTR(""), NULL);
        check_bool("edge_empty_tag_is_dyn", empty_uti && UTTypeIsDynamic(empty_uti), 1);
        if (empty_uti)
            CFRelease(empty_uti);
        check_bool("edge_copy_tag_null",
                   UTTypeCopyPreferredTagWithClass(nil_str, kUTTagClassFilenameExtension) == NULL,
                   1);
        check_bool("edge_all_tags_null",
                   UTTypeCopyAllTagsWithClass(nil_str, kUTTagClassFilenameExtension) == NULL, 1);
        check_bool("edge_conforms_null", UTTypeConformsTo(nil_str, kUTTypeItem), 0);
        check_bool("edge_is_dyn_null", UTTypeIsDynamic(nil_str), 0);
        check_bool("edge_is_decl_null", UTTypeIsDeclared(nil_str), 0);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-UTTYPE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}

#pragma clang diagnostic pop
