/* D7 batch-4 host/guest parity probe (public libcache API + callbacks). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <cache.h>

extern void cache_release_cb_free(void *, void *);
extern void cache_value_make_purgeable_cb(void *, void *);
extern bool cache_value_make_nonpurgeable_cb(void *, void *);

int
main(void)
{
	cache_attributes_t attrs;
	cache_t *c = NULL;
	int key = 7, value = 9, *out = NULL, missing = 123;
	int r;
	void *tmp;

	setbuf(stdout, NULL);
	memset(&attrs, 0, sizeof(attrs));
	attrs.version = CACHE_ATTRIBUTES_VERSION_2;

	r = cache_create("com.d7.cache", &attrs, &c);
	printf("D7:cache_create r=%d nonnull=%d\n", r, c != NULL);
	r = cache_set_and_retain(c, &key, &value, 1);
	printf("D7:cache_set r=%d\n", r);
	r = cache_get_and_retain(c, &key, (void **)&out);
	printf("D7:cache_get r=%d eq=%d\n", r, out == &value);
	r = cache_release_value(c, &value);
	printf("D7:cache_release r=%d\n", r);
	out = NULL;
	errno = 0;
	r = cache_get_and_retain(c, &missing, (void **)&out);
	printf("D7:cache_get_missing r=%d errno=%d\n", r, errno);
	r = cache_destroy(c);
	printf("D7:cache_destroy r=%d\n", r);

	tmp = malloc(8);
	cache_release_cb_free(tmp, NULL);
	printf("D7:release_cb_free ok=1\n");
	tmp = malloc(8);
	cache_value_make_purgeable_cb(tmp, NULL);
	printf("D7:make_purgeable ok=1\n");
	printf("D7:make_nonpurgeable r=%d\n",
	    cache_value_make_nonpurgeable_cb(tmp, NULL) ? 1 : 0);
	free(tmp);

	printf("D7:PROBE4-DONE\n");
	return 0;
}
