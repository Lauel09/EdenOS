/* SPDX-License-Identifier: MPL-2.0 */
// C63: libsystem_coreservices dirhelper + private sysdir start.
// Dir layout/mode mirror libsystem_c's darwin/dirhelper.c (ravyn seed,
// /var/folders/<2>/<20hex>/{0,T,C}/, 0700) so confstr() and direct
// _dirhelper() agree. Host-probed shapes: see Docs/compat/C63.md.
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "sysdir.h"

#define DIRHELPER_SEED "ravyn-user-%u"

typedef struct { uint32_t h[5]; uint64_t total; unsigned char block[64]; size_t used; } sha1_ctx;
#define ROL(x,n) (((x)<<(n))|((x)>>(32-(n))))
static uint32_t be32(const unsigned char*p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|(uint32_t)p[3];}
static void put32(unsigned char*p,uint32_t v){p[0]=(unsigned char)(v>>24);p[1]=(unsigned char)(v>>16);p[2]=(unsigned char)(v>>8);p[3]=(unsigned char)v;}
static void sha1_block(sha1_ctx*c,const unsigned char*buf){
	uint32_t w[80],rol,a,b,cc,d,e,t;int i;
	for(i=0;i<16;i++)w[i]=be32(buf+4*i);
	for(i=16;i<80;i++){rol=w[i-3]^w[i-8]^w[i-14]^w[i-16];w[i]=ROL(rol,1);}
	a=c->h[0];b=c->h[1];cc=c->h[2];d=c->h[3];e=c->h[4];
	for(i=0;i<80;i++){uint32_t f,k;
		if(i<20){f=(b&cc)|((~b)&d);k=0x5a827999U;}
		else if(i<40){f=b^cc^d;k=0x6ed9eba1U;}
		else if(i<60){f=(b&cc)|((b|cc)&d);k=0x8f1bbcdcU;}
		else{f=b^cc^d;k=0xca62c1d6U;}
		t=ROL(a,5)+f+e+k+w[i];e=d;d=cc;cc=ROL(b,30);b=a;a=t;}
	c->h[0]+=a;c->h[1]+=b;c->h[2]+=cc;c->h[3]+=d;c->h[4]+=e;}
static void sha1_init(sha1_ctx*c){c->h[0]=0x67452301U;c->h[1]=0xefcdab89U;c->h[2]=0x98badcfeU;c->h[3]=0x10325476U;c->h[4]=0xc3d2e1f0U;c->total=0;c->used=0;}
static void sha1_update(sha1_ctx*c,const unsigned char*p,size_t n){c->total+=n;while(n){size_t room=64-c->used;size_t take=n<room?n:room;memcpy(c->block+c->used,p,take);c->used+=take;p+=take;n-=take;if(c->used==64){sha1_block(c,c->block);c->used=0;}}}
static void sha1_final(sha1_ctx*c,unsigned char out[20]){uint64_t bits=c->total*8;unsigned char pad[72];size_t npad=(c->used<56)?(56-c->used):(120-c->used);int i;memset(pad,0,sizeof(pad));pad[0]=0x80;for(i=0;i<8;i++)pad[npad+i]=(unsigned char)(bits>>(56-8*i));sha1_update(c,pad,npad+8);for(i=0;i<5;i++)put32(out+4*i,c->h[i]);}

static char *user_dir_suffix;

char *
_get_user_dir_suffix(void)
{
	return user_dir_suffix ? strdup(user_dir_suffix) : NULL;
}

int
_set_user_dir_suffix(const char *suffix)
{
	char *copy = NULL;

	if (suffix) {
		copy = strdup(suffix);
		if (!copy)
			return 0;
	}
	free(user_dir_suffix);
	user_dir_suffix = copy;
	return 1;
}

/*
 * Create or validate one directory without following symlinks: predictable
 * 1777 buckets can be attacked with planted symlinks or foreign-owned dirs.
 * lstat() must show a real directory owned by the caller (or root for the
 * shared /var/folders ancestors); reject everything else.
 */
static int
ensure_dir(const char *path, mode_t mode, int shared)
{
	struct stat st;
	if (mkdir(path, mode) == 0) {
		if (chmod(path, mode) != 0) return -1;
		if (lstat(path, &st) != 0) return -1;
		if (!S_ISDIR(st.st_mode) || st.st_uid != geteuid()) { errno = EACCES; return -1; }
		return 0;
	}
	if (errno != EEXIST) return -1;
	if (lstat(path, &st) != 0) return -1;
	if (!S_ISDIR(st.st_mode)) { errno = EEXIST; return -1; }
	if (shared) {
		if (st.st_uid != 0 && st.st_uid != geteuid()) { errno = EACCES; return -1; }
	} else if (st.st_uid != geteuid()) { errno = EACCES; return -1; }
	if (st.st_uid == geteuid() && (st.st_mode & 07777) != mode)
		(void)chmod(path, mode);
	return 0;
}

