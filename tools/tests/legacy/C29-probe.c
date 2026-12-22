/* C29 differential probe: libsystem export parity (CANON Phase 1).
 * Runs identically on the host Mac and in the EdenOS guest; the
 * classifier (C29-compare.py) compares per-check lines against the
 * committed host golden.  Pointer/count values are normalised to
 * booleans so the output is deterministic across runs/machines. */
#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <netdb.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <libproc.h>
#include <malloc/malloc.h>
#include <os/lock.h>
#include <vis.h>
#include <dlfcn.h>

extern char **environ;
#define P(...) do{ printf(__VA_ARGS__); putchar('\n'); fflush(stdout);}while(0)
#define B(x) ((x)?1:0)

extern int task_read_for_pid(mach_port_name_t, int, mach_port_name_t *);
extern int task_inspect_for_pid(mach_port_name_t, int, mach_port_name_t *);
extern ssize_t preadv(int, const struct iovec *, int, off_t);
extern ssize_t pwritev(int, const struct iovec *, int, off_t);
extern ssize_t freadlink(int, char *, size_t);
extern int _atexit_receipt(void);
extern int __cxa_thread_atexit(void (*)(void *), void *, void *);
extern size_t backtrace_async(void **, size_t, uint32_t *);
extern int stravis(char **, const char *, int);
extern void *malloc_zone_malloc_with_options(malloc_zone_t *, size_t, size_t, uint64_t);
extern void *malloc_zone_malloc_with_options_np(malloc_zone_t *, size_t, size_t, uint64_t);
extern void *malloc_type_zone_malloc_with_options(malloc_zone_t *, size_t, size_t, uint64_t, uint64_t);
extern void *malloc_type_zone_calloc(malloc_zone_t *, size_t, size_t, uint64_t);
extern void *malloc_type_zone_memalign(malloc_zone_t *, size_t, size_t, uint64_t);
extern void *malloc_type_zone_valloc(malloc_zone_t *, size_t, uint64_t);
extern void malloc_type_zone_free(malloc_zone_t *, void *, uint64_t);
extern void malloc_type_free(void *, uint64_t);
extern malloc_zone_t *malloc_get_wrapped_zone(malloc_zone_t *);
extern void malloc_zero_on_free_disable(void);
extern int malloc_engaged_secure_allocator(void);
extern int malloc_sanitizer_is_enabled(void);
extern const void *malloc_sanitizer_get_functions(void);
extern void malloc_sanitizer_set_functions(const void *);
extern int malloc_variant_is_debug_4test(void);
extern int malloc_allows_internal_security_4test(void);
extern unsigned long malloc_memorypressure_mask_default_4libdispatch;
extern unsigned long malloc_memorypressure_mask_msl_4libdispatch;
extern int os_sync_wait_on_address(void *, uint64_t, size_t, uint32_t);
extern int os_sync_wait_on_address_with_timeout(void *, uint64_t, size_t, uint32_t, uint32_t, uint64_t);
extern int os_sync_wait_on_address_with_deadline(void *, uint64_t, size_t, uint32_t, uint32_t, uint64_t);
extern int os_sync_wake_by_address_any(void *, size_t, uint32_t);
extern int os_sync_wake_by_address_all(void *, size_t, uint32_t);
extern void os_unfair_lock_lock_with_flags(os_unfair_lock_t, uint32_t);
extern bool os_unfair_lock_trylock_with_options(os_unfair_lock_t, uint32_t);
extern void os_unfair_lock_lock_no_tsd(os_unfair_lock_t);
extern void os_unfair_lock_unlock_no_tsd(os_unfair_lock_t);

extern void *__sme_memcpy(void *, const void *, size_t);
extern void *__sme_memset(void *, int, size_t);
extern void *__sme_memmove(void *, const void *, size_t);
extern void *__sme_memchr(const void *, int, size_t);

extern int pthread_jit_write_protect_supported_np(void);
extern void pthread_jit_write_protect_np(int);
extern int pthread_jit_write_with_callback_np(int (*)(void *), void *);
extern void pthread_jit_write_freeze_callbacks_np(void);
extern int pthread_introspection_setspecific_np(pthread_t, pthread_key_t, const void *);
extern void *pthread_introspection_getspecific_np(pthread_t, pthread_key_t);
extern bool pthread_prefer_alternate_cluster_self(void);




