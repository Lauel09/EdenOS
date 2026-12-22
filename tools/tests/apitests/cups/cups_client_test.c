/* SPDX-License-Identifier: MPL-2.0 */
/*
 * cups_client_test.c -- Host-vs-EdenOS differential parity test for
 * /usr/lib/libcups.2.dylib (OpenPrinting CUPS 2.4.x client API).
 *
 * Strictly macOS-clean: compiles and passes on host macOS MacOSX.sdk with
 * -lcups, then on EdenOS arm64 against /usr/lib/libcups.2.dylib.
 */

#include <cups/cups.h>
#include <cups/ipp.h>
#include <cups/pwg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, int got, int want) {
    g_checks++;
    if (got != want) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, got);
}

static void check_str(const char *key, const char *got, const char *want) {
    const char *safe = got ? got : "(null)";
    g_checks++;
    if (!got || strcmp(got, want) != 0) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, safe);
}

static void check_bool(const char *key, int cond) {
    int val = cond ? 1 : 0;
    g_checks++;
    if (!val) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, val);
}

int main(void) {
    /* 1. IPP request & basic attribute lifecycle */
    ipp_t *req = ippNewRequest(IPP_OP_GET_PRINTER_ATTRIBUTES);
    check_bool("ipp_new_request_nonnull", req != NULL);
    check_int("ipp_set_version", ippSetVersion(req, 2, 0), 1);

    ipp_t *resp = ippNewResponse(req);
    check_bool("ipp_new_response_nonnull", resp != NULL);
    check_int("ipp_status_ok", (int)ippGetStatusCode(resp), (int)IPP_STATUS_OK);
    ippDelete(resp);

    ipp_attribute_t *a_uri = ippAddString(req, IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", NULL,
                                          "ipp://localhost:631/printers/test");
    check_bool("ipp_add_string_nonnull", a_uri != NULL);
    check_str("ipp_attr_name", ippGetName(a_uri), "printer-uri");
    check_int("ipp_attr_group", (int)ippGetGroupTag(a_uri), (int)IPP_TAG_OPERATION);
    check_int("ipp_attr_count", ippGetCount(a_uri), 1);
    check_str("ipp_attr_str", ippGetString(a_uri, 0, NULL), "ipp://localhost:631/printers/test");

    const char *requested[3] = {"printer-name", "media-supported", "copies-supported"};
    ipp_attribute_t *a_strs = ippAddStrings(req, IPP_TAG_OPERATION, IPP_TAG_KEYWORD,
                                            "requested-attributes", 3, NULL, requested);
    check_bool("ipp_add_strings_nonnull", a_strs != NULL);
    check_int("ipp_strings_count", ippGetCount(a_strs), 3);
    check_str("ipp_strings_idx0", ippGetString(a_strs, 0, NULL), "printer-name");
    check_str("ipp_strings_idx2", ippGetString(a_strs, 2, NULL), "copies-supported");

    ipp_attribute_t *a_int = ippAddInteger(req, IPP_TAG_JOB, IPP_TAG_INTEGER, "copies", 2);
    check_bool("ipp_add_integer_nonnull", a_int != NULL);
    check_int("ipp_get_integer", ippGetInteger(a_int, 0), 2);

    ipp_attribute_t *a_bool = ippAddBoolean(req, IPP_TAG_JOB, "ipp-attribute-fidelity", 1);
    check_bool("ipp_add_boolean_nonnull", a_bool != NULL);
    check_int("ipp_get_boolean", ippGetBoolean(a_bool, 0), 1);

    ipp_attribute_t *a_range = ippAddRange(req, IPP_TAG_JOB, "page-ranges", 1, 5);
    check_bool("ipp_add_range_nonnull", a_range != NULL);
    int upper = 0;
    int lower = ippGetRange(a_range, 0, &upper);
    check_int("ipp_range_lower", lower, 1);
    check_int("ipp_range_upper", upper, 5);

    /* 2. Collection attribute */
    ipp_t *col = ippNew();
    check_bool("ipp_new_col_nonnull", col != NULL);
    ippAddInteger(col, IPP_TAG_ZERO, IPP_TAG_INTEGER, "x-dimension", 21000);
    ippAddInteger(col, IPP_TAG_ZERO, IPP_TAG_INTEGER, "y-dimension", 29700);
    ipp_attribute_t *a_col = ippAddCollection(req, IPP_TAG_JOB, "media-size", col);
    check_bool("ipp_add_collection_nonnull", a_col != NULL);
    ipp_t *got_col = ippGetCollection(a_col, 0);
    check_bool("ipp_get_collection_nonnull", got_col != NULL);
    ipp_attribute_t *col_x = ippFindAttribute(got_col, "x-dimension", IPP_TAG_INTEGER);
    check_int("ipp_col_x_dimension", col_x ? ippGetInteger(col_x, 0) : -1, 21000);
    ippDelete(col);

    /* 3. Find, copy, validate, iterate, and delete attributes */
    ipp_attribute_t *found = ippFindAttribute(req, "copies", IPP_TAG_INTEGER);
    check_bool("ipp_find_copies", found != NULL && ippGetInteger(found, 0) == 2);

    ipp_t *dst_ipp = ippNew();
    ipp_attribute_t *copied = ippCopyAttribute(dst_ipp, a_int, 0);
    check_bool("ipp_copy_attr_nonnull", copied != NULL);
    check_int("ipp_copy_attr_val", ippGetInteger(copied, 0), 2);
    ippDeleteAttribute(dst_ipp, copied);
    check_bool("ipp_delete_attr_gone",
               ippFindAttribute(dst_ipp, "copies", IPP_TAG_INTEGER) == NULL);
    ippDelete(dst_ipp);

    int iter_count = 0;
    for (ipp_attribute_t *it = ippFirstAttribute(req); it != NULL; it = ippNextAttribute(req)) {
        iter_count++;
    }
    check_bool("ipp_iter_count_ge_6", iter_count >= 6);
    check_int("ipp_validate_attributes", ippValidateAttributes(req), 1);
    check_int("ipp_port_default", ippPort(), 631);
    ippDelete(req);

    /* 4. PWG media size lookup (ISO A4: 21000 x 29700 hundredths of mm) */
    pwg_media_t *a4 = pwgMediaForSize(21000, 29700);
    check_bool("pwg_a4_nonnull", a4 != NULL);
    check_str("pwg_a4_name", a4 ? a4->pwg : NULL, "iso_a4_210x297mm");

    /* US Letter: 21590 x 27940 hundredths of mm */
    pwg_media_t *letter = pwgMediaForSize(21590, 27940);
    check_bool("pwg_letter_nonnull", letter != NULL);
    check_str("pwg_letter_name", letter ? letter->pwg : NULL, "na_letter_8.5x11in");

    /* 5. CUPS options, server/user/user-agent, error state, dests cleanup */
    cups_option_t *opts = NULL;
    int num_opts = 0;
    num_opts = cupsAddOption("media", "iso_a4_210x297mm", num_opts, &opts);
    num_opts = cupsAddOption("sides", "two-sided-long-edge", num_opts, &opts);
    check_int("cups_options_count", num_opts, 2);
    check_str("cups_get_option_media", cupsGetOption("media", num_opts, opts), "iso_a4_210x297mm");
    check_str("cups_get_option_sides", cupsGetOption("sides", num_opts, opts),
              "two-sided-long-edge");
    check_bool("cups_get_option_missing", cupsGetOption("nonexistent", num_opts, opts) == NULL);
    cupsFreeOptions(num_opts, opts);

    const char *srv = cupsServer();
    check_bool("cups_server_nonempty", srv != NULL && srv[0] != '\0');
    cupsSetServer("127.0.0.1");
    check_str("cups_set_server", cupsServer(), "127.0.0.1");

    const char *usr = cupsUser();
    check_bool("cups_user_nonempty", usr != NULL && usr[0] != '\0');
    cupsSetUser("eden-print-test");
    check_str("cups_set_user", cupsUser(), "eden-print-test");

    const char *ua = cupsUserAgent();
    check_bool("cups_user_agent_has_cups", ua != NULL && strstr(ua, "CUPS/") != NULL);

    check_int("cups_last_error_ok", (int)cupsLastError(), (int)IPP_STATUS_OK);
    check_bool("cups_last_error_str_initial_null", cupsLastErrorString() == NULL);
    check_int("cups_send_null_err", (int)cupsSendRequest(NULL, NULL, NULL, 0),
              (int)HTTP_STATUS_ERROR);
    check_int("cups_last_error_internal", (int)cupsLastError(), (int)IPP_STATUS_ERROR_INTERNAL);
    const char *err_str = cupsLastErrorString();
    check_bool("cups_last_error_str_nonempty", err_str != NULL && err_str[0] != '\0');

    /* Freeing an empty destination array must be a safe no-op */
    cupsFreeDests(0, NULL);
    check_int("cups_free_dests_noop", 1, 1);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-FIREFOX-CUPS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
