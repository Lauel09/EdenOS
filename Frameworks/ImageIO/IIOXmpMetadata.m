/* SPDX-License-Identifier: MPL-2.0 */
#import "IIOXmpMetadata.h"
#import "CGImageMetadata.h"
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <string.h>
#include <stdlib.h>

static const CFStringRef kIIOXmpNSRDF = CFSTR("http://www.w3.org/1999/02/22-rdf-syntax-ns#");
static const CFStringRef kIIOXmpNSHdrgm = CFSTR("http://ns.adobe.com/hdr-gain-map/1.0/");
static const CFStringRef kIIOXmpNSIIO = CFSTR("http://ns.apple.com/ImageIO/1.0/");

/* Null external entity loader: unconditionally refuses any external file/URL/DTD load. */
static xmlParserInputPtr iio_null_entity_loader(const char *URL, const char *ID,
                                                xmlParserCtxtPtr ctxt) {
    (void)URL;
    (void)ID;
    (void)ctxt;
    return NULL;
}

static BOOL contains_ascii_ci(const char *hay, size_t hayLen, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0 || hayLen < nlen) return NO;
    for (size_t i = 0; i + nlen <= hayLen; i++) {
        size_t j = 0;
        for (; j < nlen; j++) {
            char a = hay[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
        }
        if (j == nlen) return YES;
    }
    return NO;
}

static CFStringRef cstr_to_cf(const char *s) {
    if (!s) return NULL;
    return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
}

static void register_node_namespaces(CGMutableImageMetadataRef md, xmlNodePtr node) {
    for (xmlNsPtr ns = node->nsDef; ns != NULL; ns = ns->next) {
        if (!ns->prefix || !ns->href) continue;
        const char *pfx = (const char *)ns->prefix;
        const char *uri = (const char *)ns->href;
        if (strcmp(pfx, "x") == 0 || strcmp(pfx, "rdf") == 0 || strcmp(pfx, "xml") == 0) continue;
        CFStringRef cfPfx = cstr_to_cf(pfx);
        CFStringRef cfUri = cstr_to_cf(uri);
        if (cfPfx && cfUri) {
            CGImageMetadataRegisterNamespaceForPrefix(md, cfUri, cfPfx, NULL);
        }
        if (cfPfx) CFRelease(cfPfx);
        if (cfUri) CFRelease(cfUri);
    }
}

static xmlNodePtr first_element_child(xmlNodePtr parent) {
    for (xmlNodePtr c = parent ? parent->children : NULL; c != NULL; c = c->next) {
        if (c->type == XML_ELEMENT_NODE) return c;
    }
    return NULL;
}