static void run_child(const char *name, void (*fn)(void));
static void child_pidpath_null(void){ char pbx[64]={0}; errno=0; int prx=proc_pidpath_audittoken(NULL,pbx,sizeof pbx); P("pidpath_token_null ret=%d err=%d", prx, errno); }
static void child_jit_null(void){ int jn=pthread_jit_write_with_callback_np(NULL,NULL); P("jit_callback_null ret=%d", jn); }
static void thr_dtor(void *a){ const char *s=a; (void)!write(2,s,strlen(s)); }
static void *thr_main(void *a){ (void)a; int r=__cxa_thread_atexit(thr_dtor,(void*)"thr-dtor\n",(void*)0); P("cxa-thr-ret=%d",r); return 0; }
static volatile int spinword;
static void (*spin_slow_fn)(volatile int *);
static void *spin_waiter(void *a){ (void)a; spin_slow_fn(&spinword); P("spin-acquired=1"); return 0; }
static uint32_t sync_addr32;
static int sync_ret;
static void *sync_waiter(void *a){ (void)a; sync_ret=os_sync_wait_on_address(&sync_addr32,0,sizeof(sync_addr32),0); return 0; }
static int jit_cb(void *ctx){ char *b=ctx; memcpy(b,"cb-ok",6); return 42; }
static int qpipe[2];
static void q_atexit1(void){ (void)!write(qpipe[1],"q1,",3); }
static void q_atexit2(void){ (void)!write(qpipe[1],"q2,",3); }
static void a_atexit(void){ (void)!write(qpipe[1],"a1,",3); }
static volatile sig_atomic_t got_sig;
static void on_sig(int s){ (void)s; got_sig=1; }

static void child_wrapped(void){
  malloc_zone_t *z=malloc_create_zone(0,0);
  malloc_zone_t *out=malloc_get_wrapped_zone(z);
  P("wrapped-child eq=%d nonnull=%d", B(out==z), B(out!=NULL));
}
static void child_lock_no_tsd(void){
  os_unfair_lock lk=OS_UNFAIR_LOCK_INIT;
  os_unfair_lock_lock_no_tsd(&lk); P("lock_no_tsd locked=1");
  os_unfair_lock_unlock_no_tsd(&lk); P("lock_no_tsd unlocked=1");
}
static void child_freeze(void){
  pthread_jit_write_freeze_callbacks_np(); P("freeze survived=1");
}
static void child_intro(void){
  pthread_key_t key; pthread_key_create(&key,NULL);
  int s=pthread_introspection_setspecific_np(pthread_self(),key,(void*)(uintptr_t)0x1234);
  void *v=pthread_introspection_getspecific_np(pthread_self(),key);
  P("intro-child set=%d get_match=%d", s, B(v==(void*)(uintptr_t)0x1234));
}
static void child_sme_call(void){
  void *(*p_sme_memcpy)(void *, const void *, size_t) = (void *)dlsym(RTLD_DEFAULT, "__sme_memcpy");
  void *(*p_sme_memset)(void *, int, size_t) = (void *)dlsym(RTLD_DEFAULT, "__sme_memset");
  void *(*p_sme_memmove)(void *, const void *, size_t) = (void *)dlsym(RTLD_DEFAULT, "__sme_memmove");
  void *(*p_sme_memchr)(const void *, int, size_t) = (void *)dlsym(RTLD_DEFAULT, "__sme_memchr");
  char sm_dst[16]={0}; void *sr1=p_sme_memcpy?p_sme_memcpy(sm_dst,"abcdef",7):NULL;
  unsigned char sm_b[8]={0}; void *sr2=p_sme_memset?p_sme_memset(sm_b,0x5a,8):NULL;
  char sm_mv[8]={0}; void *sr3=p_sme_memmove?p_sme_memmove(sm_mv,"xyz",4):NULL;
  const char *hay="hello"; void *sr4=p_sme_memchr?p_sme_memchr(hay,'l',5):NULL;
  P("sme_call memcpy=%d memset=%d memmove=%d memchr_off=%ld", B(sr1==sm_dst&&strcmp(sm_dst,"abcdef")==0), B(sr2==sm_b&&sm_b[0]==0x5a&&sm_b[7]==0x5a), B(sr3==sm_mv&&strcmp(sm_mv,"xyz")==0), sr4?(long)((char*)sr4-hay):-1L);
}
static void run_child(const char *name, void (*fn)(void)){
  pid_t pid=fork(); if(pid==0){ alarm(5); fn(); _exit(0); }
  int st=0; waitpid(pid,&st,0);
  if(WIFSIGNALED(st)) P("child %s signal=%d", name, WTERMSIG(st));
  else P("child %s exit=%d", name, WIFEXITED(st)?WEXITSTATUS(st):-1);
}

