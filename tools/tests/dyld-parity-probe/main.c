#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <mach-o/loader.h>

extern int weak_def(void);
extern int weak_missing(void) __attribute__((weak_import));
extern int weakonly_fn(void) __attribute__((weak_import));
extern int dup_value(void);
extern int init2_value(void);
extern int reexport_value(void);
extern int rp2_value(void);
extern int target_value(void);
extern int tlv_get(void);
extern void tlv_set(int);
extern void *tlv_addr(void);

__thread int tls_main = 5;

__attribute__((constructor(103))) static void ctor_main_103(void) { fprintf(stderr, "CTOR main prio103\n"); }
__attribute__((constructor(104))) static void ctor_main_104(void) { fprintf(stderr, "CTOR main prio104\n"); }
__attribute__((constructor)) static void ctor_main_default(void) { fprintf(stderr, "CTOR main default\n"); }
__attribute__((destructor)) static void dtor_main(void) { fprintf(stderr, "DTOR main\n"); }

int probe_marker(void) { return 1234; }

static const char *base(const char *p) {
  const char *s = strrchr(p, '/');
  return s ? s + 1 : p;
}

static void print_dladdr(const char *label, const void *addr) {
  Dl_info info;
  memset(&info, 0, sizeof info);
  int rc = dladdr(addr, &info);
  printf("%s rc=%d fname=%s sname=%s\n", label, rc,
         info.dli_fname ? base(info.dli_fname) : "(null)",
         info.dli_sname ? info.dli_sname : "(null)");
}

static int tls_lib_val[2];
static int tls_main_val[2];
static void *tls_addrs[2];
static volatile int tls_arrived;
static volatile int tls_recorded;

static void tls_wait(volatile int *counter, int target) {
  __atomic_add_fetch(counter, 1, __ATOMIC_SEQ_CST);
  while (__atomic_load_n(counter, __ATOMIC_SEQ_CST) < target) {
    sched_yield();
  }
}

static void *tls_thread_fn(void *arg) {
  int id = (int)(intptr_t)arg;
  tls_wait(&tls_arrived, 2);
  tlv_set(100 + id);
  tls_main = 200 + id;
  tls_lib_val[id] = tlv_get();
  tls_main_val[id] = tls_main;
  tls_addrs[id] = tlv_addr();
  tls_wait(&tls_recorded, 2);
  return NULL;
}

