/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific Process Manager failure behavior (#183):
 * GetFrontProcess returns an error (not the caller) when SkyLightServer gives
 * no answer, and IsProcessVisible returns false when the lookup fails.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <HIServices/HIServices.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_active_rc = 1000;
static int g_active_pid = 0;
static int g_hidden_rc = 1000;
static int g_hidden_value = 0;

/* dlsym(RTLD_DEFAULT, ...) in HIServices resolves these first. */
__attribute__((visibility("default")))
int SLSGetActivePID(int *outPid) {
    if (outPid != NULL) *outPid = g_active_pid;
    return g_active_rc;
}

__attribute__((visibility("default")))
int SLSGetProcessHidden(int pid, int *hidden) {
    (void)pid;
    if (hidden != NULL) *hidden = g_hidden_value;
    return g_hidden_rc;
}

__attribute__((visibility("default")))
int SLSSetProcessHidden(int pid, int hidden) {
    (void)pid;
    (void)hidden;
    return 1000;
}

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

int main(void) {
    setbuf(stdout, NULL);
    ProcessSerialNumber psn, self;
    memset(&psn, 0x5a, sizeof(psn));
    memset(&self, 0, sizeof(self));
    ck("self_psn", (long)GetProcessForPID(getpid(), &self), 0);

    g_active_rc = 1000;
    g_active_pid = getpid();
    OSErr e = GetFrontProcess(&psn);
    ck("front_server_error", e != 0 ? 1 : 0, 1);
    ck("front_param_null", (long)GetFrontProcess(NULL), (long)paramErr);

    g_active_rc = 0;
    g_active_pid = 0;
    e = GetFrontProcess(&psn);
    ck("front_empty_pid_error", e != 0 ? 1 : 0, 1);

    g_active_rc = 0;
    g_active_pid = getpid();
    e = GetFrontProcess(&psn);
    ck("front_ok", (long)e, 0);
    pid_t got_pid = -1;
    ck("front_pid_lookup", (long)GetProcessPID(&psn, &got_pid), 0);
    ck("front_pid_self", got_pid == getpid() ? 1 : 0, 1);

    g_hidden_rc = 1000;
    g_hidden_value = 0;
    ck("visible_lookup_error_false", IsProcessVisible(&self) ? 1 : 0, 0);

    g_hidden_rc = 0;
    g_hidden_value = 0;
    ck("visible_shown_true", IsProcessVisible(&self) ? 1 : 0, 1);

    g_hidden_rc = 0;
    g_hidden_value = 1;
    ck("visible_hidden_false", IsProcessVisible(&self) ? 1 : 0, 0);
    ck("visible_null_false", IsProcessVisible(NULL) ? 1 : 0, 0);

    ck("showhide_server_error", ShowHideProcess(&self, false) != 0 ? 1 : 0, 1);

    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-PMFAIL-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
