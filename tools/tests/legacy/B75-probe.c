// SPDX-License-Identifier: MPL-2.0
/* B75 probe: SessionGetInfo (caller session id/attributes, invalid ids leave
 * the outputs untouched) and the MDS context entries (the host has no MDS
 * service, so Initialize returns 4 without a handle and every handle-taking
 * entry returns CSSMERR_CSSM_INVALID_ADDIN_HANDLE).
 * Only stable facts are printed, never a concrete session id or attribute set.
 * Host golden: tools/tests/B75-probe.host.txt (two identical runs). */
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(void) { sec_test_disable_ui();
    SecuritySessionId sid = 12345, sid2 = 0;
    SessionAttributeBits attrs = 0xdead;
    OSStatus st;

    st = SessionGetInfo(callerSecuritySession, &sid, &attrs);
    (void)SessionGetInfo(callerSecuritySession, &sid2, NULL);
    printf("session self st=%d sid_ok=%d stable=%d\n", (int)st,
           sid != 0 && sid != (SecuritySessionId)-1 && sid != (SecuritySessionId)-2,
           sid == sid2);
    printf("session self root_bit_matches_euid=%d\n",
           ((attrs & sessionIsRoot) != 0) == (geteuid() == 0));

    st = SessionGetInfo(callerSecuritySession, NULL, NULL);
    printf("session self null outs st=%d\n", (int)st);

    sid = 7; attrs = 0xdead;
    st = SessionGetInfo(noSecuritySession, &sid, &attrs);
    printf("session zero st=%d sid=%u attrs=0x%x\n", (int)st, (unsigned)sid, (unsigned)attrs);

    sid = 7; attrs = 0xdead;
    st = SessionGetInfo((SecuritySessionId)-3, &sid, &attrs);
    printf("session -3 st=%d sid=%u attrs=0x%x\n", (int)st, (unsigned)sid, (unsigned)attrs);

    st = SessionGetInfo(noSecuritySession, NULL, NULL);
    printf("session zero null outs st=%d\n", (int)st);

    CSSM_GUID guid;
    memset(&guid, 0, sizeof(guid));
    MDS_HANDLE h = 0xdead;
    CSSM_RETURN cr = MDS_Initialize(&guid, NULL, NULL, &h);
    printf("mds init cr=%d h=0x%x\n", (int)cr, (unsigned)h);

    char funcs[256];
    memset(funcs, 0, sizeof(funcs));
    h = 0xdead;
    cr = MDS_Initialize(&guid, NULL, (MDS_FUNCS_PTR)funcs, &h);
    printf("mds init funcs cr=%d h=0x%x\n", (int)cr, (unsigned)h);

    cr = MDS_Initialize(NULL, NULL, NULL, NULL);
    printf("mds init null cr=%d\n", (int)cr);

    printf("mds terminate zero=%d\n", (int)MDS_Terminate(0));
    printf("mds terminate invalid=%d\n", (int)MDS_Terminate(0x1234));
    printf("mds install invalid=%d\n", (int)MDS_Install(0x1234));
    printf("mds uninstall zero=%d\n", (int)MDS_Uninstall(0));
    return 0;
}
