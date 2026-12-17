/* SPDX-License-Identifier: MPL-2.0 */
/*
 * defaults - read and write user preferences (EdenOS).
 * Domains are property lists in ~/Library/Preferences, accessed through
 * CFPreferences; output uses the old-style property list format of
 * Apple defaults(1).
 */

#include <CoreFoundation/CoreFoundation.h>
#include <err.h>
#include <errno.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void
print_indent(int n)
{
	while (n-- > 0)
		putchar(' ');
}

static int
needs_quotes(const char *s)
{
	size_t i;

	if (s[0] == '\0')
		return 1;
	for (i = 0; s[i] != '\0'; i++) {
		if (strchr(" \t\n(){}[]<>=;,\"\\", s[i]) != NULL)
			return 1;
	}
	return 0;
}

static void print_value(CFPropertyListRef v, int indent, int top);

static void
print_string(CFStringRef s, int top)
{
	const char *c = CFStringGetCStringPtr(s, kCFStringEncodingUTF8);
	char buf[4096];

	if (c == NULL) {
		if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8))
			buf[0] = '\0';
		c = buf;
	}
	if (top || !needs_quotes(c))
		printf("%s", c);
	else
		printf("\"%s\"", c);
}

static void
print_date(CFDateRef d, int top)
{
	CFAbsoluteTime at = CFDateGetAbsoluteTime(d);
	time_t t = (time_t)(at + kCFAbsoluteTimeIntervalSince1970);
	struct tm tm;
	char buf[64];

	localtime_r(&t, &tm);
	strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S %z", &tm);
	if (top)
		printf("%s", buf);
	else
		printf("\"%s\"", buf);
}

static void
print_data(CFDataRef d)
{
	const UInt8 *p = CFDataGetBytePtr(d);
	CFIndex n = CFDataGetLength(d), i;

	printf("{length = %ld, bytes = 0x", (long)n);
	for (i = 0; i < n; i++)
		printf("%02x", p[i]);
	printf("}");
}

static void
print_value(CFPropertyListRef v, int indent, int top)
{
	CFTypeID t;

	if (v == NULL) {
		printf("<null>");
		return;
	}
	t = CFGetTypeID(v);
	if (t == CFStringGetTypeID()) {
		print_string(v, top);
	} else if (t == CFNumberGetTypeID()) {
		double dv;
		long long ll;

		if (CFNumberIsFloatType(v)) {
			CFNumberGetValue(v, kCFNumberDoubleType, &dv);
			if (top)
				printf("%g", dv);
			else
				printf("\"%g\"", dv);
		} else {
			CFNumberGetValue(v, kCFNumberLongLongType, &ll);
			printf("%lld", ll);
		}
	} else if (t == CFBooleanGetTypeID()) {
		printf("%s", CFBooleanGetValue(v) ? "1" : "0");
	} else if (t == CFDataGetTypeID()) {
		print_data(v);
	} else if (t == CFDateGetTypeID()) {
		print_date(v, top);
	} else if (t == CFArrayGetTypeID()) {
		CFIndex i, n = CFArrayGetCount(v);

		printf("(\n");
		for (i = 0; i < n; i++) {
			CFPropertyListRef e = CFArrayGetValueAtIndex(v, i);
			CFTypeID et = CFGetTypeID(e);

			print_indent(indent + 4);
			if (et == CFArrayGetTypeID() || et == CFDictionaryGetTypeID()) {
				print_value(e, indent + 4, 0);
			} else {
				print_value(e, indent + 4, 0);
			}
			printf("%s\n", i + 1 < n ? "," : "");
		}
		print_indent(indent);
		printf(")");
	} else if (t == CFDictionaryGetTypeID()) {
		CFIndex i, n = CFDictionaryGetCount(v);
		CFStringRef *keys = malloc(sizeof(*keys) * (size_t)n);
		CFPropertyListRef *vals = malloc(sizeof(*vals) * (size_t)n);

		CFDictionaryGetKeysAndValues(v, (const void **)keys, (const void **)vals);
		for (i = 1; i < n; i++) {
			CFStringRef k = keys[i];
			CFPropertyListRef val = vals[i];
			CFIndex j = i - 1;

			while (j >= 0 && CFStringCompare(keys[j], k, 0) == kCFCompareGreaterThan) {
				keys[j + 1] = keys[j];
				vals[j + 1] = vals[j];
				j--;
			}
			keys[j + 1] = k;
			vals[j + 1] = val;
		}
		printf("{\n");
		for (i = 0; i < n; i++) {
			CFTypeID vt = CFGetTypeID(vals[i]);

			print_indent(indent + 4);
			print_string(keys[i], 0);
			printf(" = ");
			if (vt == CFArrayGetTypeID() || vt == CFDictionaryGetTypeID()) {
				printf("    ");
				print_value(vals[i], indent + 4, 0);
			} else {
				print_value(vals[i], indent + 4, 0);
			}
			printf(";\n");
		}
		print_indent(indent);
		printf("}");
		free(keys);
		free(vals);
	} else {
		printf("<unknown>");
	}
}

