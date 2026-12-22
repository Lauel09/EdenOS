/* C5: host-vs-guest probe for the dyld_process_snapshot_* introspection SPIs.
 * Built and run on the Apple host and in the ravynOS guest; the two outputs
 * must have the same shape.  The snapshot image list is compared against
 * _dyld_image_count/_dyld_get_image_name in the same process. */
#include <mach-o/dyld_introspection.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
cmpstr(const void *a, const void *b)
{
	const char *x = *(const char * const *)a;
	const char *y = *(const char * const *)b;
	return strcmp(x, y);
}

int
main(void)
{
	uint32_t n, i;
	__block uint32_t snapcount = 0, filepaths = 0;
	kern_return_t kr = KERN_FAILURE;
	dyld_process_t proc;
	dyld_process_snapshot_t snap;
	dyld_shared_cache_t cache;
	const char **legacy;
	char **snappaths;
	int match;
	uuid_t uu;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C5-PROBE-BEG\n");

	n = _dyld_image_count();
	printf("C5-count=%u\n", n);
	legacy = (const char **)calloc(n ? n : 1, sizeof(*legacy));
	for (i = 0; i < n; i++) {
		const char *p = _dyld_get_image_name(i);
		legacy[i] = p ? p : "";
		printf("C5-legacy[%u]=%s\n", i, legacy[i]);
	}

	proc = dyld_process_create_for_current_task();
	printf("C5-proc=%s\n", proc ? "ok" : "null");
	snap = proc ? dyld_process_snapshot_create_for_process(proc, &kr) : NULL;
	printf("C5-snap=%s kr=%d\n", snap ? "ok" : "null", (int)kr);

	snappaths = (char **)calloc(n + 16, sizeof(*snappaths));
	if (snap) {
		dyld_process_snapshot_for_each_image(snap, ^(dyld_image_t image) {
			const char *p = dyld_image_get_file_path(image);
			const char *ip = dyld_image_get_installname(image);
			const char *use = p ? p : ip;
			if (use && snapcount < n + 16) {
				snappaths[snapcount] = strdup(use);
				snapcount++;
			}
			if (p) filepaths++;
			/* all per-image work must happen inside this block: dyld_image_t
			 * objects are only valid for the lifetime of the block. */
			if (snapcount == 1) {
				uuid_t luu;
				printf("C5-img-uuid=%s\n",
				    dyld_image_copy_uuid(image, &luu) ? "ok" : "no");
				printf("C5-img-install=%s\n", ip ? "ok" : "null");
				printf("C5-img-file=%s\n", p ? "ok" : "null");
				__block uint32_t segcount = 0;
				bool oks = dyld_image_for_each_segment_info(image,
				    ^(const char *name, uint64_t va, uint64_t vs, int perm) {
					(void)name; (void)va; (void)vs; (void)perm; segcount++;
				});
				printf("C5-img-segments=%s n=%u\n", oks ? "ok" : "no", segcount);
			}
		});
	}
	printf("C5-snap-count=%u\n", snapcount);
	printf("C5-filepaths=%u\n", filepaths);
	qsort(snappaths, snapcount, sizeof(char *), cmpstr);
	qsort(legacy, n, sizeof(char *), cmpstr);
	match = (snapcount == n);
	if (match)
		for (i = 0; i < n; i++)
			if (strcmp(snappaths[i], legacy[i])) { match = 0; break; }
	printf("C5-match=%s\n", match ? "yes" : "no");
	for (i = 0; i < snapcount; i++)
		printf("C5-img[%u]=%s\n", i, snappaths[i]);

	cache = snap ? dyld_process_snapshot_get_shared_cache(snap) : NULL;
	printf("C5-cache=%s\n", cache ? "ok" : "null");
	if (cache) {
		printf("C5-cache-base=%s\n",
		    dyld_shared_cache_get_base_address(cache) ? "nonzero" : "zero");
		dyld_shared_cache_copy_uuid(cache, &uu);
		printf("C5-cache-uuid=ok\n");
		printf("C5-cache-private=%s\n",
		    dyld_shared_cache_is_mapped_private(cache) ? "yes" : "no");
		__block uint32_t filecount = 0, cacheimgs = 0;
		dyld_shared_cache_for_each_file(cache, ^(const char *p) {
			(void)p; filecount++;
		});
		dyld_shared_cache_for_each_image(cache, ^(dyld_image_t im) {
			(void)im; cacheimgs++;
		});
		printf("C5-cache-files=%u\n", filecount);
		printf("C5-cache-imgs=%u\n", cacheimgs);
	}

	if (snap) dyld_process_snapshot_dispose(snap);
	if (proc) dyld_process_dispose(proc);
	printf("C5-PROBE-END\n");
	return 0;
}