static void *dladdr_fbase(const void *addr) {
  Dl_info info;
  memset(&info, 0, sizeof info);
  if (!dladdr(addr, &info)) return NULL;
  return info.dli_fbase;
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

int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("MAIN-BEGIN\n");

  printf("twolevel-dup=%d\n", dup_value());
  printf("weak-def-override=%d\n", weak_def());
  printf("weak-missing-null=%d\n", &weak_missing == NULL);
  printf("weak-dylib-missing-null=%d\n", &weakonly_fn == NULL);
  printf("init2-value=%d\n", init2_value());
  printf("reexport-direct=%d\n", reexport_value());
  printf("rpath-main-dep=%d\n", rp2_value());
  printf("self-chained=%d\n", has_chained_fixups((const struct mach_header *)dladdr_fbase(&probe_marker)));

  printf("tls-main-before lib=%d main=%d\n", tlv_get(), tls_main);
  pthread_t t0, t1;
  pthread_create(&t0, NULL, tls_thread_fn, (void *)0);
  pthread_create(&t1, NULL, tls_thread_fn, (void *)1);
  pthread_join(t0, NULL);
  pthread_join(t1, NULL);
  printf("tls-thread0 lib=%d main=%d\n", tls_lib_val[0], tls_main_val[0]);
  printf("tls-thread1 lib=%d main=%d\n", tls_lib_val[1], tls_main_val[1]);
  printf("tls-main-after lib=%d main=%d\n", tlv_get(), tls_main);
  printf("tls-addr-distinct=%d\n", tls_addrs[0] != tls_addrs[1]);

  print_dladdr("dladdr-self", (const void *)&probe_marker);
  print_dladdr("dladdr-printf", (const void *)&printf);

  void *h = dlopen("@rpath/librp.dylib", RTLD_NOW | RTLD_LOCAL);
  printf("dlopen-rpath-handle=%d\n", h != NULL);
  void *self = dlopen(NULL, RTLD_NOW);
  printf("dlopen-null-handle=%d\n", self != NULL);
  printf("dlsym-null-handle-marker=%d\n", self && dlsym(self, "probe_marker") != NULL);
  printf("dlsym-null-handle-missing=%d\n", self && dlsym(self, "no_such_symbol") == NULL);
  int (*rp)(void) = (int (*)(void))dlsym(h, "rp_value");
  printf("dlsym-rp_value found=%d call=%d\n", rp != NULL, rp ? rp() : -1);
  printf("dlsym-local-default=%d\n", dlsym(RTLD_DEFAULT, "rp_value") == NULL);
  void *hn = dlopen("@rpath/librp.dylib", RTLD_NOW | RTLD_NOLOAD);
  printf("dlopen-noload-loaded=%d\n", hn != NULL);
  if (hn) dlclose(hn);
  void *missing = dlsym(h, "no_such_symbol");
  char *err = dlerror();
  printf("dlsym-missing null=%d err-nonnull=%d\n", missing == NULL, err != NULL);
  printf("dlerror-cleared=%d\n", dlerror() == NULL);
  void *bad = dlopen("libnope.dylib", RTLD_NOW);
  err = dlerror();
  printf("dlopen-missing null=%d err-has-name=%d\n", bad == NULL,
         err != NULL && strstr(err, "libnope.dylib") != NULL);
  printf("dlclose-rp=%d\n", dlclose(h) == 0);

  void *hg = dlopen("@executable_path/libep.dylib", RTLD_NOW | RTLD_GLOBAL);
  printf("dlopen-exe-path-handle=%d\n", hg != NULL);
  printf("dlsym-global-default=%d\n", dlsym(RTLD_DEFAULT, "ep_value") != NULL);
  int (*ep)(void) = (int (*)(void))dlsym(hg, "ep_value");
  printf("dlsym-ep_value call=%d\n", ep ? ep() : -1);
  printf("dlclose-ep=%d\n", dlclose(hg) == 0);

  void *hl = dlopen("@loader_path/liblp.dylib", RTLD_NOW);
  printf("dlopen-loader-path-handle=%d\n", hl != NULL);
  int (*lp)(void) = (int (*)(void))dlsym(hl, "lp_value");
  printf("dlsym-lp_value call=%d\n", lp ? lp() : -1);

  void *hm = dlopen("@rpath/libmid.dylib", RTLD_NOW);
  printf("dlopen-mid-handle=%d\n", hm != NULL);
  int (*mid)(void) = (int (*)(void))dlsym(hm, "mid_value");
  printf("dlsym-mid_value call=%d\n", mid ? mid() : -1);

  void *hr = dlopen("@executable_path/reexport/libreexport.dylib", RTLD_NOW);
  printf("dlopen-reexport-handle=%d\n", hr != NULL);
  int (*rv)(void) = (int (*)(void))dlsym(hr, "reexport_value");
  printf("dlsym-reexport-value found=%d call=%d\n", rv != NULL, rv ? rv() : -1);

  void *he = dlopen("@executable_path/libarm64e.dylib", RTLD_NOW);
  printf("dlopen-arm64e-handle=%d\n", he != NULL);
  int (*ev)(void) = (int (*)(void))dlsym(he, "arm64e_value");
  printf("dlsym-arm64e-value call=%d\n", ev ? ev() : -1);

  printf("interpose-target=%d\n", target_value());
  printf("MAIN-END\n");
  return 0;
}
