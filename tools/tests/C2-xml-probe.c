/* C2 item 2 probe: parse a small XML string, print the root name and an
 * XPath result.  Output is compared byte-for-byte between the Apple host and
 * the guest.
 */
#include <stdio.h>
#include <string.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xpath.h>

int main(void)
{
	static const char doc[] =
		"<?xml version=\"1.0\"?><root><item id=\"7\">hello</item>"
		"<item id=\"9\">world</item></root>";
	xmlDocPtr d;
	xmlNodePtr root;
	xmlXPathContextPtr ctx;
	xmlXPathObjectPtr obj;
	xmlNodeSetPtr set;
	char buf[64];
	size_t n;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C2XML-BEG\n");
	printf("version=%s\n", LIBXML_DOTTED_VERSION);
	d = xmlReadMemory(doc, (int)strlen(doc), "c2probe.xml", NULL, 0);
	printf("parse=%s\n", d ? "OK" : "FAIL");
	if (!d) { printf("C2XML-END\n"); return 1; }
	root = xmlDocGetRootElement(d);
	printf("root=%s\n", root && root->name ? (const char *)root->name : "(none)");
	ctx = xmlXPathNewContext(d);
	obj = ctx ? xmlXPathEvalExpression((const xmlChar *)"//item/@id", ctx) : NULL;
	printf("xpath=%s\n", obj ? "OK" : "FAIL");
	if (obj && obj->type == XPATH_NODESET) {
		set = obj->nodesetval;
		printf("count=%d\n", set ? set->nodeNr : 0);
		if (set && set->nodeNr > 0) {
			xmlChar *s = xmlNodeListGetString(d, set->nodeTab[0]->children, 1);
			snprintf(buf, sizeof(buf), "%s", s ? (const char *)s : "(null)");
			if (s) xmlFree(s);
			printf("first=%s\n", buf);
		}
	}
	n = 0;
	if (obj) { xmlXPathFreeObject(obj); n++; }
	if (ctx) { xmlXPathFreeContext(ctx); n++; }
	printf("freed=%zu\n", n);
	xmlFreeDoc(d);
	printf("C2XML-END\n");
	return 0;
}
