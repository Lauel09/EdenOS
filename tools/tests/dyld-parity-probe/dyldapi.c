#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <mach-o/loader.h>

extern uint32_t _dyld_image_count(void) __attribute__((weak_import));
extern const char *_dyld_get_image_name(unsigned int) __attribute__((weak_import));
extern const struct mach_header *_dyld_get_image_header(unsigned int) __attribute__((weak_import));
extern intptr_t _dyld_get_image_vmaddr_slide(unsigned int) __attribute__((weak_import));
extern bool _dyld_shared_cache_contains_path(const char *) __attribute__((weak_import));
extern void _dyld_register_func_for_add_image(void (*)(const struct mach_header *, intptr_t)) __attribute__((weak_import));

int api_marker(void) { return 1; }

static int add_cb_count;

static void add_cb(const struct mach_header *mh, intptr_t slide) {
  (void)mh;
  (void)slide;
  add_cb_count++;
}

static const char *base(const char *p) {
  const char *s = strrchr(p, '/');
  return s ? s + 1 : p;
}

static int has_chained_fixups(const struct mach_header *mh) {
  const struct mach_header_64 *h = (const struct mach_header_64 *)mh;
  const struct load_command *lc = (const struct load_command *)(h + 1);
  for (uint32_t i = 0; i < h->ncmds; i++) {
    if (lc->cmd == LC_DYLD_CHAINED_FIXUPS) return 1;
    lc = (const struct load_command *)((const char *)lc + lc->cmdsize);
  }
  return 0;
}

static int image_is_chained(const char *lib, const char *sym) {
  void *h = dlopen(lib, RTLD_NOW);
  if (!h) return -1;
  void *fn = dlsym(h, sym);
  Dl_info info;
  memset(&info, 0, sizeof info);
  int r = (fn && dladdr(fn, &info)) ? has_chained_fixups((const struct mach_header *)info.dli_fbase) : -1;
  dlclose(h);
  return r;
}

int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("DYLDAPI-BEGIN\n");
  printf("api-available image_count=%d name=%d header=%d slide=%d cache_contains=%d register_add=%d\n",
         _dyld_image_count != NULL, _dyld_get_image_name != NULL,
         _dyld_get_image_header != NULL, _dyld_get_image_vmaddr_slide != NULL,
         _dyld_shared_cache_contains_path != NULL,
         _dyld_register_func_for_add_image != NULL);

  if (_dyld_image_count && _dyld_get_image_name && _dyld_get_image_header &&
      _dyld_get_image_vmaddr_slide) {
    uint32_t n = _dyld_image_count();
    printf("image-count-nonzero=%d\n", n > 0);
    printf("image0-name=%s\n", base(_dyld_get_image_name(0)));
    printf("image0-header-nonnull=%d\n", _dyld_get_image_header(0) != NULL);
    printf("image0-slide-nonzero=%d\n", _dyld_get_image_vmaddr_slide(0) != 0);
    int mainidx = -1;
    for (uint32_t i = 0; i < n; i++) {
      const char *nm = _dyld_get_image_name(i);
      if (nm && strcmp(base(nm), "dyldapi") == 0) mainidx = (int)i;
    }
    printf("main-image-found=%d\n", mainidx >= 0);
    if (mainidx >= 0) {
      Dl_info info;
      memset(&info, 0, sizeof info);
      int rc = dladdr((const void *)&api_marker, &info);
      printf("main-image-header-matches-dladdr=%d\n",
             rc != 0 && info.dli_fbase == (void *)_dyld_get_image_header((unsigned)mainidx));
    }
  }

  if (_dyld_shared_cache_contains_path) {
    printf("cache-contains-libsystem=%d\n",
           _dyld_shared_cache_contains_path("/usr/lib/libSystem.B.dylib") ? 1 : 0);
    printf("cache-contains-nonexistent=%d\n",
           _dyld_shared_cache_contains_path("/no/such/libnope.dylib") ? 1 : 0);
  }

  Dl_info info;
  memset(&info, 0, sizeof info);
  int rc = dladdr((const void *)&api_marker, &info);
  printf("dladdr-marker rc=%d fname=%s sname=%s\n", rc,
         info.dli_fname ? base(info.dli_fname) : "(null)",
         info.dli_sname ? info.dli_sname : "(null)");

  if (_dyld_register_func_for_add_image) {
    _dyld_register_func_for_add_image(add_cb);
    int before = add_cb_count;
    void *h = dlopen("@executable_path/libep.dylib", RTLD_NOW);
    int after = add_cb_count;
    printf("add-callback before-nonzero=%d delta=%d\n", before > 0, after - before);
    if (h) dlclose(h);
  }
  printf("chained-lib-chained=%d\n", image_is_chained("@executable_path/libinit1.dylib", "init1_value"));
  printf("classic-lib-chained=%d\n", image_is_chained("@executable_path/libdup2.dylib", "dup_value"));
  printf("DYLDAPI-END\n");
  return 0;
}
