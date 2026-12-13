/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <string.h>
#include <xpc/xpc.h>

extern xpc_object_t xpc_create_from_plist(uint8_t *buf, size_t length);
extern xpc_object_t eden_xpc_create_from_plist(uint8_t *buf, size_t length);

static const char *p1 =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n"
    "<dict>\n"
    "  <!-- comment -->\n"
    "  <key>Label</key><string>com.eden.b14.agent</string>\n"
    "  <key>ProgramArguments</key>\n"
    "  <array><string>/bin/sh</string><string>/tmp/B14/fixture.sh</string></array>\n"
    "  <key>RunAtLoad</key><true/>\n"
    "  <key>KeepAlive</key><false/>\n"
    "  <key>ExitTimeOut</key><integer>5</integer>\n"
    "  <key>Neg</key><integer>-42</integer>\n"
    "  <key>Scale</key><real>2.5</real>\n"
    "  <key>Blob</key><data>SGVsbG8=</data>\n"
    "  <key>Esc</key><string>a&amp;b&lt;c&gt;&quot;d&apos;</string>\n"
    "  <key>EmptyDict</key><dict/>\n"
    "  <key>EmptyArr</key><array/>\n"
    "  <key>EmptyStr</key><string/>\n"
    "</dict>\n"
    "</plist>\n";

static int
check_pair(const char *name, const char *xml)
{
	xpc_object_t h = xpc_create_from_plist((uint8_t *)(uintptr_t)xml, strlen(xml));
	xpc_object_t e = eden_xpc_create_from_plist((uint8_t *)(uintptr_t)xml, strlen(xml));
	if ((h == NULL) != (e == NULL)) {
		printf("FAIL %s null mismatch h=%p e=%p\n", name, (void *)h, (void *)e);
		return 1;
	}
	if (h == NULL) {
		printf("PASS %s NULL\n", name);
		return 0;
	}
	if (!xpc_equal(h, e)) {
		printf("FAIL %s xpc_equal=0\n", name);
		return 1;
	}
	printf("PASS %s equal\n", name);
	xpc_release(h);
	xpc_release(e);
	return 0;
}

int
main(void)
{
	int err = 0;
	err += check_pair("valid_agent", p1);
	err += check_pair("bare_dict", "<dict><key>A</key><true/></dict>");
	err += check_pair("bad_xml", "<plist><dict><key>A</key></dict></plist>");
	err += check_pair("empty_plist", "<plist version=\"1.0\"/>");
	err += check_pair("truncated", "<plist><dict>");
	return err ? 1 : 0;
}