static CFStringRef
copy_domain(const char *name)
{
	return CFStringCreateWithCString(NULL, name, kCFStringEncodingUTF8);
}

static CFPropertyListRef
parse_value(int argc, char *argv[], int *used)
{
	const char *a = argv[0];

	*used = 1;
	if (strcmp(a, "-string") == 0 && argc > 1) {
		*used = 2;
		return CFStringCreateWithCString(NULL, argv[1], kCFStringEncodingUTF8);
	}
	if (strcmp(a, "-int") == 0 && argc > 1) {
		long long ll = strtoll(argv[1], NULL, 0);
		*used = 2;
		return CFNumberCreate(NULL, kCFNumberLongLongType, &ll);
	}
	if (strcmp(a, "-float") == 0 && argc > 1) {
		double d = strtod(argv[1], NULL);
		*used = 2;
		return CFNumberCreate(NULL, kCFNumberDoubleType, &d);
	}
	if (strcmp(a, "-bool") == 0 && argc > 1) {
		const char *b = argv[1];
		int v = strcmp(b, "YES") == 0 || strcmp(b, "TRUE") == 0 ||
		    strcmp(b, "true") == 0 || strcmp(b, "1") == 0;
		*used = 2;
		return v ? kCFBooleanTrue : kCFBooleanFalse;
	}
	if (strcmp(a, "-data") == 0 && argc > 1) {
		const char *h = argv[1];
		size_t n = strlen(h) / 2, i;
		unsigned char *bytes = malloc(n + 1);
		CFDataRef d;

		for (i = 0; i < n; i++) {
			unsigned v;
			sscanf(h + 2 * i, "%2x", &v);
			bytes[i] = (unsigned char)v;
		}
		d = CFDataCreate(NULL, bytes, (CFIndex)n);
		free(bytes);
		*used = 2;
		return d;
	}
	if (strcmp(a, "-array") == 0) {
		CFMutableArrayRef arr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
		int i;

		for (i = 1; i < argc; i++) {
			CFStringRef s = CFStringCreateWithCString(NULL, argv[i], kCFStringEncodingUTF8);
			CFArrayAppendValue(arr, s);
			CFRelease(s);
		}
		*used = argc;
		return arr;
	}
	if (strcmp(a, "-dict") == 0) {
		CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0,
		    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		int i;

		for (i = 1; i + 1 < argc; i += 2) {
			CFStringRef k = CFStringCreateWithCString(NULL, argv[i], kCFStringEncodingUTF8);
			CFStringRef v = CFStringCreateWithCString(NULL, argv[i + 1], kCFStringEncodingUTF8);
			CFDictionarySetValue(dict, k, v);
			CFRelease(k);
			CFRelease(v);
		}
		*used = argc;
		return dict;
	}
	{
		size_t len = strlen(a);
		char *tmp;
		CFStringRef s;

		if (len >= 2 && a[0] == '"' && a[len - 1] == '"') {
			tmp = strndup(a + 1, len - 2);
			s = CFStringCreateWithCString(NULL, tmp, kCFStringEncodingUTF8);
			free(tmp);
			return s;
		}
	}
	return CFStringCreateWithCString(NULL, a, kCFStringEncodingUTF8);
}

