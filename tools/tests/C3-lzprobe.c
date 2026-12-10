/* C3: identical compression work on host (Apple liblzma) and guest.
 * Both builds use liblzma's easy buffer encoder on the same generated
 * input, so an md5 of stdout isolates the library's compressed bytes. */
#include <stdio.h>
#include <stdlib.h>
#include <lzma.h>

int
main(void)
{
	unsigned char in[65536];
	size_t i;
	size_t out_pos = 0;
	lzma_ret ret;
	uint8_t *out;
	size_t bound;

	for (i = 0; i < sizeof(in); ++i)
		in[i] = (unsigned char) ((i * 31 + (i >> 8) * 7) & 0xff);
	bound = lzma_stream_buffer_bound(sizeof(in));
	out = malloc(bound);
	if (out == NULL)
		return 2;
	ret = lzma_easy_buffer_encode(6, LZMA_CHECK_CRC64, NULL,
	    in, sizeof(in), out, &out_pos, bound);
	if (ret != LZMA_OK)
		return 3;
	if (fwrite(out, 1, out_pos, stdout) != out_pos)
		return 4;
	return 0;
}
