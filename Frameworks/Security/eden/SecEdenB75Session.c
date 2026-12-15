// SPDX-License-Identifier: MPL-2.0
/* B75: AuthSession SessionGetInfo and the MDS context entry points.
 * The host's MDS service is unavailable: MDS_Initialize returns 4 and leaves
 * the handle untouched, so no MDS handle can ever exist and the handle-taking
 * entries return the host's CSSMERR_CSSM_INVALID_ADDIN_HANDLE. */
#include "SecEden.h"
#include "Security.h"
#include <unistd.h>
#include <mach/mach.h>
#include <mach/task_info.h>

#define B75_SESSION_INVALID_ID ((OSStatus)100022)
#define B75_MDS_UNAVAILABLE ((CSSM_RETURN)4)
#define B75_MDS_BAD_HANDLE ((CSSM_RETURN)-2147417855)

static SecuritySessionId
b75_self_session(void)
{
    audit_token_t token;
    mach_msg_type_number_t count = TASK_AUDIT_TOKEN_COUNT;
    if (task_info(mach_task_self(), TASK_AUDIT_TOKEN,
            (task_info_t)&token, &count) == KERN_SUCCESS)
        return (SecuritySessionId)token.val[6];
    return (SecuritySessionId)getsid(0);
}

static SessionAttributeBits
b75_self_attributes(void)
{
    SessionAttributeBits bits = 0;
    if (geteuid() == 0)
        bits |= sessionIsRoot;
    if (isatty(STDIN_FILENO) || isatty(STDOUT_FILENO) || isatty(STDERR_FILENO))
        bits |= sessionHasTTY;
    return bits;
}

OSStatus
SessionGetInfo(SecuritySessionId session, SecuritySessionId *sessionId,
    SessionAttributeBits *attributes)
{
    SecuritySessionId self = b75_self_session();
    if (session == callerSecuritySession)
        session = self;
    if (session == noSecuritySession || session != self)
        return B75_SESSION_INVALID_ID;
    if (sessionId)
        *sessionId = self;
    if (attributes)
        *attributes = b75_self_attributes();
    return 0;
}

CSSM_RETURN
MDS_Initialize(const CSSM_GUID *pCallerGuid, const CSSM_MEMORY_FUNCS *pMemoryFunctions,
    MDS_FUNCS_PTR pDlFunctions, MDS_HANDLE *hMds)
{
    (void)pCallerGuid;
    (void)pMemoryFunctions;
    (void)pDlFunctions;
    (void)hMds;
    return B75_MDS_UNAVAILABLE;
}

CSSM_RETURN
MDS_Terminate(MDS_HANDLE MdsHandle)
{
    (void)MdsHandle;
    return B75_MDS_BAD_HANDLE;
}

CSSM_RETURN
MDS_Install(MDS_HANDLE MdsHandle)
{
    (void)MdsHandle;
    return B75_MDS_BAD_HANDLE;
}

CSSM_RETURN
MDS_Uninstall(MDS_HANDLE MdsHandle)
{
    (void)MdsHandle;
    return B75_MDS_BAD_HANDLE;
}
