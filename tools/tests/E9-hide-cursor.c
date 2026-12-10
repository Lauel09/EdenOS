/* E9: hide the WindowServer arrow before capturing the window content.
 * Uses the clean-room SkyLight ABI (Docs/specs/skylight-abi-audit.md): the
 * cursor functions are the only SLS calls that reach the WS wire protocol.
 * No Apple binary is read or disassembled. */
#include <stdio.h>
extern int SLSMainConnectionID(void);
extern int SLSHideCursor(int);

int main(void)
{
    int cid = SLSMainConnectionID();
    int rc = SLSHideCursor(cid);
    printf("E9-CURSOR-HIDDEN=%d\n", rc);
    fflush(stdout);
    return rc == 0 ? 0 : 1;
}
