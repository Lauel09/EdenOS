/*
 * IMPL1-sls-probe.c: host/guest parity probe for the SkyLight signatures
 * corrected from the clean-room spec.
 * Clean-room implementation from Docs/specs/skylight-abi-audit.md
 * (interoperability, Indian Copyright Act s52(1)(ab)); no Apple code.
 *
 * Every SLS function is resolved with dlsym and called with the corrected
 * signature; out-parameters are pre-filled with 0xab so the probe can print
 * how many bytes each call wrote.  Only return codes, write widths and
 * machine-independent values are printed, so the host (macOS) and guest
 * (ravynOS) outputs must be byte-identical.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define S(n) dlsym(RTLD_DEFAULT, n)
#define FILL 0xab

static unsigned char buf[5][64];

static void
fill(void)
{
	memset(buf, FILL, sizeof(buf));
}

static int
written(int i)
{
	int n = 0;
	for (size_t k = 0; k < sizeof(buf[i]); k++)
		if (buf[i][k] != FILL)
			n++;
	return n;
}

static void
str(const char *label, CFTypeRef v)
{
	if (v == NULL) {
		printf("%s=NULL\n", label);
		return;
	}
	if (CFGetTypeID(v) == CFStringGetTypeID())
		printf("%s=string len=%ld\n", label, (long)CFStringGetLength(v));
	else if (CFGetTypeID(v) == CFUUIDGetTypeID())
		printf("%s=uuid\n", label);
	else
		printf("%s=other\n", label);
	CFRelease(v);
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("IMPL1-SLS-BEG\n");
	int (*mainc)(void) = S("SLSMainConnectionID");
	unsigned int (*maind)(void) = S("SLMainDisplayID");
	if (mainc == NULL || maind == NULL) {
		printf("no SLSMainConnectionID/SLMainDisplayID\nIMPL1-SLS-END\n");
		return 1;
	}
	int cid = mainc();
	CGDirectDisplayID did = maind();
	int rc, n;
	unsigned int list[64];

	/* _SLSDefaultConnection / _CGSDefaultConnection are functions. */
	int (*sdc)(void) = S("_SLSDefaultConnection");
	int (*cdc)(void) = S("_CGSDefaultConnection");
	printf("SLSDefaultConnection=%d CGSDefaultConnection=%d\n",
	    sdc ? sdc() == cid : -1, cdc ? cdc() == cid : -1);
	printf("SLSSpaceCopySpaces=%s SLSCopySpaces=%s CGSCopySpaces=%s\n",
	    S("SLSSpaceCopySpaces") ? "yes" : "no", S("SLSCopySpaces") ? "yes" : "no",
	    S("CGSCopySpaces") ? "yes" : "no");

	/* Window lists: the 2nd argument is a target connection. */
	int (*onscreen)(int, int, int, unsigned int *, int *) = S("SLSGetOnScreenWindowList");
	int (*wlist)(int, int, int, unsigned int *, int *) = S("SLSGetWindowList");
	int (*wcount)(int, int, int *) = S("SLSGetWindowCount");
	int (*oscount)(int, int, int *) = S("SLSGetOnScreenWindowCount");
	n = 77; rc = onscreen(cid, -1, 64, list, &n);
	printf("OnScreenWindowList(-1) rc=%d n=%d\n", rc, n);
	n = 77; rc = onscreen(cid, cid, 64, list, &n);
	printf("OnScreenWindowList(own) rc=%d n=%d\n", rc, n);
	n = 77; rc = onscreen(cid, 0, 0, list, &n);
	printf("OnScreenWindowList(max0) rc=%d\n", rc);
	n = 77; rc = wlist(cid, cid, 64, list, &n);
	printf("WindowList(own) rc=%d n=%d\n", rc, n);
	n = 77; rc = wlist(cid, -1, 64, list, &n);
	printf("WindowList(-1) rc=%d n=%d\n", rc, n);
	n = 77; rc = wcount(cid, cid, &n);
	printf("WindowCount(own) rc=%d n=%d\n", rc, n);
	n = 77; rc = wcount(cid, -1, &n);
	printf("WindowCount(-1) rc=%d n=%d\n", rc, n);
	n = 77; rc = oscount(cid, -1, &n);
	printf("OnScreenWindowCount(-1) rc=%d n=%d\n", rc, n);

	/* Cursor location: (cid, CGPoint *) -> CGError. */
	int (*curloc)(int, CGPoint *) = S("SLSGetCurrentCursorLocation");
	fill(); rc = curloc(cid, (CGPoint *)buf[0]);
	printf("CurrentCursorLocation rc=%d bytes=%d\n", rc, written(0));

	/* Display getters: (did, out *) -> CGError. */
	int (*dbounds)(CGDirectDisplayID, CGRect *) = S("SLSGetDisplayBounds");
	fill(); rc = dbounds(did, (CGRect *)buf[0]);
	CGRect r; memcpy(&r, buf[0], sizeof(r));
	printf("DisplayBounds rc=%d bytes=%d positive=%d\n", rc, written(0),
	    r.size.width > 0 && r.size.height > 0);
	const char *dgets[] = { "SLSGetDisplayRowBytes", "SLSGetDisplayMenubarHeight",
	    "SLSGetDisplayMaxOpenGLSurfaceSize" };
	for (int i = 0; i < 3; i++) {
		int (*f)(CGDirectDisplayID, void *) = S(dgets[i]);
		fill(); rc = f(did, buf[0]);
		printf("%s rc=%d bytes=%d\n", dgets[i] + 3, rc, written(0));
	}
	fill();
	((int (*)(CGDirectDisplayID, void *))S("SLSGetDisplayMaxOpenGLSurfaceSize"))(did, buf[0]);
	double gl[2]; memcpy(gl, buf[0], sizeof(gl));
	printf("MaxOpenGLSurfaceSize=%.1f,%.1f\n", gl[0], gl[1]);
	int (*duuid)(CGDirectDisplayID, CFTypeRef *) = S("SLSCopyDisplayUUID");
	CFTypeRef u = (CFTypeRef)0x1;
	rc = duuid(did, &u);
	printf("CopyDisplayUUID rc=%d ", rc);
	str("out", u);

	/* Connection-scoped getters: (cid, out *) -> CGError. */
	const char *cgets[] = { "SLSGetActiveMenuBarDrawingStyle",
	    "SLSGetGlobalHotKeyOperatingMode", "SLSGetMenuBarAutohideEnabled",
	    "SLSAreEventsCaptured", "SLSGetBackgroundEventMask",
	    "SLSGetCoalesceEventsMask" };
	for (int i = 0; i < 6; i++) {
		int (*f)(int, void *) = S(cgets[i]);
		fill(); rc = f(cid, buf[0]);
		printf("%s rc=%d bytes=%d\n", cgets[i] + 3, rc, written(0));
	}
	fill();
	((int (*)(int, void *))S("SLSAreEventsCaptured"))(cid, buf[0]);
	printf("AreEventsCaptured=%d\n", buf[0][0]);
	fill();
	rc = ((int (*)(int, void *, void *))S("SLSAreEventsCapturedReturningMask"))(cid,
	    buf[0], buf[1]);
	printf("AreEventsCapturedReturningMask rc=%d bytes=%d,%d\n", rc, written(0),
	    written(1));
	fill();
	rc = ((int (*)(void *))S("SLSGetDebugOptions"))(buf[0]);
	printf("DebugOptions rc=%d bytes=%d\n", rc, written(0));

	/* Managed display copies: (cid, geometry by value) -> UUID string. */
	str("BestManagedDisplayForPoint",
	    ((CFTypeRef (*)(int, CGPoint))S("SLSCopyBestManagedDisplayForPoint"))(cid,
	    CGPointMake(10, 10)));
	str("BestManagedDisplayForRect",
	    ((CFTypeRef (*)(int, CGRect))S("SLSCopyBestManagedDisplayForRect"))(cid,
	    CGRectMake(10, 10, 20, 20)));

	/* Window calls on an unknown window (wid 0). */
	fill();
	rc = ((int (*)(int, unsigned int, void *))S("SLSGetWindowSubLevel"))(cid, 0, buf[0]);
	printf("WindowSubLevel(0)=%d arg3bytes=%d\n", rc, written(0));
	CGPoint origin = CGPointMake(5, 6);
	rc = ((int (*)(int, unsigned int, const CGPoint *))S("SLSMoveWindow"))(cid, 0, &origin);
	printf("MoveWindow(0) rc=%d\n", rc);
	/* SLSGetWindowAutofill's return value is not a CGError (spec 2/4), so
	 * only its write width is compared. */
	fill();
	((int (*)(int, unsigned int, void *))S("SLSGetWindowAutofill"))(cid, 0, buf[0]);
	printf("GetWindowAutofill(0) bytes=%d\n", written(0));
	const char *wgets[] = { "SLSGetWindowResolution", "SLSGetWindowOpacity" };
	for (int i = 0; i < 2; i++) {
		int (*f)(int, unsigned int, void *) = S(wgets[i]);
		fill(); rc = f(cid, 0, buf[0]);
		printf("%s(0) rc=%d bytes=%d\n", wgets[i] + 3, rc, written(0));
	}
	fill();
	rc = ((int (*)(int, unsigned int, void *, void *))S("SLSGetWindowGeometry"))(cid,
	    0, buf[0], buf[1]);
	printf("WindowGeometry(0) rc=%d bytes=%d,%d\n", rc, written(0), written(1));

	printf("IMPL1-SLS-END\n");
	return 0;
}