static int
cmd_read(const char *domain, const char *key)
{
	CFStringRef d = copy_domain(domain);
	CFPropertyListRef v;

	if (key != NULL) {
		CFStringRef k = copy_domain(key);
		v = CFPreferencesCopyValue(k, d, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
		CFRelease(k);
	} else {
		v = CFPreferencesCopyMultiple(NULL, d, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
	}
	CFRelease(d);
	if (v == NULL || (key == NULL &&
	    CFGetTypeID(v) == CFDictionaryGetTypeID() &&
	    CFDictionaryGetCount((CFDictionaryRef)v) == 0)) {
		if (key == NULL)
			fprintf(stderr, "Domain %s does not exist\n", domain);
		else
			fprintf(stderr,
			    "The domain/default pair of (%s, %s) does not exist\n",
			    domain, key);
		if (v != NULL)
			CFRelease(v);
		return 1;
	}
	print_value(v, 0, 1);
	printf("\n");
	CFRelease(v);
	return 0;
}

static int
cmd_read_type(const char *domain, const char *key)
{
	CFStringRef d = copy_domain(domain);
	CFStringRef k = copy_domain(key);
	CFPropertyListRef v = CFPreferencesCopyValue(k, d, kCFPreferencesCurrentUser,
	    kCFPreferencesAnyHost);
	const char *type;

	CFRelease(d);
	CFRelease(k);
	if (v == NULL) {
		fprintf(stderr, "The domain/default pair of (%s, %s) does not exist\n",
		    domain, key);
		return 1;
	}
	if (CFGetTypeID(v) == CFStringGetTypeID())
		type = "string";
	else if (CFGetTypeID(v) == CFNumberGetTypeID())
		type = CFNumberIsFloatType(v) ? "float" : "integer";
	else if (CFGetTypeID(v) == CFBooleanGetTypeID())
		type = "boolean";
	else if (CFGetTypeID(v) == CFArrayGetTypeID())
		type = "array";
	else if (CFGetTypeID(v) == CFDictionaryGetTypeID())
		type = "dictionary";
	else if (CFGetTypeID(v) == CFDataGetTypeID())
		type = "data";
	else if (CFGetTypeID(v) == CFDateGetTypeID())
		type = "date";
	else
		type = "unknown";
	printf("Type is %s\n", type);
	CFRelease(v);
	return 0;
}

static int
cmd_write(const char *domain, const char *key, int argc, char *argv[])
{
	CFStringRef d = copy_domain(domain);
	CFStringRef k = copy_domain(key);
	CFPropertyListRef v;
	int used = 0;

	if (argc == 0) {
		fprintf(stderr, "Unexpected argument count\n");
		return 1;
	}
	v = parse_value(argc, argv, &used);
	if (used != argc) {
		fprintf(stderr, "Unexpected argument %s; leaving defaults unchanged\n",
		    argv[used]);
		CFRelease(v);
		return 1;
	}
	CFPreferencesSetValue(k, v, d, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
	CFPreferencesAppSynchronize(d);
	CFRelease(v);
	CFRelease(k);
	CFRelease(d);
	return 0;
}

static int
cmd_delete(const char *domain, const char *key)
{
	CFStringRef d = copy_domain(domain);

	if (key == NULL) {
		CFDictionaryRef all = CFPreferencesCopyMultiple(NULL, d,
		    kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
		CFIndex n = all != NULL ? CFDictionaryGetCount(all) : 0;

		if (n == 0) {
			fprintf(stderr, "Domain (%s) not found.\n"
			    "Defaults have not been changed.\n", domain);
			if (all != NULL)
				CFRelease(all);
			CFRelease(d);
			return 1;
		}
		{
			const void **keys = malloc(sizeof(*keys) * (size_t)n);
			const void **vals = malloc(sizeof(*vals) * (size_t)n);
			CFIndex i;

			CFDictionaryGetKeysAndValues(all, keys, vals);
			for (i = 0; i < n; i++)
				CFPreferencesSetValue(keys[i], NULL, d,
				    kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
			free(keys);
			free(vals);
		}
		CFRelease(all);
		CFPreferencesAppSynchronize(d);
	} else {
		CFStringRef k = copy_domain(key);
		CFPropertyListRef v = CFPreferencesCopyValue(k, d,
		    kCFPreferencesCurrentUser, kCFPreferencesAnyHost);

		if (v == NULL) {
			fprintf(stderr, "Domain (%s) not found.\n"
			    "Defaults have not been changed.\n", domain);
			CFRelease(k);
			CFRelease(d);
			return 1;
		}
		CFRelease(v);
		CFPreferencesSetValue(k, NULL, d, kCFPreferencesCurrentUser,
		    kCFPreferencesAnyHost);
		CFPreferencesAppSynchronize(d);
		CFRelease(k);
	}
	CFRelease(d);
	return 0;
}

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int
cmd_domains(void)
{
	char dirpath[PATH_MAX];
	const char *home = getenv("HOME");
	DIR *dir;
	struct dirent *de;
	char **names = NULL;
	size_t n = 0, cap = 0, i;

	snprintf(dirpath, sizeof(dirpath), "%s/Library/Preferences",
	    home != NULL ? home : "");
	dir = opendir(dirpath);
	if (dir != NULL) {
		while ((de = readdir(dir)) != NULL) {
			size_t len = strlen(de->d_name);

			if (de->d_name[0] == '.')
				continue;
			if (len < 6 || strcmp(de->d_name + len - 6, ".plist") != 0)
				continue;
			if (n == cap) {
				cap = cap ? cap * 2 : 16;
				names = realloc(names, cap * sizeof(*names));
			}
			names[n++] = strndup(de->d_name, len - 6);
		}
		closedir(dir);
	}
	qsort(names, n, sizeof(*names), cmp_str);
	for (i = 0; i < n; i++)
		printf("%s%s", i ? ", " : "", names[i]);
	if (n > 0)
		printf(", ");
	printf("NSGlobalDomain\n");
	for (i = 0; i < n; i++)
		free(names[i]);
	free(names);
	return 0;
}

static void
help(void)
{
	printf(
	    "Command line interface to a user's defaults.\n"
	    "Syntax:\n"
	    "\n"
	    "'defaults' [-currentHost | -host <hostname>] followed by one of the following:\n"
	    "\n"
	    "  read                                 shows all defaults\n"
	    "  read <domain>                        shows defaults for given domain\n"
	    "  read <domain> <key>                  shows defaults for given domain, key\n"
	    "\n"
	    "  read-type <domain> <key>             shows the type for the given domain, key\n"
	    "\n"
	    "  write <domain> <domain_rep>          writes domain (overwrites existing)\n"
	    "  write <domain> <key> <value>         writes key for domain\n"
	    "\n"
	    "  rename <domain> <old_key> <new_key>  renames old_key to new_key\n"
	    "\n"
	    "  delete <domain>                      deletes domain\n"
	    "  delete <domain> <key>                deletes key in domain\n"
	    "  delete-all <domain>                  deletes the domain from all containers\n"
	    "  delete-all <domain> Key>             deletes key in domain from all containers\n"
	    "\n"
	    "  import <domain> <path to plist>      writes the plist at path to domain\n"
	    "  import <domain> -                    writes a plist from stdin to domain\n"
	    "  export <domain> <path to plist>      saves domain as a binary plist to path\n"
	    "  export <domain> -                    writes domain as an xml plist to stdout\n"
	    "  domains                              lists all domains\n"
	    "  find <word>                          lists all entries containing word\n"
	    "  help                                 print this help\n"
	    "\n"
	    "<domain> is ( <domain_name> | -app <application_name> | -globalDomain )\n"
	    "         or a path to a file omitting the '.plist' extension\n"
	    "\n"
	    "<value> is one of:\n"
	    "  <value_rep>\n"
	    "  -string <string_value>\n"
	    "  -data <hex_digits>\n"
	    "  -int[eger] <integer_value>\n"
	    "  -float  <floating-point_value>\n"
	    "  -bool[ean] (true | false | yes | no)\n"
	    "  -date <date_rep>\n"
	    "  -array <value1> <value2> ...\n"
	    "  -array-add <value1> <value2> ...\n"
	    "  -dict <key1> <value1> <key2> <value2> ...\n"
	    "  -dict-add <key1> <value1> ...\n");
}

int
main(int argc, char *argv[])
{
	if (argc < 2) {
		help();
		return 255;
	}
	if (strcmp(argv[1], "help") == 0) {
		help();
		return 0;
	}
	if (strcmp(argv[1], "read") == 0 && argc >= 3)
		return cmd_read(argv[2], argc >= 4 ? argv[3] : NULL);
	if (strcmp(argv[1], "read-type") == 0 && argc >= 4)
		return cmd_read_type(argv[2], argv[3]);
	if (strcmp(argv[1], "write") == 0 && argc >= 4)
		return cmd_write(argv[2], argv[3], argc - 4, argv + 4);
	if (strcmp(argv[1], "delete") == 0 && argc >= 3)
		return cmd_delete(argv[2], argc >= 4 ? argv[3] : NULL);
	if (strcmp(argv[1], "domains") == 0)
		return cmd_domains();
	help();
	return 255;
}
