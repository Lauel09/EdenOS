/* SPDX-License-Identifier: MPL-2.0 */
#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_i(const char *key, long long got, long long want) {
    g_checks++;
    int ok = (got == want);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s (got=%lld want=%lld)\n", key, ok ? "ok" : "FAIL", got, want);
}

static void check_bool(const char *key, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, cond ? "ok" : "FAIL");
}

static int near_d(double a, double b) {
    return fabs(a - b) < 1.0;
}

int main(void) {
    /* 1. ABI & constant checks */
    check_i("abi_sizeof_PMRect", (long long)sizeof(PMRect), 32);
    check_i("abi_sizeof_PMPaperMargins", (long long)sizeof(PMPaperMargins), 32);
    check_i("abi_sizeof_PMResolution", (long long)sizeof(PMResolution), 16);
    check_i("abi_sizeof_PMOrientation", (long long)sizeof(PMOrientation), 2);
    check_i("abi_sizeof_PMDuplexMode", (long long)sizeof(PMDuplexMode), 4);
    check_i("abi_sizeof_PMDestinationType", (long long)sizeof(PMDestinationType), 2);
    check_i("abi_kPMPortrait", kPMPortrait, 1);
    check_i("abi_kPMLandscape", kPMLandscape, 2);
    check_i("abi_kPMDuplexNone", kPMDuplexNone, 1);
    check_i("abi_kPMDuplexNoTumble", kPMDuplexNoTumble, 2);
    check_i("abi_kPMDuplexTumble", kPMDuplexTumble, 3);
    check_i("abi_kPMDestinationFile", kPMDestinationFile, 2);

    /* 2. PMRetain / PMRelease NULL safety */
    check_i("pm_retain_null", (long long)PMRetain(NULL), kPMNoError);
    check_i("pm_release_null", (long long)PMRelease(NULL), kPMNoError);

    /* 3. Create session early so we can validate page formats */
    PMPrintSession session = NULL;
    check_i("session_create", (long long)PMCreateSession(&session), kPMNoError);
    check_bool("session_nonnull", session != NULL);

    /* 4. PMPaperCreateCustom & getters */
    PMPaperMargins margins = {36.0, 18.0, 36.0, 18.0};
    PMPaper paper = NULL;
    OSStatus st = PMPaperCreateCustom(NULL, CFSTR("eden.custom.letter"), CFSTR("Custom Letter"),
                                      612.0, 792.0, &margins, &paper);
    check_i("paper_create_custom", (long long)st, kPMNoError);
    check_bool("paper_nonnull", paper != NULL);

    double w = 0.0, h = 0.0;
    PMPaperMargins got_m = {0, 0, 0, 0};
    CFStringRef ppd_name = NULL;
    if (paper) {
        check_i("paper_get_width_st", (long long)PMPaperGetWidth(paper, &w), kPMNoError);
        check_i("paper_get_height_st", (long long)PMPaperGetHeight(paper, &h), kPMNoError);
        check_i("paper_get_margins_st", (long long)PMPaperGetMargins(paper, &got_m), kPMNoError);
        check_i("paper_custom_ppd_st", (long long)PMPaperGetPPDPaperName(paper, &ppd_name),
                kPMNoSuchEntry);
        check_bool("paper_width_val", near_d(w, 612.0));
        check_bool("paper_height_val", near_d(h, 792.0));
        check_bool("paper_margins_val", near_d(got_m.top, 36.0) && near_d(got_m.left, 18.0) &&
                                            near_d(got_m.bottom, 36.0) &&
                                            near_d(got_m.right, 18.0));
        check_i("paper_retain", (long long)PMRetain(paper), kPMNoError);
        check_i("paper_release_1", (long long)PMRelease(paper), kPMNoError);
    }

    /* 5. PMPageFormat with custom paper, orientation, adjusted rects, copy, plist round-trip */
    PMPageFormat pf = NULL;
    st = PMCreatePageFormatWithPMPaper(&pf, paper);
    check_i("pf_create_with_paper", (long long)st, kPMNoError);
    check_bool("pf_nonnull", pf != NULL);

    if (pf && session) {
        PMPaper got_paper = NULL;
        check_i("pf_get_paper_st", (long long)PMGetPageFormatPaper(pf, &got_paper), kPMNoError);
        check_bool("pf_get_paper_nonnull", got_paper != NULL);
        if (got_paper) {
            double pw = 0.0, ph = 0.0;
            PMPaperGetWidth(got_paper, &pw);
            PMPaperGetHeight(got_paper, &ph);
            check_bool("pf_paper_dims", near_d(pw, 612.0) && near_d(ph, 792.0));
        }

        PMOrientation orient = 0;
        check_i("pf_get_orient_default_st", (long long)PMGetOrientation(pf, &orient), kPMNoError);
        check_i("pf_get_orient_default", (long long)orient, kPMPortrait);

        PMRect page_r = {0, 0, 0, 0};
        PMRect paper_r = {0, 0, 0, 0};
        check_i("pf_adj_page_portrait_st", (long long)PMGetAdjustedPageRect(pf, &page_r),
                kPMNoError);
        check_i("pf_adj_paper_portrait_st", (long long)PMGetAdjustedPaperRect(pf, &paper_r),
                kPMNoError);
        check_bool("pf_adj_page_portrait_dims",
                   near_d(page_r.right - page_r.left, 612.0 - 36.0) &&
                       near_d(page_r.bottom - page_r.top, 792.0 - 72.0));
        check_bool("pf_adj_paper_portrait_dims", near_d(paper_r.right - paper_r.left, 612.0) &&
                                                     near_d(paper_r.bottom - paper_r.top, 792.0));

        check_i("pf_set_orient_landscape", (long long)PMSetOrientation(pf, kPMLandscape, false),
                kPMNoError);
        Boolean changed_pf = true;
        check_i("session_validate_pf_landscape",
                (long long)PMSessionValidatePageFormat(session, pf, &changed_pf), kPMNoError);
        check_i("pf_get_orient_landscape_st", (long long)PMGetOrientation(pf, &orient), kPMNoError);
        check_i("pf_get_orient_landscape", (long long)orient, kPMLandscape);

        PMRect lpage_r = {0, 0, 0, 0};
        PMRect lpaper_r = {0, 0, 0, 0};
        check_i("pf_adj_page_landscape_st", (long long)PMGetAdjustedPageRect(pf, &lpage_r),
                kPMNoError);
        check_i("pf_adj_paper_landscape_st", (long long)PMGetAdjustedPaperRect(pf, &lpaper_r),
                kPMNoError);
        check_bool("pf_adj_paper_landscape_dims",
                   near_d(lpaper_r.right - lpaper_r.left, 792.0) &&
                       near_d(lpaper_r.bottom - lpaper_r.top, 612.0));
        check_bool("pf_adj_page_landscape_dims",
                   near_d(lpage_r.right - lpage_r.left, 792.0 - 72.0) &&
                       near_d(lpage_r.bottom - lpage_r.top, 612.0 - 36.0));

        /* Copy page format */
        PMPageFormat pf_copy = NULL;
        check_i("pf_create_for_copy", (long long)PMCreatePageFormat(&pf_copy), kPMNoError);
        check_i("pf_copy_st", (long long)PMCopyPageFormat(pf, pf_copy), kPMNoError);
        PMOrientation copy_orient = 0;
        check_i("pf_copy_orient_st", (long long)PMGetOrientation(pf_copy, &copy_orient),
                kPMNoError);
        check_i("pf_copy_orient", (long long)copy_orient, kPMLandscape);
        PMRelease(pf_copy);

        /* Data representation round-trip */
        CFDataRef pf_data = NULL;
        check_i(
            "pf_create_data_st",
            (long long)PMPageFormatCreateDataRepresentation(pf, &pf_data, kPMDataFormatXMLDefault),
            kPMNoError);
        check_bool("pf_data_nonnull", pf_data != NULL && CFDataGetLength(pf_data) > 0);
        PMPageFormat pf_rt = NULL;
        if (pf_data) {
            check_i("pf_from_data_st",
                    (long long)PMPageFormatCreateWithDataRepresentation(pf_data, &pf_rt),
                    kPMNoError);
            check_bool("pf_rt_nonnull", pf_rt != NULL);
            if (pf_rt) {
                PMOrientation rt_orient = 0;
                PMGetOrientation(pf_rt, &rt_orient);
                check_i("pf_rt_orient", (long long)rt_orient, kPMLandscape);
                PMSessionValidatePageFormat(session, pf_rt, NULL);
                PMRect rt_paper = {0, 0, 0, 0};
                PMGetAdjustedPaperRect(pf_rt, &rt_paper);
                check_bool("pf_rt_paper_dims", near_d(rt_paper.right - rt_paper.left, 792.0) &&
                                                   near_d(rt_paper.bottom - rt_paper.top, 612.0));
                PMRelease(pf_rt);
            }
            CFRelease(pf_data);
        }

        /* Restore portrait for PDF output check */
        PMSetOrientation(pf, kPMPortrait, false);
        PMSessionValidatePageFormat(session, pf, NULL);
    }

    /* 6. PMPrintSettings: setters, getters, copy, plist round-trip */
    PMPrintSettings ps = NULL;
    check_i("ps_create", (long long)PMCreatePrintSettings(&ps), kPMNoError);
    check_bool("ps_nonnull", ps != NULL);

    if (ps) {
        check_i("ps_set_job_name", (long long)PMPrintSettingsSetJobName(ps, CFSTR("EdenPrintTest")),
                kPMNoError);
        CFStringRef got_job = NULL;
        check_i("ps_get_job_name_st", (long long)PMPrintSettingsGetJobName(ps, &got_job),
                kPMNoError);
        check_bool("ps_get_job_name_eq",
                   got_job != NULL &&
                       CFStringCompare(got_job, CFSTR("EdenPrintTest"), 0) == kCFCompareEqualTo);

        check_i("ps_set_value",
                (long long)PMPrintSettingsSetValue(ps, CFSTR("com.eden.customKey"),
                                                   CFSTR("customVal"), false),
                kPMNoError);
        CFTypeRef got_val = NULL;
        check_i("ps_get_value_st",
                (long long)PMPrintSettingsGetValue(ps, CFSTR("com.eden.customKey"), &got_val),
                kPMNoError);
        check_bool("ps_get_value_eq",
                   got_val != NULL && CFGetTypeID(got_val) == CFStringGetTypeID() &&
                       CFStringCompare((CFStringRef)got_val, CFSTR("customVal"), 0) ==
                           kCFCompareEqualTo);

        check_i("ps_set_copies", (long long)PMSetCopies(ps, 3, false), kPMNoError);
        UInt32 copies = 0;
        check_i("ps_get_copies_st", (long long)PMGetCopies(ps, &copies), kPMNoError);
        check_i("ps_get_copies", (long long)copies, 3);

        check_i("ps_set_collate", (long long)PMSetCollate(ps, true), kPMNoError);
        Boolean collate = false;
        check_i("ps_get_collate_st", (long long)PMGetCollate(ps, &collate), kPMNoError);
        check_i("ps_get_collate", (long long)(collate ? 1 : 0), 1);

        check_i("ps_set_duplex", (long long)PMSetDuplex(ps, kPMDuplexNoTumble), kPMNoError);
        PMDuplexMode duplex = 0;
        check_i("ps_get_duplex_st", (long long)PMGetDuplex(ps, &duplex), kPMNoError);
        check_i("ps_get_duplex", (long long)duplex, kPMDuplexNoTumble);

        check_i("ps_set_first_page", (long long)PMSetFirstPage(ps, 2, false), kPMNoError);
        check_i("ps_set_last_page", (long long)PMSetLastPage(ps, 5, false), kPMNoError);
        UInt32 first_p = 0, last_p = 0;
        check_i("ps_get_first_page_st", (long long)PMGetFirstPage(ps, &first_p), kPMNoError);
        check_i("ps_get_last_page_st", (long long)PMGetLastPage(ps, &last_p), kPMNoError);
        check_i("ps_get_first_page", (long long)first_p, 2);
        check_i("ps_get_last_page", (long long)last_p, 5);

        /* Copy print settings */
        PMPrintSettings ps_copy = NULL;
        check_i("ps_create_for_copy", (long long)PMCreatePrintSettings(&ps_copy), kPMNoError);
        check_i("ps_copy_st", (long long)PMCopyPrintSettings(ps, ps_copy), kPMNoError);
        UInt32 copy_copies = 0;
        PMGetCopies(ps_copy, &copy_copies);
        check_i("ps_copy_copies", (long long)copy_copies, 3);
        PMDuplexMode copy_duplex = 0;
        PMGetDuplex(ps_copy, &copy_duplex);
        check_i("ps_copy_duplex", (long long)copy_duplex, kPMDuplexNoTumble);
        PMRelease(ps_copy);

        /* Data representation round-trip */
        CFDataRef ps_data = NULL;
        check_i("ps_create_data_st",
                (long long)PMPrintSettingsCreateDataRepresentation(ps, &ps_data,
                                                                   kPMDataFormatXMLDefault),
                kPMNoError);
        check_bool("ps_data_nonnull", ps_data != NULL && CFDataGetLength(ps_data) > 0);
        PMPrintSettings ps_rt = NULL;
        if (ps_data) {
            check_i("ps_from_data_st",
                    (long long)PMPrintSettingsCreateWithDataRepresentation(ps_data, &ps_rt),
                    kPMNoError);
            check_bool("ps_rt_nonnull", ps_rt != NULL);
            if (ps_rt) {
                UInt32 rt_copies = 0;
                PMGetCopies(ps_rt, &rt_copies);
                check_i("ps_rt_copies", (long long)rt_copies, 3);
                PMDuplexMode rt_duplex = 0;
                PMGetDuplex(ps_rt, &rt_duplex);
                check_i("ps_rt_duplex", (long long)rt_duplex, kPMDuplexNoTumble);
                PMRelease(ps_rt);
            }
            CFRelease(ps_data);
        }
    }

    /* 7. PMPrinter, destination, validation, and real PDF generation */
    if (session && pf && ps) {
        Boolean changed_ps = true;
        check_i("session_validate_ps",
                (long long)PMSessionValidatePrintSettings(session, ps, &changed_ps), kPMNoError);

        PMPrinter cur_printer = NULL;
        OSStatus pr_st = PMSessionGetCurrentPrinter(session, &cur_printer);
        check_i("session_get_current_printer_st", (long long)pr_st, kPMNoError);
        check_bool("session_get_current_printer_nonnull", cur_printer != NULL);
        if (cur_printer) {
            CFStringRef pid = PMPrinterGetID(cur_printer);
            check_bool("printer_get_id_nonnull", pid != NULL && CFStringGetLength(pid) > 0);
            check_i("session_set_current_printer",
                    (long long)PMSessionSetCurrentPMPrinter(session, cur_printer), kPMNoError);

            UInt32 res_count = 0;
            OSStatus rc_st = PMPrinterGetPrinterResolutionCount(cur_printer, &res_count);
            check_bool("printer_res_count_valid",
                       rc_st == kPMNoError || rc_st == kPMNotImplemented);
            if (rc_st == kPMNoError && res_count > 0) {
                PMResolution res = {0, 0};
                OSStatus ir_st = PMPrinterGetIndexedPrinterResolution(cur_printer, 1, &res);
                check_i("printer_indexed_res_st", (long long)ir_st, kPMNoError);
                check_bool("printer_indexed_res_pos", res.hRes > 0.0 && res.vRes > 0.0);
                OSStatus sr_st = PMPrinterSetOutputResolution(cur_printer, ps, &res);
                check_bool("printer_set_output_res_ok",
                           sr_st == kPMNoError || sr_st == kPMNotImplemented);
            }

            CFArrayRef paper_list = NULL;
            OSStatus pl_st = PMPrinterGetPaperList(cur_printer, &paper_list);
            check_i("printer_paper_list_st", (long long)pl_st, kPMNoError);
            check_bool("printer_paper_list_nonempty",
                       paper_list != NULL && CFArrayGetCount(paper_list) > 0);
            if (paper_list && CFArrayGetCount(paper_list) > 0) {
                PMPaper p0 = (PMPaper)CFArrayGetValueAtIndex(paper_list, 0);
                CFStringRef p0_ppd = NULL;
                check_i("printer_paper_ppd_st", (long long)PMPaperGetPPDPaperName(p0, &p0_ppd),
                        kPMNoError);
                check_bool("printer_paper_ppd_nonnull",
                           p0_ppd != NULL && CFStringGetLength(p0_ppd) > 0);
            }

            if (pid) {
                PMPrinter by_id = PMPrinterCreateFromPrinterID(pid);
                check_bool("printer_create_from_id_nonnull", by_id != NULL);
                if (by_id) {
                    PMRelease(by_id);
                }
            }
        }

        /* Destination -> PDF file */
        char pdf_path[128];
        snprintf(pdf_path, sizeof(pdf_path), "/tmp/eden_printcore_test_%d.pdf", (int)getpid());
        unlink(pdf_path);
        CFURLRef pdf_url = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)pdf_path, (CFIndex)strlen(pdf_path), false);
        check_bool("pdf_url_nonnull", pdf_url != NULL);

        check_i("session_set_dest",
                (long long)PMSessionSetDestination(session, ps, kPMDestinationFile,
                                                   kPMDocumentFormatPDF, pdf_url),
                kPMNoError);

        PMDestinationType got_dt = kPMDestinationInvalid;
        check_i("session_get_dest_type_st",
                (long long)PMSessionGetDestinationType(session, ps, &got_dt), kPMNoError);
        check_i("session_get_dest_type", (long long)got_dt, kPMDestinationFile);

        CFStringRef got_fmt = NULL;
        check_i("session_copy_dest_fmt_st",
                (long long)PMSessionCopyDestinationFormat(session, ps, &got_fmt), kPMNoError);
        check_bool("session_copy_dest_fmt_pdf",
                   got_fmt != NULL &&
                       CFStringCompare(got_fmt, kPMDocumentFormatPDF, 0) == kCFCompareEqualTo);
        if (got_fmt)
            CFRelease(got_fmt);

        CFURLRef got_loc = NULL;
        check_i("session_copy_dest_loc_st",
                (long long)PMSessionCopyDestinationLocation(session, ps, &got_loc), kPMNoError);
        check_bool("session_copy_dest_loc_nonnull", got_loc != NULL);
        if (got_loc)
            CFRelease(got_loc);

        /* Render 2 real PDF pages */
        PMSetFirstPage(ps, 1, false);
        PMSetLastPage(ps, 2, false);

        check_i("session_begin_cg_doc",
                (long long)PMSessionBeginCGDocumentNoDialog(session, ps, pf), kPMNoError);

        for (int p = 0; p < 2; p++) {
            check_i(p == 0 ? "session_begin_page_1" : "session_begin_page_2",
                    (long long)PMSessionBeginPageNoDialog(session, pf, NULL), kPMNoError);
            CGContextRef ctx = NULL;
            check_i(p == 0 ? "session_get_ctx_1_st" : "session_get_ctx_2_st",
                    (long long)PMSessionGetCGGraphicsContext(session, &ctx), kPMNoError);
            check_bool(p == 0 ? "session_ctx_1_nonnull" : "session_ctx_2_nonnull", ctx != NULL);
            if (ctx) {
                CGContextSetRGBFillColor(ctx, p == 0 ? 0.2 : 0.8, 0.4, 0.6, 1.0);
                CGContextFillRect(ctx, CGRectMake(50.0, 50.0, 200.0, 100.0));
            }
            check_i(p == 0 ? "session_end_page_1" : "session_end_page_2",
                    (long long)PMSessionEndPageNoDialog(session), kPMNoError);
        }

        check_i("session_end_doc", (long long)PMSessionEndDocumentNoDialog(session), kPMNoError);

        /* Verify valid PDF written to disk */
        FILE *fp = fopen(pdf_path, "rb");
        check_bool("pdf_file_exists", fp != NULL);
        if (fp) {
            char hdr[8] = {0};
            size_t n = fread(hdr, 1, 5, fp);
            fclose(fp);
            check_bool("pdf_magic_header", n == 5 && memcmp(hdr, "%PDF-", 5) == 0);
        }

        CGPDFDocumentRef pdf_doc = CGPDFDocumentCreateWithURL(pdf_url);
        check_bool("pdf_cg_open", pdf_doc != NULL);
        if (pdf_doc) {
            check_i("pdf_page_count", (long long)CGPDFDocumentGetNumberOfPages(pdf_doc), 2);
            CGPDFDocumentRelease(pdf_doc);
        }

        /* Null/invalid parameter checks for PMPrinterPrintWithFile & PMWorkflowSubmitPDFWithSettings */
        PMPrinter null_printer = NULL;
        PMPrintSettings null_settings = NULL;
        CFURLRef null_url = NULL;
        check_bool("printer_print_with_file_null_err",
                   PMPrinterPrintWithFile(null_printer, null_settings, NULL, NULL, null_url) !=
                       kPMNoError);
        check_bool("workflow_submit_null_err",
                   PMWorkflowSubmitPDFWithSettings(null_url, null_settings, null_url) !=
                       kPMNoError);

        unlink(pdf_path);
        if (pdf_url)
            CFRelease(pdf_url);
    }

    if (session)
        PMRelease(session);
    if (ps)
        PMRelease(ps);
    if (pf)
        PMRelease(pf);
    if (paper)
        PMRelease(paper);

    /* 8. HIServices Pasteboard APIs */
    PasteboardRef pb = NULL;
    OSStatus pb_st = PasteboardCreate(kPasteboardUniqueName, &pb);
    /* Inside restricted macOS sandboxes pasteboardd may return -4960; on normal macOS and EdenOS it returns noErr. */
    int pb_ok = (pb_st == noErr && pb != NULL) || (pb_st == -4960);
    if (pb_st == noErr && pb != NULL) {
        PasteboardSyncFlags flags = PasteboardSynchronize(pb);
        if ((flags & ~(PasteboardSyncFlags)(kPasteboardModified | kPasteboardClientIsOwner)) != 0) {
            pb_ok = 0;
        }
        CFURLRef paste_loc = NULL;
        OSStatus loc_st = PasteboardCopyPasteLocation(pb, &paste_loc);
        if (loc_st == noErr || paste_loc != NULL) {
            pb_ok = 0;
            if (paste_loc)
                CFRelease(paste_loc);
        }
        CFRelease(pb);
    }
    check_bool("pb_create_sync_copy_loc", pb_ok);

    PasteboardRef *null_pb_out = NULL;
    check_bool("pb_create_null_out_err",
               PasteboardCreate(kPasteboardUniqueName, null_pb_out) != noErr);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-FF-PRINTCORE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
