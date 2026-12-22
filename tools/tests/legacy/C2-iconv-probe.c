/* C2 item 1 probe: Apple iconv ABI round trip, UTF-8 <-> ISO-8859-1.
 * Output is compared byte-for-byte between the Apple host and the guest.
 */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <iconv.h>

static void hex(const unsigned char *p, size_t n)
{
	size_t i;
	for (i = 0; i < n; i++) printf("%02x", p[i]);
}

int main(void)
{
	static const unsigned char utf8[] = {
		'G', 'r', 0xc3, 0xbc, 0xc3, 0x9f, 'e', ' ', 'c', 'a', 'f', 0xc3, 0xa9, 0
	};
	unsigned char latin[64], back[64];
	char *in = (char *)utf8, *out = (char *)latin;
	size_t inleft = sizeof(utf8) - 1, outleft = sizeof(latin);
	iconv_t cd;
	size_t r1, r2;
	size_t out2left = sizeof(back);
	int e1 = 0, e2 = 0;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C2ICONV-BEG\n");
	memset(latin, 0, sizeof(latin));
	memset(back, 0, sizeof(back));
	cd = iconv_open("ISO-8859-1", "UTF-8");
	printf("cd-open=%s\n", cd == (iconv_t)-1 ? "FAIL" : "OK");
	if (cd != (iconv_t)-1) {
		r1 = iconv(cd, &in, &inleft, &out, &outleft);
		e1 = errno;
		printf("rc1=%zu errno1=%d inleft1=%zu outbytes1=%zu data1=",
			r1, e1, inleft, sizeof(latin) - outleft);
		hex(latin, sizeof(latin) - outleft);
		printf("\n");
		iconv_close(cd);
	}
	{
		char *in2 = (char *)latin;
		size_t in2left = (char *)out - (char *)latin;
		char *out2 = (char *)back;
		cd = iconv_open("UTF-8", "ISO-8859-1");
		printf("cd-back=%s\n", cd == (iconv_t)-1 ? "FAIL" : "OK");
		if (cd != (iconv_t)-1) {
			r2 = iconv(cd, &in2, &in2left, &out2, &out2left);
			e2 = errno;
			printf("rc2=%zu errno2=%d inleft2=%zu outbytes2=%zu data2=",
				r2, e2, in2left, sizeof(back) - out2left);
			hex(back, sizeof(back) - out2left);
			printf("\n");
			iconv_close(cd);
		}
	}
	printf("roundtrip=%s\n",
		memcmp(back, utf8, sizeof(utf8) - 1) == 0 &&
		(sizeof(back) - out2left) == sizeof(utf8) - 1 ? "OK" : "FAIL");
	printf("C2ICONV-END\n");
	return 0;
}