static char *
build_dir(int which, char *path, size_t pathlen, const char *relative)
{
	sha1_ctx ctx;
	unsigned char digest[20];
	char seed[256], hash[41];
	static const char suffix_ch[3] = { '0', 'T', 'C' };
	static char built[1024];
	const char *base = "/var/folders";
	size_t n;
	int i, created[3];

	if (which < 0 || which > 2 || !path || pathlen == 0) {
		errno = EINVAL;
		return NULL;
	}
	if (user_dir_suffix)
		snprintf(seed, sizeof(seed), DIRHELPER_SEED "-%s", (unsigned)getuid(), user_dir_suffix);
	else
		snprintf(seed, sizeof(seed), DIRHELPER_SEED, (unsigned)getuid());
	sha1_init(&ctx);
	sha1_update(&ctx, (const unsigned char *)seed, strlen(seed));
	sha1_final(&ctx, digest);
	static const char hex[] = "0123456789abcdef";
	for (i = 0; i < 10; i++) {
		hash[2*i] = hex[digest[i] >> 4];
		hash[2*i+1] = hex[digest[i] & 0xf];
	}
	hash[20] = '\0';

	if (relative && relative[0]) {
		n = snprintf(path, pathlen, "%s/%c%c/%s/%c/%s", base, hash[0], hash[1],
		    hash, suffix_ch[which], relative);
	} else {
		n = snprintf(path, pathlen, "%s/%c%c/%s/%c/", base, hash[0], hash[1],
		    hash, suffix_ch[which]);
	}
	if (n >= pathlen) { errno = ENOMEM; return NULL; }

	/* Create tree lazily: base 0755, sticky shared bucket 01777, user 0700. */
	if (ensure_dir(base, 0755, 1) != 0)
		return NULL;
	(void)created;
	snprintf(built, sizeof(built), "%s/%c%c", base, hash[0], hash[1]);
	if (ensure_dir(built, 01777, 1) != 0)
		return NULL;
	snprintf(built, sizeof(built), "%s/%c%c/%s", base, hash[0], hash[1], hash);
	if (ensure_dir(built, 0700, 0) != 0)
		return NULL;
	snprintf(built, sizeof(built), "%s/%c%c/%s/%c", base, hash[0], hash[1], hash,
	    suffix_ch[which]);
	if (ensure_dir(built, 0700, 0) != 0)
		return NULL;
	return path;
}

char *
_dirhelper(int which, char *path, size_t pathlen)
{
	return build_dir(which, path, pathlen, NULL);
}

char *
_dirhelper_relative(int which, char *path, size_t pathlen, const char *relative)
{
	return build_dir(which, path, pathlen, relative);
}

char *
_dirhelper_relative_with_hints(int which, char *path, size_t pathlen,
    const char *relative, uint32_t hints __attribute__((unused)))
{
	// INFO_NEEDED: hints semantics unconfirmed (host returns NULL in-probe).
	return build_dir(which, path, pathlen, relative);
}

char *
__user_local_dirname(int which, char *path, size_t pathlen)
{
	return build_dir(which, path, pathlen, NULL);
}

char *
__user_relative_dirname(int which, char *path, size_t pathlen, const char *relative)
{
	return build_dir(which, path, pathlen, relative);
}

char *
__user_relative_dirname_with_hints(int which, char *path, size_t pathlen,
    const char *relative, uint32_t hints __attribute__((unused)))
{
	return build_dir(which, path, pathlen, relative);
}

int
_dirhelper_test(int which __attribute__((unused)))
{
	// Host-probed: EINVAL for every shape tried (INFO_NEEDED: test-mode API).
	return EINVAL;
}

int
_dirhelper_remove_test(int which __attribute__((unused)))
{
	return EINVAL;
}

void
_idle_exit(void)
{
	// INFO_NEEDED: whether host exits the process is unconfirmed
	// (not called in probes); reset per-user state only.
	free(user_dir_suffix);
	user_dir_suffix = NULL;
}

void
_libcoreservices_fork_child(void)
{
	/* Host-probed: the suffix survives fork_child (C88 probe). */
}

/* Private sysdir start: state is opaque and lib-internal, paired with
 * sysdir_get_next_search_path_enumeration in this lib. */
sysdir_search_path_enumeration_state
sysdir_start_search_path_enumeration_private(
	sysdir_search_path_directory_t dir, sysdir_search_path_domain_mask_t mask)
{
	return sysdir_start_search_path_enumeration(dir, mask);
}

unsigned int
NSStartSearchPathEnumerationPrivate(unsigned int dir, unsigned int mask)
{
	return (unsigned int)sysdir_start_search_path_enumeration(
	    (sysdir_search_path_directory_t)dir,
	    (sysdir_search_path_domain_mask_t)mask);
}
