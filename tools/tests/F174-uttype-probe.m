/* SPDX-License-Identifier: MPL-2.0 */
/*
 * F174-uttype-probe.m — host-vs-guest differential probe for
 * UniformTypeIdentifiers.framework (UTType).
 *
 * Prints one stable line per check. Run on the macOS host first (twice, the
 * outputs must match) and then in the guest; the guest output must match the
 * host output line for line.
 */

#import <Foundation/Foundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

static NSString *s(NSString *v) {
    return v ? v : @"-";
}

static void dump_type(const char *label, UTType *t) {
    if (!t) {
        printf("%s nil\n", label);
        return;
    }
    printf("%s id=%s ext=%s mime=%s dyn=%d decl=%d pub=%d\n",
           label,
           [t.identifier UTF8String],
           [s(t.preferredFilenameExtension) UTF8String],
           [s(t.preferredMIMEType) UTF8String],
           t.dynamic ? 1 : 0,
           t.declared ? 1 : 0,
           t.publicType ? 1 : 0);
}

static void dump_tag_query(const char *label, NSString *tag, NSString *cls) {
    UTType *t = [UTType typeWithTag:tag tagClass:cls conformingToType:nil];
    char buf[256];
    snprintf(buf, sizeof(buf), "%s tag=%s", label, [tag UTF8String]);
    dump_type(buf, t);
}

static void dump_ext(const char *label, NSString *ext) {
    UTType *t = [UTType typeWithFilenameExtension:ext];
    char buf[256];
    snprintf(buf, sizeof(buf), "%s ext=%s", label, [ext UTF8String]);
    dump_type(buf, t);
}

static void dump_mime(const char *label, NSString *mime) {
    UTType *t = [UTType typeWithMIMEType:mime];
    char buf[256];
    snprintf(buf, sizeof(buf), "%s mime=%s", label, [mime UTF8String]);
    dump_type(buf, t);
}

static void dump_id(const char *label, NSString *ident) {
    UTType *t = [UTType typeWithIdentifier:ident];
    char buf[256];
    snprintf(buf, sizeof(buf), "%s id=%s", label, [ident UTF8String]);
    dump_type(buf, t);
}

static void dump_conforms(const char *label, UTType *a, UTType *b) {
    printf("%s %s->%s conforms=%d super=%d sub=%d\n",
           label,
           [a.identifier UTF8String], [b.identifier UTF8String],
           [a conformsToType:b] ? 1 : 0,
           [a isSupertypeOfType:b] ? 1 : 0,
           [a isSubtypeOfType:b] ? 1 : 0);
}

