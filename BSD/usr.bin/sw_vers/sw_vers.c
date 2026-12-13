#include <stdio.h>
#include <getopt.h>
#include <fcntl.h>
#include <unistd.h>
#include <CoreFoundation/CoreFoundation.h>
#include <sys/mman.h>
#include <sys/stat.h>

#define PLIST_PATH "/System/Library/CoreServices/SystemVersion.plist"
#define BUFSIZE 256

char* getValue(const void* plist, CFStringRef key)
{
	const void* value = NULL;
	char        valbuf[BUFSIZE];

	if (!CFDictionaryGetValueIfPresent(
			plist,
			key,
			&value)) {
		return strdup("");
	}

	if (!value)
		return "(null)";

	if (!CFStringGetCString((CFStringRef)value, 
				valbuf, 
				BUFSIZE,
				kCFStringEncodingUTF8)) {
		fprintf(stderr, "failed to convert value\n");
		return NULL;
	}

	return strdup(valbuf);
}

int main(int argc, char* argv[])
{
	struct stat       stbuf;
	int               fd;
	void*             map = NULL;
	CFDataRef         xmldata = NULL;
	CFPropertyListRef plist = NULL;
	int               rc = 1;
	char*             prodName = NULL;
	char*             prodVer = NULL;
	char*             prodBuild = NULL;


	fd = open(PLIST_PATH, O_RDONLY);
	if (fd < 0) {
		perror(PLIST_PATH);
		return rc;
	}

	if (fstat(fd, &stbuf) < 0) {
		perror("stat");
		close(fd);
		return rc;
	}

	map = mmap(0, stbuf.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (map == NULL) {
		perror("mmap");
		return rc;
	}

	xmldata = CFDataCreateWithBytesNoCopy(NULL,
	                                      map,
					      stbuf.st_size,
					      kCFAllocatorNull);
	if (!xmldata) {
		fprintf(stderr, "failed to create CFData container\n");
		goto out;
	}

	CFIndex format;
	plist = CFPropertyListCreateWithData(
		NULL,    /* allocator */
		xmldata, /* data */
		kCFPropertyListImmutable, /* options */
		&format, /* format out */
		NULL);   /* error out */
	if (!plist || !CFPropertyListIsValid(plist, format)) {
		fprintf(stderr, "failed to parse plist\n");
		goto out;
	}

	prodName = getValue(plist, CFSTR("ProductName"));
	prodVer = getValue(plist, CFSTR("ProductVersion"));
	prodBuild = getValue(plist, CFSTR("ProductBuildVersion"));

	{
		static struct option longopts[] = {
			{ "help", no_argument, NULL, 'h' },
			{ "productName", no_argument, NULL, 'n' },
			{ "productVersion", no_argument, NULL, 'v' },
			{ "productVersionExtra", no_argument, NULL, 'e' },
			{ "buildVersion", no_argument, NULL, 'b' },
			{ NULL, 0, NULL, 0 }
		};
		int mode = 0;
		int c;

		while ((c = getopt_long_only(argc, argv, "bex", longopts, NULL)) != -1) {
			switch (c) {
			case 'h':
				printf("Usage: sw_vers [--help|--productName|--productVersion|--productVersionExtra|--buildVersion]\n");
				rc = 0;
				goto out;
			case 'n':
				mode = 1;
				break;
			case 'v':
				mode = 2;
				break;
			case 'e':
			case 'x':
				mode = 3;
				break;
			case 'b':
				mode = 4;
				break;
			default:
				printf("Usage: sw_vers [--help|--productName|--productVersion|--productVersionExtra|--buildVersion]\n");
				rc = 1;
				goto out;
			}
		}
		if (mode == 1) {
			printf("%s\n", prodName);
		} else if (mode == 2) {
			printf("%s\n", prodVer);
		} else if (mode == 3) {
			const char *extra = getValue(plist, CFSTR("ProductVersionExtra"));

			if (extra != NULL && extra[0] != '\0') {
				printf("%s\n", extra);
			}
			free((void*)extra);
		} else if (mode == 4) {
			printf("%s\n", prodBuild);
		} else {
			printf("ProductName:\t\t%s\nProductVersion:\t\t%s\nBuildVersion:\t\t%s\n",
				prodName, prodVer, prodBuild);
		}
	}

	rc = 0;

out:
	if (plist) CFRelease(plist);
	if (xmldata) CFRelease(xmldata);
	if (map) munmap(map, stbuf.st_size);
	if (prodName) free((void*)prodName);
	if (prodVer) free((void*)prodVer);
	if (prodBuild) free((void*)prodBuild);

	return rc;
}