static CGImageMetadataTagRef build_tag_from_element(CGMutableImageMetadataRef md,
                                                    xmlNodePtr elem) {
    if (!elem || elem->type != XML_ELEMENT_NODE || !elem->ns || !elem->ns->href || !elem->name)
        return NULL;
    register_node_namespaces(md, elem);

    const char *nsHref = (const char *)elem->ns->href;
    const char *nsPfx  = elem->ns->prefix ? (const char *)elem->ns->prefix : "";
    const char *name   = (const char *)elem->name;

    CFStringRef cfNS   = cstr_to_cf(nsHref);
    CFStringRef cfPfx  = cstr_to_cf(nsPfx);
    CFStringRef cfName = cstr_to_cf(name);
    if (!cfNS || !cfPfx || !cfName) {
        if (cfNS) CFRelease(cfNS);
        if (cfPfx) CFRelease(cfPfx);
        if (cfName) CFRelease(cfName);
        return NULL;
    }

    CGImageMetadataTagRef result = NULL;
    xmlNodePtr firstChild = first_element_child(elem);

    /* Case 1: Container (rdf:Bag, rdf:Seq, rdf:Alt) */
    if (firstChild && firstChild->ns && firstChild->ns->href &&
        strcmp((const char *)firstChild->ns->href, "http://www.w3.org/1999/02/22-rdf-syntax-ns#") == 0 &&
        firstChild->name &&
        (strcmp((const char *)firstChild->name, "Bag") == 0 ||
         strcmp((const char *)firstChild->name, "Seq") == 0 ||
         strcmp((const char *)firstChild->name, "Alt") == 0)) {
        CGImageMetadataType arrType = kCGImageMetadataTypeArrayUnordered;
        BOOL isAlt = NO;
        if (strcmp((const char *)firstChild->name, "Seq") == 0) arrType = kCGImageMetadataTypeArrayOrdered;
        else if (strcmp((const char *)firstChild->name, "Alt") == 0) {
            arrType = kCGImageMetadataTypeAlternateText;
            isAlt = YES;
        }
        CFMutableArrayRef items = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (xmlNodePtr li = firstChild->children; li != NULL; li = li->next) {
            if (li->type != XML_ELEMENT_NODE) continue;
            xmlChar *txt = xmlNodeGetContent(li);
            CFStringRef val = txt ? cstr_to_cf((const char *)txt) : CFSTR("");
            if (txt) xmlFree(txt);
            if (isAlt) {
                CFArrayAppendValue(items, val);
            } else {
                CFArrayAppendValue(items, val);
            }
            if (val && txt) CFRelease(val);
        }
        result = CGImageMetadataTagCreate(cfNS, cfPfx, cfName, arrType, items);
        CFRelease(items);
    }
    /* Case 2: Nested structure (rdf:Description or rdf:parseType="Resource" with child elements) */
    else if (firstChild) {
        xmlNodePtr structRoot = elem;
        if (firstChild->ns && firstChild->ns->href &&
            strcmp((const char *)firstChild->ns->href, "http://www.w3.org/1999/02/22-rdf-syntax-ns#") == 0 &&
            firstChild->name && strcmp((const char *)firstChild->name, "Description") == 0) {
            structRoot = firstChild;
            register_node_namespaces(md, structRoot);
        }
        CFMutableDictionaryRef fields = CFDictionaryCreateMutable(
            NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        /* Attributes on structRoot */
        for (xmlAttrPtr attr = structRoot->properties; attr != NULL; attr = attr->next) {
            if (!attr->ns || !attr->ns->href || !attr->name) continue;
            if (strcmp((const char *)attr->ns->href, "http://www.w3.org/1999/02/22-rdf-syntax-ns#") == 0) continue;
            xmlChar *av = xmlNodeListGetString(structRoot->doc, attr->children, 1);
            if (!av) continue;
            CFStringRef fKey = cstr_to_cf((const char *)attr->name);
            CFStringRef fNS  = cstr_to_cf((const char *)attr->ns->href);
            CFStringRef fPfx = cstr_to_cf(attr->ns->prefix ? (const char *)attr->ns->prefix : "");
            CFStringRef fVal = cstr_to_cf((const char *)av);
            xmlFree(av);
            if (fKey && fNS && fPfx && fVal) {
                CGImageMetadataTagRef ft = CGImageMetadataTagCreate(fNS, fPfx, fKey, kCGImageMetadataTypeString, fVal);
                if (ft) { CFDictionarySetValue(fields, fKey, ft); CFRelease(ft); }
            }
            if (fKey) CFRelease(fKey);
            if (fNS)  CFRelease(fNS);
            if (fPfx) CFRelease(fPfx);
            if (fVal) CFRelease(fVal);
        }
        /* Child elements of structRoot */
        for (xmlNodePtr c = structRoot->children; c != NULL; c = c->next) {
            if (c->type != XML_ELEMENT_NODE || !c->name) continue;
            CGImageMetadataTagRef ft = build_tag_from_element(md, c);
            if (ft) {
                CFStringRef fKey = cstr_to_cf((const char *)c->name);
                if (fKey) { CFDictionarySetValue(fields, fKey, ft); CFRelease(fKey); }
                CFRelease(ft);
            }
        }
        if (CFDictionaryGetCount(fields) > 0) {
            result = CGImageMetadataTagCreate(cfNS, cfPfx, cfName, kCGImageMetadataTypeStructure, fields);
        }
        CFRelease(fields);
    }
    /* Case 3: Simple text element */
    else {
        xmlChar *txt = xmlNodeGetContent(elem);
        if (txt) {
            CFStringRef cfVal = cstr_to_cf((const char *)txt);
            xmlFree(txt);
            if (cfVal) {
                result = CGImageMetadataTagCreate(cfNS, cfPfx, cfName, kCGImageMetadataTypeString, cfVal);
                CFRelease(cfVal);
            }
        }
    }

    CFRelease(cfNS);
    CFRelease(cfPfx);
    CFRelease(cfName);
    return result;
}

static void walk_rdf_node(CGMutableImageMetadataRef md, xmlNodePtr node, int *addedCount) {
    if (!node) return;
    register_node_namespaces(md, node);

    for (xmlNodePtr cur = node; cur != NULL; cur = cur->next) {
        if (cur->type != XML_ELEMENT_NODE) continue;
        register_node_namespaces(md, cur);

        if (cur->name && strcmp((const char *)cur->name, "Description") == 0) {
            /* Parse attributes on rdf:Description */
            for (xmlAttrPtr attr = cur->properties; attr != NULL; attr = attr->next) {
                if (!attr->ns || !attr->ns->href || !attr->name) continue;
                const char *ahref = (const char *)attr->ns->href;
                if (strcmp(ahref, "http://www.w3.org/1999/02/22-rdf-syntax-ns#") == 0) continue;
                const char *apfx = attr->ns->prefix ? (const char *)attr->ns->prefix : "";
                if (!apfx[0]) continue;
                xmlChar *av = xmlNodeListGetString(cur->doc, attr->children, 1);
                if (!av) continue;
                if (av[0] != '\0') {
                    CFStringRef cfNS   = cstr_to_cf(ahref);
                    CFStringRef cfPfx  = cstr_to_cf(apfx);
                    CFStringRef cfName = cstr_to_cf((const char *)attr->name);
                    CFStringRef cfVal  = cstr_to_cf((const char *)av);
                    if (cfNS && cfPfx && cfName && cfVal) {
                        CGImageMetadataRegisterNamespaceForPrefix(md, cfNS, cfPfx, NULL);
                        CGImageMetadataTagRef tag = CGImageMetadataTagCreate(
                            cfNS, cfPfx, cfName, kCGImageMetadataTypeString, cfVal);
                        if (tag) {
                            char pathBuf[512];
                            snprintf(pathBuf, sizeof(pathBuf), "%s:%s", apfx, (const char *)attr->name);
                            CFStringRef path = cstr_to_cf(pathBuf);
                            if (path) {
                                if (CGImageMetadataSetTagWithPath(md, NULL, path, tag)) (*addedCount)++;
                                CFRelease(path);
                            }
                            CFRelease(tag);
                        }
                    }
                    if (cfNS) CFRelease(cfNS);
                    if (cfPfx) CFRelease(cfPfx);
                    if (cfName) CFRelease(cfName);
                    if (cfVal) CFRelease(cfVal);
                }
                xmlFree(av);
            }
            /* Parse child elements of rdf:Description */
            for (xmlNodePtr c = cur->children; c != NULL; c = c->next) {
                if (c->type != XML_ELEMENT_NODE || !c->ns || !c->ns->prefix || !c->name) continue;
                CGImageMetadataTagRef tag = build_tag_from_element(md, c);
                if (tag) {
                    char pathBuf[512];
                    snprintf(pathBuf, sizeof(pathBuf), "%s:%s",
                             (const char *)c->ns->prefix, (const char *)c->name);
                    CFStringRef path = cstr_to_cf(pathBuf);
                    if (path) {
                        if (CGImageMetadataSetTagWithPath(md, NULL, path, tag)) (*addedCount)++;
                        CFRelease(path);
                    }
                    CFRelease(tag);
                }
            }
        } else {
            walk_rdf_node(md, cur->children, addedCount);
        }
    }
}

CGImageMetadataRef _iio_xmp_create_metadata_from_data(CFDataRef data) {
    if (!data) return NULL;
    CFIndex len = CFDataGetLength(data);
    if (len < 10 || len > 16 * 1024 * 1024) return NULL;
    const char *bytes = (const char *)CFDataGetBytePtr(data);

    /* Strict XXE safety guard: refuse any XML containing DOCTYPE or ENTITY declarations. */
    if (contains_ascii_ci(bytes, (size_t)len, "<!DOCTYPE") ||
        contains_ascii_ci(bytes, (size_t)len, "<!ENTITY")) {
        return NULL;
    }

    /* Strip optional <?xpacket ...?> header/footer or UTF-8 BOM to locate XML root */
    const char *start = bytes;
    size_t rem = (size_t)len;
    if (rem >= 3 && (unsigned char)start[0] == 0xEF &&
        (unsigned char)start[1] == 0xBB && (unsigned char)start[2] == 0xBF) {
        start += 3; rem -= 3;
    }
    /* Find <x:xmpmeta or <rdf:RDF if preceded by <?xpacket ...?> */
    const char *xmpPos = NULL;
    for (size_t i = 0; i + 10 <= rem; i++) {
        if (memcmp(start + i, "<x:xmpmeta", 10) == 0 || memcmp(start + i, "<rdf:RDF", 8) == 0) {
            xmpPos = start + i;
            break;
        }
    }
    if (!xmpPos) return NULL;
    size_t xmlLen = (size_t)((bytes + len) - xmpPos);
    /* Trim trailing <?xpacket end=...?> if present */
    for (size_t i = 0; i + 10 <= xmlLen; i++) {
        if (memcmp(xmpPos + i, "<?xpacket ", 10) == 0) {
            xmlLen = i;
            break;
        }
    }
    while (xmlLen > 0 && (xmpPos[xmlLen - 1] == '\0' || xmpPos[xmlLen - 1] == ' ' ||
                          xmpPos[xmlLen - 1] == '\n' || xmpPos[xmlLen - 1] == '\r')) {
        xmlLen--;
    }
    if (xmlLen < 10) return NULL;

    xmlInitParser();
    xmlExternalEntityLoader prevLoader = xmlGetExternalEntityLoader();
    xmlSetExternalEntityLoader(iio_null_entity_loader);

    xmlDocPtr doc = xmlReadMemory(xmpPos, (int)xmlLen, NULL, "UTF-8",
                                  XML_PARSE_NONET | XML_PARSE_NOENT |
                                  XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
    xmlSetExternalEntityLoader(prevLoader);
    if (!doc) return NULL;

    xmlNodePtr root = xmlDocGetRootElement(doc);
    if (!root || !root->name ||
        (strcmp((const char *)root->name, "xmpmeta") != 0 &&
         strcmp((const char *)root->name, "RDF") != 0)) {
        xmlFreeDoc(doc);
        return NULL;
    }

    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    if (!md) { xmlFreeDoc(doc); return NULL; }

    /* Pre-register standard XMP namespaces including hdrgm: */
    CGImageMetadataRegisterNamespaceForPrefix(md, kIIOXmpNSHdrgm, CFSTR("hdrgm"), NULL);
    CGImageMetadataRegisterNamespaceForPrefix(md, kIIOXmpNSIIO, CFSTR("iio"), NULL);
    (void)kIIOXmpNSRDF;

    int added = 0;
    walk_rdf_node(md, root, &added);
    xmlFreeDoc(doc);

    if (added == 0) {
        CFRelease(md);
        return NULL;
    }

    /* Match host ImageIO synthetic iio:hasXMP tag */
    CGImageMetadataTagRef hasXmp = CGImageMetadataTagCreate(
        kIIOXmpNSIIO, CFSTR("iio"), CFSTR("hasXMP"), kCGImageMetadataTypeString, CFSTR("True"));
    if (hasXmp) {
        CGImageMetadataSetTagWithPath(md, NULL, CFSTR("iio:hasXMP"), hasXmp);
        CFRelease(hasXmp);
    }

    return md;
}
