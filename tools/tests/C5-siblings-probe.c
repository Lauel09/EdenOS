/* C5 item 2: per-function probe for the dyld_shared_cache_* / dyld_image_*
 * introspection siblings declared by mach-o/dyld_introspection.h. */
#include <mach-o/dyld_introspection.h>
#include <mach/mach.h>
#include <stdio.h>
#include <string.h>

int
main(void)
{
	kern_return_t kr = KERN_FAILURE;
	dyld_process_t proc, tproc;
	dyld_process_snapshot_t snap;
	dyld_shared_cache_t cache;
	void *fromData;
	uint32_t handle;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C5S-BEG\n");

	proc = dyld_process_create_for_current_task();
	printf("C5S-proc-current=%s\n", proc ? "ok" : "null");

	tproc = dyld_process_create_for_task(mach_task_self(), &kr);
	printf("C5S-proc-task=%s kr=%d\n", tproc ? "ok" : "null", (int)kr);
	dyld_process_dispose(tproc);
	printf("C5S-proc-dispose=ok\n");

	snap = proc ? dyld_process_snapshot_create_for_process(proc, &kr) : NULL;
	printf("C5S-snap=%s kr=%d\n", snap ? "ok" : "null", (int)kr);
	if (!snap) { printf("C5S-END\n"); return 1; }

	fromData = dyld_process_snapshot_create_from_data(NULL, 0, NULL, 0);
	printf("C5S-snap-from-data=%s\n", fromData ? "ok" : "null");

	handle = dyld_process_register_for_image_notifications(proc, &kr,
	    dispatch_get_main_queue(), ^(dyld_image_t image, bool load) {
		(void)image; (void)load;
	});
	printf("C5S-notif-image=handle=%u kr=%d\n", handle, (int)kr);
	handle = dyld_process_register_for_event_notification(proc, &kr,
	    DYLD_REMOTE_EVENT_MAIN, dispatch_get_main_queue(), ^{ });
	printf("C5S-notif-event=handle=%u kr=%d\n", handle, (int)kr);
	dyld_process_unregister_for_notification(proc, handle);
	printf("C5S-notif-unregister=ok\n");

	cache = dyld_process_snapshot_get_shared_cache(snap);
	printf("C5S-cache=%s\n", cache ? "ok" : "null");
	if (cache) {
		uuid_t uu;
		__block uint32_t files = 0, imgs = 0;
		printf("C5S-cache-pin=%s\n",
		    dyld_shared_cache_pin_mapping(cache) ? "yes" : "no");
		printf("C5S-cache-base=%s\n",
		    dyld_shared_cache_get_base_address(cache) ? "nonzero" : "zero");
		printf("C5S-cache-size=%s\n",
		    dyld_shared_cache_get_mapped_size(cache) ? "nonzero" : "zero");
		printf("C5S-cache-private=%s\n",
		    dyld_shared_cache_is_mapped_private(cache) ? "yes" : "no");
		dyld_shared_cache_copy_uuid(cache, &uu);
		printf("C5S-cache-uuid=ok\n");
		dyld_shared_cache_for_each_file(cache, ^(const char *p) {
			(void)p; files++;
		});
		dyld_shared_cache_for_each_image(cache, ^(dyld_image_t im) {
			(void)im; imgs++;
		});
		printf("C5S-cache-files=%u\n", files);
		printf("C5S-cache-imgs=%u\n", imgs);
		dyld_shared_cache_unpin_mapping(cache);
		printf("C5S-cache-unpin=ok\n");
	}

	__block uint32_t installed = 0;
	dyld_for_each_installed_shared_cache(^(dyld_shared_cache_t c) { (void)c; installed++; });
	printf("C5S-installed=%u\n", installed);
	dyld_for_each_installed_shared_cache_with_system_path("/",
	    ^(dyld_shared_cache_t c) { (void)c; installed++; });
	printf("C5S-installed-root=%u\n", installed);
	printf("C5S-for-file=%s\n",
	    dyld_shared_cache_for_file("/nonexistent/c5-cache",
	        ^(dyld_shared_cache_t c) { (void)c; }) ? "yes" : "no");

	__block bool sawImage = false;
	dyld_process_snapshot_for_each_image(snap, ^(dyld_image_t image) {
		if (sawImage) return;
		sawImage = true;
		uuid_t uu;
		__block uint32_t segs = 0, sects = 0;
		printf("C5S-img-path=%s\n", dyld_image_get_file_path(image) ? "ok" : "null");
		printf("C5S-img-install=%s\n", dyld_image_get_installname(image) ? "ok" : "null");
		printf("C5S-img-uuid=%s\n", dyld_image_copy_uuid(image, &uu) ? "ok" : "no");
		printf("C5S-img-segments=%s n=%u\n",
		    dyld_image_for_each_segment_info(image,
		        ^(const char *n, uint64_t a, uint64_t s, int p) {
			(void)n; (void)a; (void)s; (void)p; segs++;
		}) ? "ok" : "no", segs);
		printf("C5S-img-sections=%s n=%u\n",
		    dyld_image_for_each_section_info(image,
		        ^(const char *g, const char *n, uint64_t a, uint64_t s) {
			(void)g; (void)n; (void)a; (void)s; sects++;
		}) ? "ok" : "no", sects);
		printf("C5S-img-content-seg=%s\n",
		    dyld_image_content_for_segment(image, "__TEXT",
		        ^(const void *c, uint64_t a, uint64_t s) {
			(void)c; (void)a; (void)s;
		}) ? "yes" : "no");
		printf("C5S-img-content-sect=%s\n",
		    dyld_image_content_for_section(image, "__TEXT", "__text",
		        ^(const void *c, uint64_t a, uint64_t s) {
			(void)c; (void)a; (void)s;
		}) ? "yes" : "no");
		printf("C5S-img-nlist=%s\n",
		    dyld_image_local_nlist_content_4Symbolication(image,
		        ^(const void *n, uint64_t c, const char *s) {
			(void)n; (void)c; (void)s;
		}) ? "yes" : "no");
	});
	printf("C5S-img-seen=%s\n", sawImage ? "yes" : "no");

	dyld_process_snapshot_dispose(snap);
	dyld_process_dispose(proc);
	printf("C5S-END\n");
	return 0;
}
