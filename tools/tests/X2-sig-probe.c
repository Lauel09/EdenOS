/*
 * X2 typed host signature probe (host-only tool).  Each call is forked so a
 * wrong signature cannot kill the harness.  Declarations are the public/known
 * CGS ABI shapes; we only read the integer return code (host-probe behavior).
 */
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;
typedef unsigned long long u64x;

extern CGSConnectionID CGSMainConnectionID(void);
extern int CGSSetWindowTitle(CGSConnectionID, CGSWindowID, const char *);
extern int CGSGetWindowTags(CGSConnectionID, CGSWindowID, u64x *, unsigned int);
extern int CGSSetWindowTags(CGSConnectionID, CGSWindowID, const u64x *, unsigned int);
extern int CGSClearWindowTags(CGSConnectionID, CGSWindowID, const u64x *, unsigned int);
extern int CGSSetWindowShadowAndRimParameters(CGSConnectionID, CGSWindowID, double, double, double, double, double, unsigned int);
extern int CGSCopyWindowProperty(CGSConnectionID, CGSWindowID, const void *, void **);
extern int CGSSetWindowProperty(CGSConnectionID, CGSWindowID, const void *, const void *);
extern int CGSGetScreenRectForWindow(CGSConnectionID, CGSWindowID, void *);
extern int CGSSetWindowAlpha(CGSConnectionID, CGSWindowID, float);
extern int CGSSetWindowOpacity(CGSConnectionID, CGSWindowID, float);
extern int CGSGetWindowSharingState(CGSConnectionID, CGSWindowID, int *);
extern int CGSSetWindowSharingState(CGSConnectionID, CGSWindowID, int);
extern int CGSGetWindowResolution(CGSConnectionID, CGSWindowID, int *);
extern int CGSSetWindowResolution(CGSConnectionID, CGSWindowID, int);
extern int CGSSetWindowAutofill(CGSConnectionID, CGSWindowID, int);
extern int CGSGetWindowMouseLocation(CGSConnectionID, CGSWindowID, void *);
extern int CGSGetWindowSubLevel(CGSConnectionID, CGSWindowID, int *);
extern int CGSSetWindowSubLevel(CGSConnectionID, CGSWindowID, int);
extern int CGSGetWindowGeometry(CGSConnectionID, CGSWindowID, void *);
extern int CGSGetWindowFlushSeed(CGSConnectionID, CGSWindowID, unsigned int *);
extern int CGSGetWindowSize(CGSConnectionID, CGSWindowID, void *);
extern int CGSGetWindowEventMask(CGSConnectionID, CGSWindowID, int *);
extern int CGSReleaseWindow(CGSConnectionID, CGSWindowID);
extern int CGSGetWindowList(CGSConnectionID, int, void *, int *);
extern int CGSGetOnScreenWindowCount(CGSConnectionID, void *, int *);
extern int CGSGetDisplayList(void *, unsigned int, void *, unsigned int *);
extern int CGSGetActiveDisplayList(unsigned int, void *, unsigned int *);
extern int CGSGetOnlineDisplayList(unsigned int, void *, unsigned int *);
extern int CGSGetDisplaysWithOpenGLDisplayMask(unsigned int, unsigned int, void *, unsigned int *);
extern int CGSGetWindowType(CGSConnectionID, CGSWindowID, int *);
extern int CGSGetZoomParameters(CGSConnectionID, CGSWindowID, void *);

#define TRY(label, expr) do { \
  fflush(stdout); pid_t pid = fork(); \
  if (pid == 0) { alarm(2); int rc = (expr); printf("%s=%d\n", label, rc); fflush(stdout); _exit(0); } \
  int st=0; waitpid(pid,&st,0); \
  if (!(WIFEXITED(st)&&WEXITSTATUS(st)==0)) printf("%s=CRASH(%d)\n", label, st); \
} while (0)

int main(void)
{
    CGSConnectionID cid = CGSMainConnectionID();
    static long scratch[32];
    void *s = scratch;
    u64x tags = 0;
    int iv = -7; unsigned int uv = 7;

    TRY("TITLE", CGSSetWindowTitle(cid, 0, "x"));
    TRY("TAGS0", CGSGetWindowTags(cid, 0, &tags, 0));
    TRY("TAGS_NULL", CGSGetWindowTags(cid, 0, NULL, 0));
    TRY("SETTAGS", CGSSetWindowTags(cid, 0, &tags, 0));
    TRY("CLEARTAGS", CGSClearWindowTags(cid, 0, &tags, 0));
    TRY("SHADOW", CGSSetWindowShadowAndRimParameters(cid, 0, 0,0,0,0,0,0));
    TRY("COPYPROP", CGSCopyWindowProperty(cid, 0, (const void *)"k", s));
    TRY("SETPROP", CGSSetWindowProperty(cid, 0, (const void *)"k", s));
    TRY("SCREENRECT", CGSGetScreenRectForWindow(cid, 0, s));
    TRY("SETALPHA", CGSSetWindowAlpha(cid, 0, 0.5f));
    TRY("SETALPHA_NULLCID", CGSSetWindowAlpha(0, 0, 0.5f));
    TRY("SETOPACITY", CGSSetWindowOpacity(cid, 0, 0.5f));
    TRY("SHARING", CGSGetWindowSharingState(cid, 0, &iv));
    TRY("SETSHARING", CGSSetWindowSharingState(cid, 0, 1));
    TRY("RESOLUTION", CGSGetWindowResolution(cid, 0, &iv));
    TRY("SETRESOLUTION", CGSSetWindowResolution(cid, 0, 1));
    TRY("SETAUTOFILL", CGSSetWindowAutofill(cid, 0, 1));
    TRY("MOUSELOC", CGSGetWindowMouseLocation(cid, 0, s));
    TRY("SUBLEVEL", CGSGetWindowSubLevel(cid, 0, &iv));
    TRY("SETSUBLEVEL", CGSSetWindowSubLevel(cid, 0, 1));
    TRY("GEOMETRY", CGSGetWindowGeometry(cid, 0, s));
    TRY("FLUSHSEED", CGSGetWindowFlushSeed(cid, 0, &uv));
    TRY("SIZE", CGSGetWindowSize(cid, 0, s));
    TRY("EVENTMASK", CGSGetWindowEventMask(cid, 0, &iv));
    TRY("RELEASEWIN", CGSReleaseWindow(cid, 0));
    TRY("WINLIST", CGSGetWindowList(cid, 8, s, &iv));
    TRY("ONSCREENCOUNT", CGSGetOnScreenWindowCount(cid, s, &iv));
    TRY("DISPLAYLIST", CGSGetDisplayList(s, 8, s, &uv));
    TRY("ACTIVEDISPLAYS", CGSGetActiveDisplayList(8, s, &uv));
    TRY("ONLINEDISPLAYS", CGSGetOnlineDisplayList(8, s, &uv));
    TRY("GLMASK", CGSGetDisplaysWithOpenGLDisplayMask(1, 8, s, &uv));
    TRY("TYPE", CGSGetWindowType(cid, 0, &iv));
    TRY("ZOOMPARAMS", CGSGetZoomParameters(cid, 0, s));
    return 0;
}
