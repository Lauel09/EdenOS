/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific Spotlight MDQuery behavior (#183): one-shot execution,
 * flag rejection, hidden/support filtering, bundle descent and scope options.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

static int write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fputs(text, f);
    fclose(f);
    return 0;
}

static MDQueryRef make_query(const char *scope, const char *query, OptionBits opts,
                             int matches_support) {
    CFStringRef qs = CFStringCreateWithCString(NULL, query, kCFStringEncodingUTF8);
    MDQueryRef q = MDQueryCreate(NULL, qs, NULL, NULL);
    CFRelease(qs);
    if (!q) return NULL;
    CFStringRef scopeStr = CFStringCreateWithFileSystemRepresentation(NULL, scope);
    CFArrayRef arr = CFArrayCreate(NULL, (const void **)&scopeStr, 1, &kCFTypeArrayCallBacks);
    MDQuerySetSearchScope(q, arr, opts);
    CFRelease(arr);
    CFRelease(scopeStr);
    if (matches_support) MDQuerySetMatchesSupportFiles(q, true);
    return q;
}

static const char *result_name(MDQueryRef q, CFIndex idx) {
    MDItemRef item = (MDItemRef)MDQueryGetResultAtIndex(q, idx);
    if (!item) return NULL;
    CFTypeRef name = MDItemCopyAttribute(item, kMDItemFSName);
    if (!name) return NULL;
    static char buf[4][128];
    static int slot = 0;
    char *out = buf[slot++ & 3];
    out[0] = '\0';
    CFStringGetCString((CFStringRef)name, out, 128, kCFStringEncodingUTF8);
    CFRelease(name);
    return out;
}

static CFIndex run_sync(const char *scope, const char *query, OptionBits opts,
                        int matches_support, int *exec_rc) {
    MDQueryRef q = make_query(scope, query, opts, matches_support);
    if (!q) { if (exec_rc) *exec_rc = 0; return -1; }
    Boolean ok = MDQueryExecute(q, kMDQuerySynchronous);
    if (exec_rc) *exec_rc = ok ? 1 : 0;
    CFIndex count = MDQueryGetResultCount(q);
    CFRelease(q);
    return count;
}

int main(void) {
    setbuf(stdout, NULL);
    char root[] = "/tmp/behistun183-spot-XXXXXX";
    if (mkdtemp(root) == NULL) {
        printf("FAILS=1\nBEHISTUN-ISSUE183-EDEN-SPOTLIGHT-DONE\n");
        return 1;
    }
    char visible[512], hidden[512], appdir[512], contents[512], res[512], inside[512];
    snprintf(visible, sizeof(visible), "%s/visible.txt", root);
    snprintf(hidden, sizeof(hidden), "%s/.hidden.txt", root);
    snprintf(appdir, sizeof(appdir), "%s/Sample.app", root);
    snprintf(contents, sizeof(contents), "%s/Contents", appdir);
    snprintf(res, sizeof(res), "%s/Resources", contents);
    snprintf(inside, sizeof(inside), "%s/inside.txt", res);
    write_file(visible, "visible");
    write_file(hidden, "hidden");
    mkdir(appdir, 0755);
    mkdir(contents, 0755);
    mkdir(res, 0755);
    write_file(inside, "inside");

    int rc = 0;
    CFIndex n = run_sync(root, "kMDItemFSName == \"visible.txt\"", 0, 0, &rc);
    ck("sync_exec", rc, 1);
    ck("sync_count", (long)n, 1);

    n = run_sync(root, "kMDItemFSName == \"visible.txt\"", 0xff, 0, &rc);
    ck("scope_options_exec", rc, 1);
    ck("scope_options_count", (long)n, 1);

    n = run_sync(root, "kMDItemFSName == \".hidden.txt\"", 0, 0, &rc);
    ck("hidden_default_count", rc == 1 ? (long)n : -2L, 0);
    n = run_sync(root, "kMDItemFSName == \".hidden.txt\"", 0, 1, &rc);
    ck("hidden_support_count", rc == 1 ? (long)n : -2L, 1);

    n = run_sync(root, "kMDItemFSName == \"inside.txt\"", 0, 0, &rc);
    ck("bundle_default_count", rc == 1 ? (long)n : -2L, 0);
    n = run_sync(root, "kMDItemFSName == \"inside.txt\"", 0, 1, &rc);
    ck("bundle_support_count", rc == 1 ? (long)n : -2L, 1);

    /* Unsupported flags are rejected before the query is marked executed. */
    MDQueryRef uq = make_query(root, "kMDItemFSName == \"visible.txt\"", 0, 0);
    ck("wants_updates_rejected", MDQueryExecute(uq, kMDQueryWantsUpdates) ? 1 : 0, 0);
    ck("fs_translation_rejected",
       MDQueryExecute(uq, kMDQueryAllowFSTranslation) ? 1 : 0, 0);
    ck("flags_not_consumed", MDQueryExecute(uq, kMDQuerySynchronous) ? 1 : 0, 1);
    ck("flags_query_count", (long)MDQueryGetResultCount(uq), 1);
    CFRelease(uq);

    /* Execute at most once. */
    MDQueryRef oq = make_query(root, "kMDItemFSName == \"visible.txt\"", 0, 0);
    ck("oneshot_first", MDQueryExecute(oq, kMDQuerySynchronous) ? 1 : 0, 1);
    ck("oneshot_second", MDQueryExecute(oq, kMDQuerySynchronous) ? 1 : 0, 0);
    ck("oneshot_result", (long)MDQueryGetResultCount(oq), 1);
    const char *oname = result_name(oq, 0);
    ck("oneshot_name", oname && strcmp(oname, "visible.txt") == 0 ? 1 : 0, 1);
    CFRelease(oq);

    /* Asynchronous worker gathers and completes on its own. */
    MDQueryRef aq = make_query(root, "kMDItemFSName == \"visible.txt\"", 0, 0);
    ck("async_start", MDQueryExecute(aq, 0) ? 1 : 0, 1);
    int complete = 0;
    for (int i = 0; i < 500; i++) {
        if (MDQueryIsGatheringComplete(aq)) { complete = 1; break; }
        usleep(10000);
    }
    ck("async_gathering_complete", complete, 1);
    ck("async_result_count", (long)MDQueryGetResultCount(aq), 1);
    ck("async_second_execute", MDQueryExecute(aq, 0) ? 1 : 0, 0);
    const char *aname = result_name(aq, 0);
    ck("async_name", aname && strcmp(aname, "visible.txt") == 0 ? 1 : 0, 1);
    CFRelease(aq);

    unlink(inside);
    rmdir(res);
    rmdir(contents);
    rmdir(appdir);
    unlink(hidden);
    unlink(visible);
    rmdir(root);

    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-SPOTLIGHT-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
