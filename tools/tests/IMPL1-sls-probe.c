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
#include <math.h>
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

/* The host reports 0x10000003 in some sessions for otherwise unrelated
 * SLS calls; that value is an observed session status, not a CGError constant
 * (spec 6).  Normalize it so only ABI facts are compared. */
static const char *
normrc(int rc)
{
	switch (rc) {
	case 0: return "0";
	case 1000: return "1000";
	case 1001: return "1001";
	case 1003: return "1003";
	case 1006: return "1006";
	default: return "other";
	}
}

static void
cfstrbytes(const char *label, CFStringRef s)
{
	char b[128];
	if (s == NULL || CFGetTypeID(s) != CFStringGetTypeID() ||
	    !CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8))
		printf("%s=?\n", label);
	else
		printf("%s=%s\n", label, b);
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
	/* SLSGetWindowAutofill has no return value (spec 6.1); only its write
	 * width is compared. */
	fill();
	((void (*)(int, unsigned int, void *))S("SLSGetWindowAutofill"))(cid, 0, buf[0]);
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

	/* ---------- s9 settled ABI rows (spec 6.1 / 6.2) ---------- */
	/* FrameBounds: exactly 2 integer args; a 3rd pointer is untouched. */
	fill();
	((void (*)(int, unsigned int, void *))S("SLSGetWindowFrameBounds"))(cid, 0, buf[0]);
	printf("FrameBounds arg3bytes=%d\n", written(0));
	/* WindowSize: one integer arg, CGSize returned by value (no out-param). */
	printf("GetWindowSize=%s\n", S("SLSGetWindowSize") ? "byvalue" : "missing");
	/* LayerContext: 2 args, pointer return, 3rd pointer untouched. */
	fill();
	{ void *(*f)(int, unsigned int) = S("SLSGetWindowLayerContext");
	  printf("GetWindowLayerContext ptr=%s arg3bytes=%d\n",
	      f && f(cid, 0) != NULL ? "nonnull" : "null", written(0)); }
	/* ResizeState: no args, constant 1006 (kCGErrorNotImplemented). */
	printf("WindowResizeState=%d\n",
	    ((int (*)(void))S("SLSGetWindowResizeState"))());
	/* ZoomParameters: (cid, XY[2], &scale, &flag); null args -> 1000. */
	{ int (*f)(int, double *, double *, bool *) = S("SLSGetZoomParameters");
	  double xy[2], sc; bool fl;
	  printf("ZoomParameters rc=%d nullrc=%d\n", f(cid, xy, &sc, &fl),
	      f(cid, NULL, &sc, &fl)); }
	/* EventTapTimeout: double return, no args (host 1.0). */
	printf("EventTapTimeout=%.1f\n", ((double (*)(void))S("SLSGetEventTapTimeout"))());
	/* CurrentMouseButtonState: (int, uint32_t *) writes exactly 4 bytes. */
	fill();
	rc = ((int (*)(int, unsigned int *))S("SLSGetCurrentMouseButtonState"))(0,
	    (unsigned int *)buf[0]);
	printf("CurrentMouseButtonState rc=%d bytes=%d\n", rc, written(0));
	/* DisplayBrightness: (float, did) with no out-param; status normalized. */
	printf("DisplayBrightness rc=%s\n",
	    normrc(((int (*)(float, CGDirectDisplayID))S("SLSGetDisplayBrightness"))
	        (1.0f, did)));
	/* HeldWindowRights: 5 args, three 32-bit outs; status normalized. */
	fill();
	rc = ((int (*)(int, int, void *, void *, void *))
	    S("SLSConnectionGetHeldWindowRights"))(cid, 0, buf[0], buf[1], buf[2]);
	printf("HeldWindowRights rc=%s bytes=%d,%d,%d\n", normrc(rc),
	    written(0), written(1), written(2));
	/* LoginName: char * arg, NUL written at [0]; status normalized. */
	fill();
	rc = ((int (*)(char *))S("SLSGetLoginName"))((char *)buf[0]);
	printf("LoginName wrote=%d rc=%s\n", buf[0][0] != FILL, normrc(rc));
	/* Shadow/rim: five 32-bit outs. */
	fill();
	rc = ((int (*)(int, unsigned int, void *, void *, void *, void *, void *))
	    S("SLSGetWindowShadowAndRimParameters"))(cid, 0, buf[0], buf[1], buf[2],
	    buf[3], buf[4]);
	printf("ShadowRim rc=%d bytes=%d,%d,%d,%d,%d\n", rc,
	    written(0), written(1), written(2), written(3), written(4));
	/* FlushWindow: 4 args, wid 0 -> 1000. */
	{ CGRect fr = CGRectMake(0, 0, 0, 0);
	  rc = ((int (*)(int, unsigned int, void *, CGRect))S("SLSFlushWindow"))
	      (cid, 0, NULL, fr);
	  printf("FlushWindow rc=%d\n", rc); }
	/* Display getters: report only polarity / width facts -- the guest
	 * framebuffer is 1280x800 while the host display is 1920x1080. */
	{ bool (*bp)(CGDirectDisplayID) = (bool (*)(CGDirectDisplayID))S("SLDisplayIsMain");
	  bool (*ba)(CGDirectDisplayID) = (bool (*)(CGDirectDisplayID))S("SLDisplayIsActive");
	  bool (*bo)(CGDirectDisplayID) = (bool (*)(CGDirectDisplayID))S("SLDisplayIsOnline");
	  bool (*bb)(CGDirectDisplayID) = (bool (*)(CGDirectDisplayID))S("SLDisplayIsBuiltin");
	  bool (*bs)(CGDirectDisplayID) = (bool (*)(CGDirectDisplayID))S("SLDisplayIsAsleep");
	  bool (*bc)(CGDirectDisplayID) = (bool (*)(CGDirectDisplayID))S("SLDisplayIsCaptured");
	  printf("DisplayPredicates=%d%d%d%d%d%d\n", bp(did), ba(did), bo(did),
	      bb(did), bs(did), bc(did)); }
	{ int (*f)(CGDirectDisplayID) = (int (*)(CGDirectDisplayID))S("SLDisplayBitsPerPixel");
	  int (*g)(CGDirectDisplayID) = (int (*)(CGDirectDisplayID))S("SLDisplayBitsPerSample");
	  int (*h)(CGDirectDisplayID) = (int (*)(CGDirectDisplayID))S("SLDisplaySamplesPerPixel");
	  printf("DisplaySampleSizes=%d,%d,%d\n", f(did), g(did), h(did)); }
	printf("DisplayBytesPerRow positive=%d\n",
	    ((size_t (*)(CGDirectDisplayID))S("SLDisplayBytesPerRow"))(did) > 0);
	/* Integer rect helpers: each 64-bit arg packs (x in low, y in high). */
	{ unsigned long long a0 = 0ULL, a1 = 0x0000000a0000000aULL;
	  int A[4] = {0,0,10,10}, B[4] = {5,5,10,10}, O[4] = {-1,-1,-1,-1};
	  printf("BoundsEqual=%d\n",
	      ((bool (*)(unsigned long long, unsigned long long,
	          unsigned long long, unsigned long long))
	          S("SLSBoundsEqualToBounds"))(a0, a1, a0, a1));
	  printf("BoundsIntersection rc=%d out=%d,%d,%d,%d\n",
	      ((bool (*)(const int (*)[4], const int (*)[4], int (*)[4]))
	          S("SLSBoundsIntersection"))(&A, &B, &O), O[0], O[1], O[2], O[3]);
	  printf("BoundsUnion=%s\n", S("SLSBoundsUnion") ? "byvalue" : "missing"); }
	((void (*)(void))S("SLSConnectionBarrier"))();
	printf("ConnectionHasValidPort=%d\n",
	    ((bool (*)(unsigned int))S("SLSConnectionHasValidPort"))(cid));

	/* ---------- skylight-missing-1.md rows 1-25 ---------- */
	printf("AppearanceThemeLegacy=%d\n",
	    ((int (*)(void))S("SLSGetAppearanceThemeLegacy"))());
	/* Row 2 cannot be called on the host -- every plausible shape crashed;
	 * its export presence is checked instead (see handoff spec gaps). */
	printf("DisplayAppleThemeLegacyRect=%s\n",
	    S("SLSGetDisplayAppleThemeLegacyRect") ? "present" : "missing");
	{ CFStringRef uuid = ((CFTypeRef (*)(int, CGPoint))
	      S("SLSCopyBestManagedDisplayForPoint"))(cid, CGPointMake(10, 10));
	  printf("MenuBarUsesRTLLayoutLegacy=%d\n",
	      ((bool (*)(CFStringRef))S("SLSGetMenuBarUsesRTLLayoutOnDisplayLegacy"))(uuid));
	  fill();
	  rc = ((int (*)(CFStringRef, unsigned int *))
	      S("SLSGetMenuBarVisibilityOverrideOnDisplay"))(uuid, (unsigned int *)buf[0]);
	  printf("MenuBarVisibilityOverride rc=%d bytes=%d\n", rc, written(0));
	  if (uuid != NULL) CFRelease(uuid); }
	fill();
	rc = ((int (*)(unsigned long long, unsigned long long *))
	    S("SLSGetSpaceNeedsSafeAperture"))(1ULL, (unsigned long long *)buf[0]);
	printf("SpaceNeedsSafeAperture rc=%d bytes=%d\n", rc, written(0));
	printf("SystemUIHasRTLDirectionLegacy=%d\n",
	    ((bool (*)(void))S("SLSGetSystemUIHasRTLDirectionLegacy"))());
	fill();
	rc = ((int (*)(unsigned long long *))S("SLSGetUnifiedKeyMapping"))
	    ((unsigned long long *)buf[0]);
	printf("UnifiedKeyMapping rc=%d bytes=%d\n", rc, written(0));
	{ /* Only the width is defined on the host (spec R2: second word
	   * unwritten), and it is WindowServer session state (R5): print its
	   * machine-independent properties, not a cross-machine value. */
	  CGSize sa = ((CGSize (*)(void))S("SLSStatusBarGetRequiredSpace"))();
	  CGSize sb = ((CGSize (*)(void))S("SLSStatusBarGetRequiredSpace"))();
	  printf("StatusBarRequiredSpace w=%.0f finite=%d integral=%d stable=%d nonneg=%d\n",
	      sa.width, isfinite(sa.width) ? 1 : 0,
	      sa.width == floor(sa.width) ? 1 : 0,
	      sa.width == sb.width ? 1 : 0, sa.width >= 0 ? 1 : 0); }
	{ const char *keys[] = { "kSLMenuBarIsRevealedKey", "kSLMenuBarRevealDurationKey",
	      "kSLSMenuBarHasHiddenUserspaceBarKey", "kSLSMenuBarIncreasedContrast",
	      "kSLSMenuBarRTLKey", "kSLSMenuBarReduceTransparency" };
	  for (int i = 0; i < 6; i++) {
	      CFStringRef *p = S(keys[i]);
	      char label[80]; snprintf(label, sizeof(label), "key%d", i + 1);
	      cfstrbytes(label, p != NULL ? *p : NULL);
	  } }
	fill();
	rc = ((int (*)(float, unsigned int *))S("SLAcquireDisplayFadeReservation"))
	    (0.5f, (unsigned int *)buf[0]);
	printf("AcquireDisplayFade rc=%d bytes=%d\n", rc, written(0));
	((void (*)(int))S("SLAssociateMouseAndMouseCursorPosition"))(1);
	printf("SLAssociateMouse=called\n");
	fill();
	rc = ((int (*)(void **))S("SLBeginDisplayConfiguration"))((void **)buf[0]);
	printf("BeginDisplayConfig rc=%d bytes=%d nonzero=%d\n", rc, written(0),
	    *(unsigned long long *)buf[0] != 0);
	/* Rows 18-25: host calls with synthetic config tokens crash (no valid
	 * WindowServer configuration is available to this probe), so only export
	 * presence is compared.  Spec settles their argument counts/register
	 * classes; their implementations are in SkyLight.c. */
	printf("ConfigAPI=%s%s%s%s%s%s%s%s\n",
	    S("SLCancelDisplayConfiguration") ? "1" : "0",
	    S("SLCaptureAllDisplays") ? "1" : "0",
	    S("SLCaptureAllDisplaysWithOptions") ? "1" : "0",
	    S("SLCompleteDisplayConfiguration") ? "1" : "0",
	    S("SLConfigureDisplayFadeEffect") ? "1" : "0",
	    S("SLConfigureDisplayMirrorOfDisplay") ? "1" : "0",
	    S("SLConfigureDisplayMode") ? "1" : "0",
	    S("SLConfigureDisplayOrigin") ? "1" : "0");

	printf("IMPL1-SLS-END\n");
	return 0;
}