int main(void) {
    @autoreleasepool {
        printf("BEGIN F174 UTType probe\n");

        dump_type("C Item", UTTypeItem);
        dump_type("C Content", UTTypeContent);
        dump_type("C CompositeContent", UTTypeCompositeContent);
        dump_type("C Data", UTTypeData);
        dump_type("C Directory", UTTypeDirectory);
        dump_type("C Resolvable", UTTypeResolvable);
        dump_type("C SymbolicLink", UTTypeSymbolicLink);
        dump_type("C Executable", UTTypeExecutable);
        dump_type("C URL", UTTypeURL);
        dump_type("C FileURL", UTTypeFileURL);
        dump_type("C Text", UTTypeText);
        dump_type("C PlainText", UTTypePlainText);
        dump_type("C UTF8PlainText", UTTypeUTF8PlainText);
        dump_type("C UTF16ExternalPlainText", UTTypeUTF16ExternalPlainText);
        dump_type("C UTF16PlainText", UTTypeUTF16PlainText);
        dump_type("C RTF", UTTypeRTF);
        dump_type("C HTML", UTTypeHTML);
        dump_type("C XML", UTTypeXML);
        dump_type("C YAML", UTTypeYAML);
        dump_type("C SourceCode", UTTypeSourceCode);
        dump_type("C CSource", UTTypeCSource);
        dump_type("C ObjectiveCSource", UTTypeObjectiveCSource);
        dump_type("C SwiftSource", UTTypeSwiftSource);
        dump_type("C CPlusPlusSource", UTTypeCPlusPlusSource);
        dump_type("C CHeader", UTTypeCHeader);
        dump_type("C CPlusPlusHeader", UTTypeCPlusPlusHeader);
        dump_type("C Script", UTTypeScript);
        dump_type("C ShellScript", UTTypeShellScript);
        dump_type("C JavaScript", UTTypeJavaScript);
        dump_type("C JSON", UTTypeJSON);
        dump_type("C PropertyList", UTTypePropertyList);
        dump_type("C XMLPropertyList", UTTypeXMLPropertyList);
        dump_type("C BinaryPropertyList", UTTypeBinaryPropertyList);
        dump_type("C PDF", UTTypePDF);
        dump_type("C Image", UTTypeImage);
        dump_type("C JPEG", UTTypeJPEG);
        dump_type("C TIFF", UTTypeTIFF);
        dump_type("C GIF", UTTypeGIF);
        dump_type("C PNG", UTTypePNG);
        dump_type("C SVG", UTTypeSVG);
        dump_type("C ICNS", UTTypeICNS);
        dump_type("C Movie", UTTypeMovie);
        dump_type("C Video", UTTypeVideo);
        dump_type("C Audio", UTTypeAudio);
        dump_type("C QuickTimeMovie", UTTypeQuickTimeMovie);
        dump_type("C MPEG4Movie", UTTypeMPEG4Movie);
        dump_type("C MP3", UTTypeMP3);
        dump_type("C WAV", UTTypeWAV);
        dump_type("C Archive", UTTypeArchive);
        dump_type("C ZIP", UTTypeZIP);
        dump_type("C GZIP", UTTypeGZIP);
        dump_type("C TarArchive", UTTypeTarArchive);
        dump_type("C AppleArchive", UTTypeAppleArchive);
        dump_type("C Application", UTTypeApplication);
        dump_type("C ApplicationBundle", UTTypeApplicationBundle);
        dump_type("C Framework", UTTypeFramework);
        dump_type("C Bundle", UTTypeBundle);
        dump_type("C Package", UTTypePackage);
        dump_type("C Folder", UTTypeFolder);
        printf("TAGCLASS ext=%s mime=%s\n",
               [UTTagClassFilenameExtension UTF8String],
               [UTTagClassMIMEType UTF8String]);

        dump_id("Q id png", @"public.png");
        dump_id("Q id text", @"public.text");
        dump_id("Q id plain", @"public.plain-text");
        dump_id("Q id pdf", @"com.adobe.pdf");
        dump_id("Q id jpeg", @"public.jpeg");
        dump_id("Q id unknown", @"com.example.f174-nonexistent");
        dump_id("Q id empty", @"");

        dump_ext("Q ext png", @"png");
        dump_ext("Q ext txt", @"txt");
        dump_ext("Q ext pdf", @"pdf");
        dump_ext("Q ext jpg", @"jpg");
        dump_ext("Q ext jpeg", @"jpeg");
        dump_ext("Q ext html", @"html");
        dump_ext("Q ext json", @"json");
        dump_ext("Q ext mp3", @"mp3");
        dump_ext("Q ext mp4", @"mp4");
        dump_ext("Q ext zip", @"zip");
        dump_ext("Q ext unknown", @"f174xyz");
        dump_ext("Q ext empty", @"");

        dump_mime("Q mime png", @"image/png");
        dump_mime("Q mime text", @"text/plain");
        dump_mime("Q mime pdf", @"application/pdf");
        dump_mime("Q mime json", @"application/json");
        dump_mime("Q mime unknown", @"application/x-f174");
        dump_mime("Q mime empty", @"");

        dump_tag_query("Q tag ext", @"png", UTTagClassFilenameExtension);
        dump_tag_query("Q tag mime", @"image/png", UTTagClassMIMEType);

        {
            NSArray<UTType *> *all = [UTType typesWithTag:@"png"
                                                tagClass:UTTagClassFilenameExtension
                                        conformingToType:nil];
            BOOL has = NO;
            for (UTType *t in all) if ([t.identifier isEqualToString:@"public.png"]) has = YES;
            printf("Q typesWithTag png has-public.png=%d primary=%s\n", has ? 1 : 0,
                   all.count ? [all.firstObject.identifier UTF8String] : "-");
        }
        {
            UTType *t = [UTType typeWithFilenameExtension:@"png"
                                          conformingToType:UTTypeImage];
            dump_type("Q ext png conform image", t);
        }
        {
            UTType *t = [UTType typeWithFilenameExtension:@"txt"
                                          conformingToType:UTTypeImage];
            dump_type("Q ext txt conform image", t);
        }

        dump_conforms("X png-image", UTTypePNG, UTTypeImage);
        dump_conforms("X png-text", UTTypePNG, UTTypeText);
        dump_conforms("X png-data", UTTypePNG, UTTypeData);
        dump_conforms("X jpeg-image", UTTypeJPEG, UTTypeImage);
        dump_conforms("X plain-text", UTTypePlainText, UTTypeText);
        dump_conforms("X text-data", UTTypeText, UTTypeData);
        dump_conforms("X pdf-data", UTTypePDF, UTTypeData);
        dump_conforms("X png-png", UTTypePNG, UTTypePNG);
        dump_conforms("X image-item", UTTypeImage, UTTypeItem);

        {
            NSMutableArray *ids = [NSMutableArray array];
            for (UTType *t in UTTypePNG.supertypes) [ids addObject:t.identifier];
            [ids sortUsingSelector:@selector(compare:)];
            printf("Q supertypes png count=%lu ids=", (unsigned long)ids.count);
            for (NSString *ident in ids) printf("%s,", [ident UTF8String]);
            printf("\n");
        }
        {
            NSDictionary<NSString *, NSArray<NSString *> *> *tags = UTTypePNG.tags;
            NSMutableDictionary *standard = [NSMutableDictionary dictionary];
            for (NSString *cls in @[ UTTagClassFilenameExtension, UTTagClassMIMEType ]) {
                if (tags[cls]) standard[cls] = tags[cls];
            }
            NSArray *keys = [[standard allKeys] sortedArrayUsingSelector:@selector(compare:)];
            printf("Q tags png count=%lu", (unsigned long)keys.count);
            for (NSString *k in keys) {
                NSArray *vals = standard[k];
                NSArray *sorted = [vals sortedArrayUsingSelector:@selector(compare:)];
                printf(" %s=[", [k UTF8String]);
                for (NSString *v in sorted) printf("%s,", [v UTF8String]);
                printf("]");
            }
            printf("\n");
        }

        printf("END F174 UTType probe\n");
    }
    return 0;
}
