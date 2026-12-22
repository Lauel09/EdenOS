/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <spawn.h>
#include <signal.h>
#include <sys/sysctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/xattr.h>
#include <copyfile.h>
#include <libproc.h>
#include <dirent.h>
extern char **environ;

static char g_cwd[1024];
static const char *shorten(const char *p, char *buf, size_t n) {
    if (!strncmp(p, g_cwd, strlen(g_cwd))) snprintf(buf, n, "CWD%s", p + strlen(g_cwd));
    else snprintf(buf, n, "%s", p);
    return buf;
}
static void sysctl_str(const char *name) {
    char buf[1024]; size_t len = sizeof(buf); errno = 0;
    int rc = sysctlbyname(name, buf, &len, NULL, 0); int e = errno;
    if (rc == 0) { buf[len < sizeof(buf) ? len : sizeof(buf)-1] = 0; printf("sysctl %s rc=0 len=%zu value=%s\n", name, len, buf); }
    else printf("sysctl %s rc=-1 errno=%d\n", name, e);
}
static void sysctl_int(const char *name) {
    int32_t vals[4] = {-99,-99,-99,-99}; size_t len = sizeof(vals); errno = 0;
    int rc = sysctlbyname(name, vals, &len, NULL, 0); int e = errno;
    if (rc == 0) printf("sysctl %s rc=0 len=%zu v0=%d v1=%d\n", name, len, vals[0], vals[1]);
    else printf("sysctl %s rc=-1 errno=%d\n", name, e);
}
static void sysctl_quad(const char *name) {
    int64_t v = -99; size_t len = sizeof(v); errno = 0;
    int rc = sysctlbyname(name, &v, &len, NULL, 0); int e = errno;
    if (rc == 0) printf("sysctl %s rc=0 len=%zu value=%lld\n", name, len, (long long)v);
    else printf("sysctl %s rc=-1 errno=%d\n", name, e);
}
static int write_file(const char *path, const char *data, mode_t mode) {
    int fd = open(path, O_WRONLY|O_CREAT|O_TRUNC, 0600); if (fd < 0) return -1;
    write(fd, data, strlen(data)); close(fd); chmod(path, mode); return 0;
}
static void print_file(const char *tag, const char *path) {
    char buf[256] = {0}; int fd = open(path, O_RDONLY);
    if (fd < 0) { printf("%s %s open=-1 errno=%d\n", tag, path, errno); return; }
    ssize_t n = read(fd, buf, sizeof(buf)-1); close(fd);
    struct stat st; stat(path, &st);
    printf("%s %s read=%zd mode=%03o size=%lld data=%s\n", tag, path, n, st.st_mode & 0777, (long long)st.st_size, n>=0?buf:"");
}
static int cmpstr(const void *a, const void *b){ return strcmp(*(char*const*)a, *(char*const*)b); }

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 1 && !strcmp(argv[1], "child-basic")) { printf("CHILD basic-ok\n"); fflush(stdout); return 7; }
    if (argc > 1 && !strcmp(argv[1], "child-pgrp")) { printf("CHILD pgrp-eq=%d\n", getpgrp()==getpid()); fflush(stdout); return 3; }
    if (argc > 1 && !strcmp(argv[1], "child-susp")) { printf("CHILD susp-ok\n"); fflush(stdout); return 5; }
    getcwd(g_cwd, sizeof(g_cwd));
    printf("C25-BEGIN\n");
    sysctl_str("kern.ostype"); sysctl_str("kern.osproductversion"); sysctl_str("kern.osversion");
    sysctl_str("kern.osrelease"); sysctl_int("kern.osrevision");
    sysctl_str("hw.machine"); sysctl_str("hw.model");
    const char *opts[] = {"hw.optional.arm64","hw.optional.arm64e","hw.optional.floatingpoint","hw.optional.neon","hw.optional.neon_hpfp","hw.optional.neon_fp16","hw.optional.armv8_1_atomics","hw.optional.armv8_crc32","hw.optional.armv8_2_fhm","hw.optional.watchpoint","hw.optional.breakpoint","hw.optional.x86_64","hw.optional.sse2","hw.optional.avx2_0","hw.optional.aes","hw.optional.avx512f","hw.optional.mmx",NULL};
    for (int i=0; opts[i]; i++) sysctl_int(opts[i]);
    sysctl_quad("hw.pagesize"); sysctl_quad("hw.pagesize32");
    { int v=-1; size_t l=sizeof(v); int rc=sysctlbyname("vm.pagesize",&v,&l,NULL,0); printf("sysctl vm.pagesize rc=%d len=%zu value=%d errno=%d\n",rc,l,v,rc?errno:0); }
    printf("pagesize getpagesize=%d sysconf=%lld\n", getpagesize(), (long long)sysconf(_SC_PAGESIZE));
    printf("flags spawn RESETIDS=%#x SETPGROUP=%#x SETSIGMASK=%#x SETSIGDEF=%#x START_SUSPENDED=%#x SETEXEC=%#x CLOEXEC_DEFAULT=%#x\n",
#ifdef POSIX_SPAWN_RESETIDS
        POSIX_SPAWN_RESETIDS,
#else
        -1,
#endif
#ifdef POSIX_SPAWN_SETPGROUP
        POSIX_SPAWN_SETPGROUP,
#else
        -1,
#endif
#ifdef POSIX_SPAWN_SETSIGMASK
        POSIX_SPAWN_SETSIGMASK,
#else
        -1,
#endif
#ifdef POSIX_SPAWN_SETSIGDEF
        POSIX_SPAWN_SETSIGDEF,
#else
        -1,
#endif
#ifdef POSIX_SPAWN_START_SUSPENDED
        POSIX_SPAWN_START_SUSPENDED,
#else
        -1,
#endif
#ifdef POSIX_SPAWN_SETEXEC
        POSIX_SPAWN_SETEXEC,
#else
        -1,
#endif
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
        POSIX_SPAWN_CLOEXEC_DEFAULT
#else
        -1
#endif
        );
    /* setup work files */
    mkdir("c25work", 0755);
    write_file("c25work/src.txt", "hello-c25\n", 0640);
    setxattr("c25work/src.txt", "com.c25.test", "xv1", 3, 0, 0);
    /* clonefile */
    { errno=0; int rc=clonefile("c25work/src.txt","c25work/clone.txt",0); printf("clonefile ok rc=%d errno=%d\n",rc,errno?errno:0); print_file("clonefile-out","c25work/clone.txt");
      char xb[64]={0}; ssize_t xn=getxattr("c25work/clone.txt","com.c25.test",xb,sizeof(xb),0,0); printf("clonefile-out xattr=%zd data=%s errno=%d\n",xn,xn>=0?xb:"",xn>=0?0:errno);
      errno=0; rc=clonefile("c25work/src.txt","c25work/clone.txt",0); printf("clonefile-exists rc=%d errno=%d\n",rc,errno);
      errno=0; rc=clonefile("c25work/nope.txt","c25work/clone2.txt",0); printf("clonefile-missing rc=%d errno=%d\n",rc,errno);
      errno=0; rc=clonefile("c25work","c25work/clonedir",0); printf("clonefile-dir rc=%d errno=%d\n",rc,errno); }
    /* copyfile */
    { errno=0; int rc=copyfile("c25work/src.txt","c25work/copy.txt",NULL,COPYFILE_DATA|COPYFILE_STAT|COPYFILE_XATTR); printf("copyfile ok rc=%d errno=%d\n",rc,errno?errno:0); print_file("copyfile-out","c25work/copy.txt");
      char xb[64]={0}; ssize_t xn=getxattr("c25work/copy.txt","com.c25.test",xb,sizeof(xb),0,0); printf("copyfile-out xattr=%zd data=%s errno=%d\n",xn,xn>=0?xb:"",xn>=0?0:errno);
      errno=0; rc=copyfile("c25work/nope.txt","c25work/copy2.txt",NULL,0); printf("copyfile-missing rc=%d errno=%d\n",rc,errno);
      errno=0; rc=copyfile("c25work/src.txt","c25work/copyclone.txt",NULL,COPYFILE_DATA|COPYFILE_STAT|COPYFILE_XATTR|COPYFILE_CLONE); printf("copyclone rc=%d errno=%d\n",rc,rc?errno:0); print_file("copyclone-out","c25work/copyclone.txt");
      errno=0; rc=copyfile("c25work/src.txt","c25work/copycloneforce.txt",NULL,COPYFILE_DATA|COPYFILE_STAT|COPYFILE_XATTR|COPYFILE_CLONE_FORCE); printf("copycloneforce rc=%d errno=%d\n",rc,rc?errno:0);
      errno=0; rc=clonefileat(AT_FDCWD,"c25work/src.txt",AT_FDCWD,"c25work/cloneat.txt",0); printf("clonefileat rc=%d errno=%d\n",rc,rc?errno:0);
      { int sfd=open("c25work/src.txt",O_RDONLY); errno=0; rc=sfd>=0?fclonefileat(sfd,AT_FDCWD,"c25work/fclone.txt",0):-1; printf("fclonefileat rc=%d errno=%d\n",rc,rc?errno:0); if(sfd>=0)close(sfd); } }
    /* fcopyfile */
    { int s=open("c25work/src.txt",O_RDONLY); int d=open("c25work/fcopy.txt",O_WRONLY|O_CREAT|O_TRUNC,0600); errno=0; int rc=(s>=0&&d>=0)?fcopyfile(s,d,NULL,COPYFILE_DATA):-1; printf("fcopyfile rc=%d errno=%d\n",rc,rc?errno:0); if(s>=0)close(s); if(d>=0)close(d); print_file("fcopyfile-out","c25work/fcopy.txt"); }
    /* F_GETPATH */
    { char pbuf[1024]={0}; int fd=open("c25work/src.txt",O_RDONLY); errno=0; int rc=fcntl(fd,F_GETPATH,pbuf); int e=errno; char sb[1100]; printf("fgetpath-file rc=%d errno=%d path=%s\n",rc,e,shorten(rc==0?pbuf:"",sb,sizeof(sb))); if(fd>=0)close(fd);
      int pfd[2]; pipe(pfd); memset(pbuf,0,sizeof(pbuf)); errno=0; rc=fcntl(pfd[0],F_GETPATH,pbuf); printf("fgetpath-pipe rc=%d errno=%d\n",rc,errno); close(pfd[0]); close(pfd[1]);
      int dfd=open("c25work",O_RDONLY); memset(pbuf,0,sizeof(pbuf)); errno=0; rc=fcntl(dfd,F_GETPATH,pbuf); printf("fgetpath-dir rc=%d errno=%d path=%s\n",rc,errno,shorten(rc==0?pbuf:"",sb,sizeof(sb))); if(dfd>=0)close(dfd);
      errno=0; rc=fcntl(9999,F_GETPATH,pbuf); printf("fgetpath-badfd rc=%d errno=%d\n",rc,errno);
      { int fd2=open("c25work/src.txt",O_RDONLY); char pb2[1024]={0}; errno=0; rc=fd2>=0?fcntl(fd2,F_GETPATH_NOFIRMLINK,pb2):-1; const char *sfx="/c25work/src.txt"; size_t bl=strlen(pb2),sl2=strlen(sfx); printf("fgetpath-nofirmlink rc=%d errno=%d tailmatch=%d\n",rc,rc?errno:0,(rc==0&&bl>=sl2&&!strcmp(pb2+bl-sl2,sfx))); if(fd2>=0)close(fd2); } }
    /* getattrlistbulk */
    write_file("c25work/aaa.txt","A",0644); write_file("c25work/zzz.txt","ZZ",0644); mkdir("c25work/subdir",0755);
    { int dfd=open("c25work",O_RDONLY);
      struct attrlist al; memset(&al,0,sizeof(al)); al.bitmapcount=ATTR_BIT_MAP_COUNT; al.commonattr=ATTR_CMN_NAME|ATTR_CMN_OBJID|ATTR_CMN_RETURNED_ATTRS;
      char buf[16384]; memset(buf,0,sizeof(buf)); errno=0; int cnt=getattrlistbulk(dfd,&al,buf,sizeof(buf),FSOPT_PACK_INVAL_ATTRS); int e=errno;
      char *names[64]; int nn=0; char *p=buf; char *end=buf+sizeof(buf);
      static char store[64][256];
      if (cnt>0) { for(int i=0;i<cnt && p<end && nn<64;i++){ uint32_t elen; memcpy(&elen,p,4); if(elen==0||p+elen>end) break; struct attrreference *ref=(void*)(p+24); char *nm=(char*)ref+ref->attr_dataoffset; if(ref->attr_dataoffset<0||nm<buf||nm>=end) break; long maxsl=end-nm; if(maxsl>250)maxsl=250; int sl=0; while(sl<maxsl && nm[sl]) sl++; snprintf(store[nn],256,"%.*s",sl,nm); names[nn]=store[nn]; nn++; p+=elen; } }
      qsort(names,nn,sizeof(char*),cmpstr);
      printf("getattrlistbulk rc=%d errno=%d count=%d names=",cnt,e,cnt); for(int i=0;i<nn;i++) printf("%s%s",i?",":"",names[i]); printf("\n");
      if(dfd>=0)close(dfd); }
    { struct attrlist al; memset(&al,0,sizeof(al)); al.bitmapcount=ATTR_BIT_MAP_COUNT; al.commonattr=ATTR_CMN_NAME; char buf[4096]; memset(buf,0,sizeof(buf)); errno=0; int rc=getattrlist("c25work/src.txt",&al,buf,sizeof(buf),0); printf("getattrlist-file rc=%d errno=%d\n",rc,errno?errno:0); }
    /* proc_pidpath */
    { char buf[4096]={0}; errno=0; int rc=proc_pidpath(getpid(),buf,sizeof(buf)); int e=errno; const char *base=strrchr(buf,'/'); base=base?base+1:buf; int selfok = (argc>0 && strrchr(argv[0],'/') && !strcmp(base,strrchr(argv[0],'/')+1)) || !strcmp(base,argv[0]); printf("proc_pidpath-self rcok=%d errno=%d basename=%s selfmatch=%d\n",rc>0,e,rc>0?base:"",selfok);
      memset(buf,0,sizeof(buf)); errno=0; rc=proc_pidpath(1,buf,sizeof(buf)); base=strrchr(buf,'/'); base=base?base+1:buf; printf("proc_pidpath-pid1 rc=%d errno=%d basename=%s\n",rc,errno,rc>0?base:"");
      memset(buf,0,sizeof(buf)); errno=0; rc=proc_pidpath(999999,buf,sizeof(buf)); printf("proc_pidpath-bad rc=%d errno=%d\n",rc,errno);
      errno=0; rc=proc_pidpath(getpid(),buf,4); printf("proc_pidpath-small rc=%d errno=%d\n",rc,errno); }
    /* posix_spawn */
    { posix_spawnattr_t at; posix_spawnattr_init(&at);
      short gf=0; short pg=12345; int rc=posix_spawnattr_getflags(&at,&gf); printf("spawnattr-init getflags rc=%d flags=%#x\n",rc,gf);
      posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP|POSIX_SPAWN_SETSIGMASK|POSIX_SPAWN_RESETIDS); posix_spawnattr_getflags(&at,&gf); printf("spawnattr-set getflags=%#x\n",gf);
      posix_spawnattr_setpgroup(&at,0); pid_t pg2=-1; posix_spawnattr_getpgroup(&at,&pg2); printf("spawnattr-pgroup get=%d rc-set0\n",(int)pg2);
      sigset_t ss; sigemptyset(&ss); sigaddset(&ss,SIGTERM); posix_spawnattr_setsigmask(&at,&ss); sigset_t ss2; sigemptyset(&ss2); int rc2=posix_spawnattr_getsigmask(&at,&ss2); printf("spawnattr-sigmask rc=%d term=%d\n",rc2,sigismember(&ss2,SIGTERM));
      { posix_spawnattr_t at3; posix_spawnattr_init(&at3); posix_spawnattr_setflags(&at3,POSIX_SPAWN_CLOEXEC_DEFAULT); short gf3=0; posix_spawnattr_getflags(&at3,&gf3); printf("spawnattr-cloexec getflags=%#x\n",gf3); posix_spawnattr_destroy(&at3); }
      posix_spawnattr_destroy(&at); (void)pg; }
    { char *args[] = {argv[0],"child-basic",NULL}; pid_t pid=-1; int rc=posix_spawn(&pid,argv[0],NULL,NULL,args,environ); int st=0; pid_t w = rc==0?waitpid(pid,&st,0):-1; printf("spawn-basic rc=%d pidgt0=%d waitok=%d status=%d exit=%d\n",rc,pid>0,w>0,WIFEXITED(st)?1:0,WIFEXITED(st)?WEXITSTATUS(st):-1);
      char *args2[] = {argv[0],"child-pgrp",NULL}; posix_spawnattr_t at; posix_spawnattr_init(&at); posix_spawnattr_setflags(&at,POSIX_SPAWN_SETPGROUP); posix_spawnattr_setpgroup(&at,0); pid=-1; rc=posix_spawn(&pid,argv[0],&at,NULL,args2,environ); st=0; w=rc==0?waitpid(pid,&st,0):-1; printf("spawn-pgrp rc=%d waitok=%d exit=%d\n",rc,w>0,WIFEXITED(st)?WEXITSTATUS(st):-1); posix_spawnattr_destroy(&at);
      posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa); posix_spawn_file_actions_addopen(&fa,1,"c25work/spawnout.txt",O_WRONLY|O_CREAT|O_TRUNC,0644);
      pid=-1; rc=posix_spawn(&pid,argv[0],NULL,&fa,args,environ); st=0; w=rc==0?waitpid(pid,&st,0):-1; printf("spawn-fileaction rc=%d waitok=%d exit=%d\n",rc,w>0,(rc==0&&WIFEXITED(st))?WEXITSTATUS(st):-1); posix_spawn_file_actions_destroy(&fa); print_file("spawnout","c25work/spawnout.txt");
      char *args3[] = {"/nonexistent-c25-bin",NULL}; pid=-1; errno=0; rc=posix_spawn(&pid,"/nonexistent-c25-bin",NULL,NULL,args3,environ); printf("spawn-missing rc=%d\n",rc); (void)errno;
      char *args4[] = {argv[0],"child-susp",NULL}; posix_spawnattr_t at2; posix_spawnattr_init(&at2); posix_spawnattr_setflags(&at2,POSIX_SPAWN_START_SUSPENDED); pid=-1; rc=posix_spawn(&pid,argv[0],&at2,NULL,args4,environ); st=0;
      if(rc==0){ kill(pid,SIGCONT); w=waitpid(pid,&st,0); } else w=-1; printf("spawn-suspended rc=%d waitok=%d exit=%d\n",rc,w>0,WIFEXITED(st)?WEXITSTATUS(st):-1); posix_spawnattr_destroy(&at2); }
    printf("C25-END\n");
    return 0;
}
