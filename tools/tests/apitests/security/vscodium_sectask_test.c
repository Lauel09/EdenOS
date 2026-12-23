// SPDX-License-Identifier: MPL-2.0
/*
 * Differential parity probe for APP-VSCODIUM-SECURITY-1
 * (Security.framework _SecTaskGetCodeSignStatus).
 *
 * Must compile and pass with FAILS=0 against host macOS Security.framework
 * first, then produce identical output on EdenOS arm64 HVF.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct __SecTask *SecTaskRef;

extern CFTypeID SecTaskGetTypeID(void);
extern SecTaskRef SecTaskCreateFromSelf(CFAllocatorRef allocator);
extern SecTaskRef SecTaskCreateWithAuditToken(CFAllocatorRef allocator, audit_token_t token);
extern uint32_t SecTaskGetCodeSignStatus(SecTaskRef task);

#define TEST_CS_VALID 0x00000001u

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
}

int main(void) {
    /* 1. Exported symbol lookup via dlsym. */
    void *sym = dlsym(RTLD_DEFAULT, "SecTaskGetCodeSignStatus");
    check("dlsym_present", sym != NULL);

    /* 2. SecTaskGetTypeID and SecTaskCreateFromSelf. */
    CFTypeID tid = SecTaskGetTypeID();
    check("type_id_nonzero", tid != 0);

    SecTaskRef self = SecTaskCreateFromSelf(kCFAllocatorDefault);
    check("self_nonnull", self != NULL);
    if (self != NULL) {
        check("self_type_matches", CFGetTypeID(self) == tid);
        uint32_t st1 = SecTaskGetCodeSignStatus(self);
        uint32_t st2 = SecTaskGetCodeSignStatus(self);
        check("self_cs_valid", (st1 & TEST_CS_VALID) != 0);
        check("self_idempotent", st1 == st2);

        /* 3. SecTaskCreateWithAuditToken for current process. */
        audit_token_t tok;
        memset(&tok, 0, sizeof(tok));
        mach_msg_type_number_t cnt = TASK_AUDIT_TOKEN_COUNT;
        kern_return_t kr = task_info(mach_task_self(), TASK_AUDIT_TOKEN, (task_info_t)&tok, &cnt);
        check("task_info_audit_ok", kr == KERN_SUCCESS);
        if (kr == KERN_SUCCESS) {
            SecTaskRef t_tok = SecTaskCreateWithAuditToken(kCFAllocatorDefault, tok);
            check("self_tok_nonnull", t_tok != NULL);
            if (t_tok != NULL) {
                check("self_tok_type_matches", CFGetTypeID(t_tok) == tid);
                uint32_t st_tok = SecTaskGetCodeSignStatus(t_tok);
                check("self_tok_cs_valid", (st_tok & TEST_CS_VALID) != 0);
                check("self_tok_matches_self", st_tok == st1);
                CFRelease(t_tok);
            }
        }
        CFRelease(self);
    }

    /* 4. Nonexistent / invalid PIDs via audit token must return 0. */
    audit_token_t bad;
    memset(&bad, 0, sizeof(bad));
    bad.val[5] = 999999u;
    SecTaskRef t_bad = SecTaskCreateWithAuditToken(kCFAllocatorDefault, bad);
    check("bad_pid_task_nonnull", t_bad != NULL);
    if (t_bad != NULL) {
        check("bad_pid_status_zero", SecTaskGetCodeSignStatus(t_bad) == 0);
        CFRelease(t_bad);
    }

    audit_token_t zero;
    memset(&zero, 0, sizeof(zero));
    SecTaskRef t_zero = SecTaskCreateWithAuditToken(kCFAllocatorDefault, zero);
    check("zero_pid_task_nonnull", t_zero != NULL);
    if (t_zero != NULL) {
        check("zero_pid_status_zero", SecTaskGetCodeSignStatus(t_zero) == 0);
        CFRelease(t_zero);
    }

    audit_token_t neg;
    memset(&neg, 0, sizeof(neg));
    neg.val[5] = (uint32_t)-1;
    SecTaskRef t_neg = SecTaskCreateWithAuditToken(kCFAllocatorDefault, neg);
    check("neg_pid_task_nonnull", t_neg != NULL);
    if (t_neg != NULL) {
        check("neg_pid_status_zero", SecTaskGetCodeSignStatus(t_neg) == 0);
        CFRelease(t_neg);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-SECURITY-PROBE-DONE\n");
    return g_fails ? 1 : 0;
}