int main(void){
  setvbuf(stdout,NULL,_IONBF,0);
  mach_port_name_t self=mach_task_self();
  mach_port_name_t t=0; int r; errno=0;
  r=task_read_for_pid(self, getpid(), &t);
  P("task_read_self ret=%d nonnull=%d distinct=%d err=%d", r, B(t!=0), B(t!=0&&t!=self), errno);
  if(t) mach_port_deallocate(self, t);
  errno=0; t=0xdead; r=task_read_for_pid(self, 999999, &t);
  P("task_read_badpid ret=%d err=%d out_kept=%d", r, errno, B(t==0xdead));
  errno=0; r=task_read_for_pid(0, getpid(), &t);
  P("task_read_badtask ret=%d err=%d", r, errno);
  errno=0; t=0; r=task_inspect_for_pid(self, getpid(), &t);
  P("task_inspect_self ret=%d nonnull=%d err=%d", r, B(t!=0), errno);
  if(t) mach_port_deallocate(mach_task_self(), t);

  char dirp[256]; snprintf(dirp,sizeof dirp,"/tmp/c29work-%d",getpid());
  mkdir(dirp,0755);
  char fp[512]; snprintf(fp,sizeof fp,"%s/f.bin",dirp);
  int fd=open(fp,O_RDWR|O_CREAT|O_TRUNC,0600);
  struct iovec wv={.iov_base="hello",.iov_len=5};
  ssize_t w=pwritev(fd,&wv,1,0);
  struct iovec wv2={.iov_base="world",.iov_len=5};
  ssize_t w2=pwritev(fd,&wv2,1,5);
  lseek(fd,2,SEEK_SET);
  char buf[16]={0}; struct iovec rv={.iov_base=buf,.iov_len=5};
  ssize_t rd=preadv(fd,&rv,1,0);
  off_t off=lseek(fd,0,SEEK_CUR);
  P("preadv_pwritev w=%zd w2=%zd rd=%zd data=%.5s off_after=%lld", w,w2,rd,buf,(long long)off);
  struct iovec one={.iov_base="x",.iov_len=1};
  errno=0; ssize_t r0=preadv(fd,&one,0,0); P("preadv_iov0 ret=%zd err=%d", r0, errno);
  errno=0; ssize_t r1=preadv(9999,&one,1,0); P("preadv_badfd ret=%zd err=%d", r1, errno);
  errno=0; ssize_t r2=pwritev(fd,NULL,1,0); P("pwritev_nulliov ret=%zd err=%d", r2, errno);

  char fifo[512]; snprintf(fifo,sizeof fifo,"%s/fifo1",dirp);
  errno=0; int m1=mkfifoat(AT_FDCWD,fifo,0600);
  P("mkfifoat_cwd ret=%d err=%d", m1, errno);
  errno=0; int m2=mkfifoat(AT_FDCWD,fifo,0600);
  P("mkfifoat_exists ret=%d err=%d", m2, errno);
  int dfd=open(dirp,O_RDONLY);
  errno=0; int m3=mkfifoat(dfd,"fifo2",0600);
  P("mkfifoat_dirfd ret=%d err=%d", m3, errno);
  errno=0; int m4=mkfifoat(fd,"x",0600);
  P("mkfifoat_filefd ret=%d err=%d", m4, errno);
  errno=0; int m5=mkfifoat(-1,"x",0600);
  P("mkfifoat_badfd ret=%d err=%d", m5, errno);
  errno=0; int m6=mknodat(dfd,"node1",S_IFIFO|0600,0);
  P("mknodat_dirfd ret=%d err=%d", m6, errno);
  errno=0; int m7=mknodat(-1,"x",S_IFIFO|0600,0);
  P("mknodat_badfd ret=%d err=%d", m7, errno);

  char lnk[512]; snprintf(lnk,sizeof lnk,"%s/link1",dirp); symlink("f.bin",lnk);
  int lfd=open(lnk,O_RDONLY|O_SYMLINK);
  char lb[64]={0}; errno=0; ssize_t fl=freadlink(lfd,lb,sizeof lb);
  P("freadlink ret=%zd err=%d out=%s", fl, errno, lb);
  char sb2[2]={0}; errno=0; ssize_t fl2=freadlink(lfd,sb2,sizeof sb2);
  P("freadlink_tiny ret=%zd err=%d out=%.2s", fl2, errno, sb2);
  errno=0; ssize_t fl3=freadlink(fd,lb,sizeof lb);
  P("freadlink_regular ret=%zd err=%d", fl3, errno);
  errno=0; ssize_t fl4=freadlink(9999,lb,sizeof lb);
  P("freadlink_badfd ret=%zd err=%d", fl4, errno);

  audit_token_t real_tok; memset(&real_tok,0,sizeof real_tok);
  mach_msg_type_number_t tcnt=TASK_AUDIT_TOKEN_COUNT;
  kern_return_t tkr=task_info(self,TASK_AUDIT_TOKEN,(task_info_t)&real_tok,&tcnt);
  char pb0[1024]={0}; errno=0; int pr0=(tkr==KERN_SUCCESS)?proc_pidpath_audittoken(&real_tok,pb0,sizeof pb0):-1;
  P("pidpath_token_self retpos=%d err=%d", B(pr0>0), errno);
  audit_token_t tok; memset(&tok,0,sizeof tok); tok.val[5]=(unsigned)getpid();
  char pb[1024]={0}; errno=0; int pr=proc_pidpath_audittoken(&tok,pb,sizeof pb);
  P("pidpath_token_fake retpos=%d err=%d", B(pr>0), errno);
  char sb4[4]={0}; errno=0; int pr2=proc_pidpath_audittoken(&real_tok,sb4,sizeof sb4);
  P("pidpath_token_tiny ret=%d err=%d", pr2, errno);
  run_child("pidpath_null",child_pidpath_null);

  posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
  int a1=posix_spawn_file_actions_addchdir(&fa,dirp);
  P("spawn_addchdir ret=%d", a1);
  posix_spawn_file_actions_t fa2; posix_spawn_file_actions_init(&fa2);
  int a2=posix_spawn_file_actions_addfchdir(&fa2,dfd);
  P("spawn_addfchdir ret=%d", a2);
  char *argv[]={"/bin/true",NULL};
  pid_t spid=0; int sr=posix_spawn(&spid,argv[0],&fa,NULL,argv,environ);
  int wst=0; if(sr==0) waitpid(spid,&wst,0);
  P("spawn_with_chdir spawnret=%d", sr);

  int rec0=_atexit_receipt();
  atexit(a_atexit);
  int rec1=_atexit_receipt();
  P("atexit_receipt zero0=%d zero1=%d changed=%d", B(rec0==0), B(rec1==0), B(rec0!=rec1));
  int cr=__cxa_thread_atexit(thr_dtor,(void*)"main-dtor\n",(void*)0);
  P("cxa_main_ret=%d", cr);
  pthread_t th; pthread_create(&th,NULL,thr_main,NULL); pthread_join(th,NULL);
  P("cxa_thread_joined=1");

  char *dst=NULL; int sv=stravis(&dst,"a b\tc\x01\x7f\x80\"",VIS_SAFE);
  P("stravis ret=%d out=%s", sv, dst?dst:"(null)");
  char *dst2=NULL; int sv2=stravis(&dst2,"a\\b",VIS_SAFE|VIS_NOSLASH);
  P("stravis_noslash ret=%d out=%s", sv2, dst2?dst2:"(null)");
  char *dst3=NULL; int sv3=stravis(&dst3,"\xc3\xa9\xe2\x82\xac",VIS_SAFE);
  P("stravis_utf8 ret=%d out=%s", sv3, dst3?dst3:"(null)");
  char *dst4=NULL; int sv4=stravis(&dst4,"a\nb",VIS_CSTYLE|VIS_SAFE);
  P("stravis_cstyle ret=%d out=%s", sv4, dst4?dst4:"(null)");

  void *bt[16]; uint32_t tid=0xdeadbeef;
  size_t bn=backtrace_async(bt,16,&tid);
  P("backtrace_async pos=%d tid0=%d", B(bn>0), B(tid==0));

  pid_t pid=fork();
  if(pid==0){ alarm(5); void *f=dlsym(RTLD_DEFAULT,"pause$NOCANCEL"); if(!f) _exit(90);
    signal(SIGUSR1,on_sig); errno=0; int prc=((int(*)(void))f)(); _exit(prc==-1&&errno==EINTR&&got_sig?42:43); }
  usleep(200000); kill(pid,SIGUSR1); int wst2=0; waitpid(pid,&wst2,0);
  P("pause_nocancel child=%d", WIFEXITED(wst2)?WEXITSTATUS(wst2):-1);

  pipe(qpipe);
  pid=fork();
  if(pid==0){ close(qpipe[0]);
    atexit(a_atexit); int gar1=at_quick_exit(q_atexit1); int gar2=at_quick_exit(q_atexit2);
    (void)dup2(qpipe[1],2);
    quick_exit(7); (void)gar1;(void)gar2; _exit(99); }
  close(qpipe[1]); char qb[128]={0}; size_t qoff=0;
  while(qoff<sizeof qb-1){ ssize_t qn=read(qpipe[0],qb+qoff,sizeof qb-1-qoff); if(qn<=0) break; qoff+=(size_t)qn; }
  close(qpipe[0]);
  int wst3=0; waitpid(pid,&wst3,0); qb[qoff]=0;
  P("quick_exit code=%d handlers=%s", WIFEXITED(wst3)?WEXITSTATUS(wst3):-1, qb);

  malloc_zone_t *zone=malloc_default_zone();
  unsigned char *p=malloc_zone_malloc_with_options(zone,16,32,1);
  P("mz_opts nonnull=%d align16=%d clear=%d", B(p!=NULL), B(p&&((uintptr_t)p%16)==0), B(p&&p[0]==0&&p[31]==0));
  if(p) malloc_zone_free(zone,p);
  unsigned char *pn=malloc_zone_malloc_with_options_np(zone,16,32,1);
  P("mz_opts_np nonnull=%d align16=%d clear=%d", B(pn!=NULL), B(pn&&((uintptr_t)pn%16)==0), B(pn&&pn[0]==0));
  if(pn) malloc_zone_free(zone,pn);
  unsigned char *p2=malloc_type_zone_malloc_with_options(zone,16,32,0,1);
  P("mtype_opts nonnull=%d align16=%d clear=%d", B(p2!=NULL), B(p2&&((uintptr_t)p2%16)==0), B(p2&&p2[0]==0));
  unsigned char *p3=malloc_type_zone_calloc(zone,4,8,0);
  P("mtype_calloc nonnull=%d zero=%d", B(p3!=NULL), B(p3&&p3[0]==0&&p3[31]==0));
  unsigned char *p4=malloc_type_zone_memalign(zone,16,32,0);
  P("mtype_memalign nonnull=%d align16=%d", B(p4!=NULL), B(p4&&((uintptr_t)p4%16)==0));
  unsigned char *p5=malloc_type_zone_valloc(zone,32,0);
  P("mtype_valloc nonnull=%d pagealign=%d", B(p5!=NULL), B(p5&&((uintptr_t)p5%(uintptr_t)getpagesize())==0));
  if(p2) malloc_type_zone_free(zone,p2,0);
  if(p3) malloc_type_free(p3,0);
  if(p4) malloc_type_zone_free(zone,p4,0);
  if(p5) malloc_type_free(p5,0);
  malloc_type_free(NULL,0);
  P("mtype_frees ok=1");
  run_child("wrapped_created",child_wrapped);
  void *pa=malloc_zone_malloc_with_options(zone,3,24,0);
  P("mz_align3 null=%d", B(pa==NULL));
  void *pbad=malloc_zone_malloc_with_options(zone,16,24,0);
  P("mz_align16_size24 null=%d", B(pbad==NULL));
  unsigned char *pz=malloc_zone_malloc_with_options(NULL,16,32,1);
  P("mz_nullzone nonnull=%d clear=%d", B(pz!=NULL), B(pz&&pz[0]==0));
  if(pz) malloc_zone_free(zone,pz);
  void *pu=malloc_zone_malloc_with_options(zone,16,32,0xffffULL);
  P("mz_unknownbits nonnull=%d", B(pu!=NULL));
  if(pu) malloc_zone_free(zone,pu);
  malloc_zero_on_free_disable(); malloc_zero_on_free_disable();
  P("zero_on_free_disable called=1");
  P("engaged_secure=%d sanitizer_enabled=%d", malloc_engaged_secure_allocator(), malloc_sanitizer_is_enabled());
  P("mempressure default=0x%lx msl=0x%lx", malloc_memorypressure_mask_default_4libdispatch, malloc_memorypressure_mask_msl_4libdispatch);
  const void *gf=malloc_sanitizer_get_functions();
  static char dummy_san[64];
  malloc_sanitizer_set_functions(dummy_san);
  const void *gf2=malloc_sanitizer_get_functions();
  malloc_sanitizer_set_functions(NULL);
  P("sanitizer_get nonnull=%d set_roundtrip=%d", B(gf!=NULL), B(gf2==(const void*)dummy_san));
  P("malloc_test_flags variant_debug=%d allows_internal_security=%d", malloc_variant_is_debug_4test(), malloc_allows_internal_security_4test());

  sync_addr32=1; errno=0; int sw=os_sync_wait_on_address(&sync_addr32,2,sizeof(sync_addr32),0);
  P("os_sync_mismatch ret=%d err=%d", sw, errno);
  errno=0; int sw2=os_sync_wait_on_address_with_timeout(&sync_addr32,1,sizeof(sync_addr32),0,32,20000000ULL);
  P("os_sync_timeout ret=%d err=%d", sw2, errno);
  errno=0; int sw3=os_sync_wait_on_address_with_timeout(&sync_addr32,1,sizeof(sync_addr32),0,99,1000000ULL);
  P("os_sync_badclock ret=%d err=%d", sw3, errno);
  errno=0; int sw4=os_sync_wait_on_address(&sync_addr32,2,3,0);
  P("os_sync_size3 ret=%d err=%d", sw4, errno);
  errno=0; int sw_s1=os_sync_wait_on_address(&sync_addr32,2,1,0);
  P("os_sync_size1 ret=%d err=%d", sw_s1, errno);
  errno=0; int sw_hi=os_sync_wait_on_address(&sync_addr32,0xdeadbeef00000002ULL,4,0);
  P("os_sync_size4_hi ret=%d err=%d", sw_hi, errno);
  errno=0; int sw_al=os_sync_wait_on_address((char *)&sync_addr32+1,0,4,0);
  P("os_sync_unaligned ret=%d err=%d", sw_al, errno);
  errno=0; int sw_fl=os_sync_wait_on_address(&sync_addr32,0,4,2);
  P("os_sync_badflags ret=%d err=%d", sw_fl, errno);
  int (*uw2)(uint32_t,void*,uint64_t,uint64_t,uint64_t)=(void*)dlsym(RTLD_DEFAULT,"__ulock_wait2");
  uint32_t ulw=1; uint64_t t0=mach_absolute_time();
  int uw2r=uw2?uw2(1|0x01000000,&ulw,1,50000000ULL,0):-999;
  uint64_t dt_ns=(mach_absolute_time()-t0);
  P("ulock_wait2 ret=%d nonzero_dt=%d", uw2r, B(dt_ns>1000000ULL));
  uint64_t past_deadline=mach_absolute_time()-1000000ULL;
  errno=0; int sw5=os_sync_wait_on_address_with_deadline(&sync_addr32,1,sizeof(sync_addr32),0,32,past_deadline);
  P("os_sync_deadline_past ret=%d err=%d", sw5, errno);
  sync_addr32=0;
  sync_ret=-99;
  pthread_t sth; pthread_create(&sth,NULL,sync_waiter,NULL);
  /* robust wake loop: re-wake until the waiter reports success */
  for(int i=0;i<200 && sync_ret!=0;i++){ usleep(10000); sync_addr32=1; os_sync_wake_by_address_any(&sync_addr32,sizeof(sync_addr32),0); }
  pthread_join(sth,NULL);
  P("os_sync_wake waiter_ret=%d", sync_ret);
  errno=0; int wk2=os_sync_wake_by_address_all(&sync_addr32,sizeof(sync_addr32),0);
  P("os_sync_wake_all_nowaiters ret=%d err=%d", wk2, errno);

  os_unfair_lock lk=OS_UNFAIR_LOCK_INIT;
  os_unfair_lock_lock_with_flags(&lk,0); os_unfair_lock_unlock(&lk);
  os_unfair_lock_lock_with_flags(&lk,0x40000); os_unfair_lock_unlock(&lk);
  P("unfair_flags ok=1");
  errno=0; bool tl=os_unfair_lock_trylock_with_options(&lk,0);
  if(tl) os_unfair_lock_unlock(&lk);
  P("unfair_trylock_opts ret=%d err=%d", B(tl), errno);
  run_child("lock_no_tsd",child_lock_no_tsd);

  spin_slow_fn=(void*)dlsym(RTLD_DEFAULT,"_OSSpinLockLockSlow");
  spinword=-1;
  pthread_t spt; pthread_create(&spt,NULL,spin_waiter,NULL);
  usleep(50000); spinword=0; pthread_join(spt,NULL);
  P("spinlock_slow joined=1");

  void *p_sme_memcpy = dlsym(RTLD_DEFAULT, "__sme_memcpy");
  void *p_sme_memset = dlsym(RTLD_DEFAULT, "__sme_memset");
  void *p_sme_memmove = dlsym(RTLD_DEFAULT, "__sme_memmove");
  void *p_sme_memchr = dlsym(RTLD_DEFAULT, "__sme_memchr");
  P("sme_dlsym all_nonnull=%d", B(p_sme_memcpy && p_sme_memset && p_sme_memmove && p_sme_memchr));
  run_child("sme_call", child_sme_call);

  int (*simpsn)(char*,size_t,const char*,...)=(void*)dlsym(RTLD_DEFAULT,"_simple_snprintf");
  char snb[64]={0}; int snr=simpsn?simpsn(snb,sizeof snb,"v=%d-%s",41,"x"):-999;
  P("simple_snprintf ret=%d out=%s", snr, snb);
  char snb2[4]={0}; int snr2=simpsn?simpsn(snb2,sizeof snb2,"v=%d-%s",41,"x"):-999;
  P("simple_snprintf_tiny ret=%d out=%s", snr2, snb2);

  P("jit_supported=%d", pthread_jit_write_protect_supported_np());
  pthread_jit_write_protect_np(1); pthread_jit_write_protect_np(0);
  P("jit_protect_called=1");
  char jitbuf[16]={0}; int jr=pthread_jit_write_with_callback_np(jit_cb,jitbuf);
  P("jit_callback ret=%d buf=%s", jr, jitbuf);
  run_child("jit_null",child_jit_null);
  run_child("freeze_callbacks",child_freeze);
  run_child("introspection",child_intro);
  P("prefer_alternate_cluster=%d", B(pthread_prefer_alternate_cluster_self()!=0));
  { char *fc=(char*)dlsym(RTLD_DEFAULT,"_pthread_tsd_shared_cache_first");
    char *lc=(char*)dlsym(RTLD_DEFAULT,"_pthread_tsd_shared_cache_last");
    P("tsd_cache_range=%td", (ptrdiff_t)(lc-fc)); }

  { void (*sid)(void)=(void*)dlsym(RTLD_DEFAULT,"_si_disable_opendirectory"); if(sid) sid(); }
  { void (*f1)(void)=(void*)dlsym(RTLD_DEFAULT,"mbr_close_connections"); void (*f2)(void)=(void*)dlsym(RTLD_DEFAULT,"lookup_close_connections"); if(f1) f1(); if(f2) f2(); }
  struct addrinfo hints; memset(&hints,0,sizeof hints); hints.ai_family=AF_UNSPEC;
  struct addrinfo *res=NULL; int gai=getaddrinfo("localhost",NULL,&hints,&res);
  P("info_close called=1 gai_after=%d", B(gai==0));
  if(res) freeaddrinfo(res);

  char fifo2[512]; snprintf(fifo2,sizeof fifo2,"%s/fifo2",dirp);
  unlink(lnk); unlink(fifo); unlink(fifo2); unlink(fp);
  char nodep[512]; snprintf(nodep,sizeof nodep,"%s/node1",dirp); unlink(nodep);
  rmdir(dirp);
  close(lfd); close(dfd); close(fd);
  P("done=1");
  return 0;
}
