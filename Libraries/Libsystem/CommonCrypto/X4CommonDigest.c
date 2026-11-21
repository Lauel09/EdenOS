/*
 * X4CommonDigest.c - user-space CommonCrypto digest bridge for ravynOS.
 *
 * Implements the Apple CommonCrypto digest ABI (the CC_{MD5,SHA1,SHA224,
 * SHA256,SHA384,SHA512}_{Init,Update,Final} and one-shot symbols) on top of
 * the corecrypto digest model sprint 1 added in corecrypto_stubs.c.  This is
 * ravyn-original glue: the algorithms are the published FIPS 180-4 / RFC 1321
 * digests and the context layouts are Apple's *public* ABI.
 *
 * Apple: /usr/include/CommonCrypto/CommonDigest.h (CC_MD5_CTX, CC_SHA1_CTX,
 *        CC_SHA256_CTX, CC_SHA512_CTX layouts; CC_LONG/CC_LONG64 widths);
 *        Libraries/Libsystem/corecrypto_stubs.c (ccdigest_init/update model).
 * SDK:   MacOSX.sdk/usr/include/CommonCrypto/CommonDigest.h
 * host probe: tools/tests/X4-ccprobe.c (identical digests host vs guest).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Apple's public ABI: CC_LONG = uint32_t, CC_LONG64 = uint64_t.  Structs
 * below are byte-for-byte MacOSX.sdk/usr/include/CommonCrypto/CommonDigest.h. */
typedef uint32_t CC_LONG;
typedef uint64_t CC_LONG64;

typedef struct {
    CC_LONG A, B, C, D;          /* chaining state */
    CC_LONG Nl, Nh;              /* 64-bit message bit count (low, high) */
    CC_LONG data[16];            /* partial block, as little-endian words */
    int num;                     /* bytes currently in data[] */
} CC_MD5_CTX;

typedef struct {
    CC_LONG h0, h1, h2, h3, h4;  /* chaining state */
    CC_LONG Nl, Nh;              /* 64-bit message bit count */
    CC_LONG data[16];
    int num;
} CC_SHA1_CTX;

typedef struct {
    CC_LONG count[2];            /* 64-bit message bit count (low, high) */
    CC_LONG hash[8];             /* chaining state */
    CC_LONG wbuf[16];            /* partial 64-byte block */
} CC_SHA256_CTX;

typedef struct {
    CC_LONG64 count[2];          /* 128-bit message bit count (low, high) */
    CC_LONG64 hash[8];           /* chaining state */
    CC_LONG64 wbuf[16];          /* partial 128-byte block */
} CC_SHA512_CTX;

#define MD5_DIGEST_LENGTH   16
#define SHA1_DIGEST_LENGTH  20
#define SHA224_DIGEST_LENGTH 28
#define SHA256_DIGEST_LENGTH 32
#define SHA384_DIGEST_LENGTH 48
#define SHA512_DIGEST_LENGTH 64

/* ---------------- byte order ---------------- */
static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void stle32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}
static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void stbe32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);  p[3] = (unsigned char)v;
}
static uint64_t be64(const unsigned char *p) {
    uint64_t v = 0; int i; for (i = 0; i < 8; i++) v = (v << 8) | p[i]; return v;
}
static void stbe64(unsigned char *p, uint64_t v) {
    int i; for (i = 7; i >= 0; i--) { p[i] = (unsigned char)v; v >>= 8; }
}
static uint32_t rol32(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static uint32_t ror32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
static uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

/* ================= MD5 (RFC 1321) ================= */
static const uint32_t md5_k[64] = {
 0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
 0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
 0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
 0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
 0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
 0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
 0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
 0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
};
static const int md5_s[64] = {
 7,12,17,22, 7,12,17,22, 7,12,17,22, 7,12,17,22,
 5, 9,14,20, 5, 9,14,20, 5, 9,14,20, 5, 9,14,20,
 4,11,16,23, 4,11,16,23, 4,11,16,23, 4,11,16,23,
 6,10,15,21, 6,10,15,21, 6,10,15,21, 6,10,15,21
};
static void md5_compress(CC_MD5_CTX *c, const unsigned char *p) {
    uint32_t m[16]; int i;
    for (i = 0; i < 16; i++) m[i] = le32(p + 4 * i);
    uint32_t a = c->A, b = c->B, cc = c->C, d = c->D;
    for (i = 0; i < 64; i++) {
        uint32_t f; int g;
        if (i < 16)      { f = (b & cc) | (~b & d);      g = i; }
        else if (i < 32) { f = (d & b) | (~d & cc);      g = (5*i + 1) % 16; }
        else if (i < 48) { f = b ^ cc ^ d;               g = (3*i + 5) % 16; }
        else             { f = cc ^ (b | ~d);            g = (7*i) % 16; }
        uint32_t tmp = d; d = cc; cc = b;
        b = b + rol32(a + f + md5_k[i] + m[g], md5_s[i]);
        a = tmp;
    }
    c->A += a; c->B += b; c->C += cc; c->D += d;
}
int CC_MD5_Init(CC_MD5_CTX *c) {
    c->A = 0x67452301; c->B = 0xefcdab89; c->C = 0x98badcfe; c->D = 0x10325476;
    c->Nl = c->Nh = 0; c->num = 0;
    memset(c->data, 0, sizeof(c->data));
    return 1;
}
static void md5_count(CC_MD5_CTX *c, CC_LONG len) {
    CC_LONG old = c->Nl; c->Nl += (len << 3);
    if (c->Nl < old) c->Nh++;
    c->Nh += (len >> 29);
}
int CC_MD5_Update(CC_MD5_CTX *c, const void *v, CC_LONG len) {
    const unsigned char *p = v;
    md5_count(c, len);
    if (c->num) {
        int n = 64 - c->num;
        if ((CC_LONG)n > len) n = (int)len;
        memcpy((unsigned char *)c->data + c->num, p, n);
        c->num += n; p += n; len -= n;
        if (c->num == 64) {
            unsigned char blk[64]; int i;
            for (i = 0; i < 16; i++) stle32(blk + 4*i, c->data[i]);
            md5_compress(c, blk); c->num = 0;
        }
    }
    while (len >= 64) { md5_compress(c, p); p += 64; len -= 64; }
    if (len) { memcpy(c->data, p, len); c->num = (int)len; }
    return 1;
}
int CC_MD5_Final(unsigned char *md, CC_MD5_CTX *c) {
    unsigned char tail[128]; int n = c->num;
    memcpy(tail, c->data, n); tail[n++] = 0x80;
    if (n > 56) { memset(tail + n, 0, 64 - n); n = 64; }
    memset(tail + n, 0, 56 - n);
    stle32(tail + 56, c->Nl); stle32(tail + 60, c->Nh);
    /* md5_compress reads little-endian words; tail already in that form. */
    { CC_LONG saved[16]; int i;
      for (i = 0; i < 16; i++) saved[i] = c->data[i];
      for (i = 0; i < 16; i++) c->data[i] = le32(tail + 4*i);
      md5_compress(c, tail);
      for (i = 0; i < 16; i++) c->data[i] = saved[i]; }
    stle32(md, c->A); stle32(md + 4, c->B);
    stle32(md + 8, c->C); stle32(md + 12, c->D);
    memset(c, 0, sizeof(*c));
    return 1;
}
unsigned char *CC_MD5(const void *d, CC_LONG n, unsigned char *md) {
    if (!md) return NULL;
    CC_MD5_CTX c; CC_MD5_Init(&c); CC_MD5_Update(&c, d, n); CC_MD5_Final(md, &c);
    return md;
}

/* ================= SHA-1 (FIPS 180-4) ================= */
static uint32_t rol1(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static void sha1_compress(CC_SHA1_CTX *c, const unsigned char *p) {
    uint32_t w[80]; int i;
    for (i = 0; i < 16; i++) w[i] = be32(p + 4*i);
    for (i = 16; i < 80; i++) w[i] = rol1(w[i-3]^w[i-8]^w[i-14]^w[i-16], 1);
    uint32_t a=c->h0,b=c->h1,cc=c->h2,d=c->h3,e=c->h4;
    for (i = 0; i < 80; i++) {
        uint32_t f,k,t;
        if (i<20){f=(b&cc)|((~b)&d);k=0x5a827999;}
        else if(i<40){f=b^cc^d;k=0x6ed9eba1;}
        else if(i<60){f=(b&cc)|(b&d)|(cc&d);k=0x8f1bbcdc;}
        else{f=b^cc^d;k=0xca62c1d6;}
        t=rol1(a,5)+f+e+k+w[i]; e=d; d=cc; cc=rol1(b,30); b=a; a=t;
    }
    c->h0+=a;c->h1+=b;c->h2+=cc;c->h3+=d;c->h4+=e;
}
int CC_SHA1_Init(CC_SHA1_CTX *c) {
    c->h0=0x67452301;c->h1=0xefcdab89;c->h2=0x98badcfe;c->h3=0x10325476;c->h4=0xc3d2e1f0;
    c->Nl=c->Nh=0;c->num=0;memset(c->data,0,sizeof(c->data));return 1;
}
static void sha1_count(CC_SHA1_CTX *c, CC_LONG len) {
    CC_LONG old=c->Nl; c->Nl += (len<<3); if(c->Nl<old)c->Nh++; c->Nh += (len>>29);
}
int CC_SHA1_Update(CC_SHA1_CTX *c, const void *v, CC_LONG len) {
    const unsigned char *p=v; sha1_count(c,len);
    if (c->num) {
        int n=64-c->num; if((CC_LONG)n>len)n=(int)len;
        memcpy((unsigned char*)c->data+c->num,p,n); c->num+=n;p+=n;len-=n;
        if(c->num==64){unsigned char blk[64];int i;for(i=0;i<16;i++)stbe32(blk+4*i,c->data[i]);sha1_compress(c,blk);c->num=0;}
    }
    while(len>=64){sha1_compress(c,p);p+=64;len-=64;}
    if(len){memcpy(c->data,p,len);c->num=(int)len;}
    return 1;
}
int CC_SHA1_Final(unsigned char *md, CC_SHA1_CTX *c) {
    unsigned char tail[128]; int n=c->num;
    memcpy(tail,c->data,n); tail[n++]=0x80;
    if(n>56){memset(tail+n,0,64-n);n=64;}
    memset(tail+n,0,56-n);
    stbe32(tail+56,c->Nh); stbe32(tail+60,c->Nl);
    { int i; for(i=0;i<16;i++)c->data[i]=0; sha1_compress(c,tail); }
    stbe32(md,c->h0);stbe32(md+4,c->h1);stbe32(md+8,c->h2);stbe32(md+12,c->h3);stbe32(md+16,c->h4);
    memset(c,0,sizeof(*c)); return 1;
}
unsigned char *CC_SHA1(const void *d, CC_LONG n, unsigned char *md) {
    if(!md)return NULL; CC_SHA1_CTX c; CC_SHA1_Init(&c);CC_SHA1_Update(&c,d,n);CC_SHA1_Final(md,&c);return md;
}

/* ================= SHA-224 / SHA-256 (FIPS 180-4) ================= */
static const uint32_t k256[64] = {
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
 0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
 0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
 0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
 0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static void sha256_compress(uint32_t h[8], const unsigned char *p) {
    uint32_t w[64]; int i;
    for(i=0;i<16;i++)w[i]=be32(p+4*i);
    for(i=16;i<64;i++){
        uint32_t s0=ror32(w[i-15],7)^ror32(w[i-15],18)^(w[i-15]>>3);
        uint32_t s1=ror32(w[i-2],17)^ror32(w[i-2],19)^(w[i-2]>>10);
        w[i]=w[i-16]+s0+w[i-7]+s1;
    }
    uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
    for(i=0;i<64;i++){
        uint32_t S1=ror32(e,6)^ror32(e,11)^ror32(e,25);
        uint32_t ch=(e&f)^((~e)&g);
        uint32_t t1=hh+S1+ch+k256[i]+w[i];
        uint32_t S0=ror32(a,2)^ror32(a,13)^ror32(a,22);
        uint32_t maj=(a&b)^(a&c)^(b&c);
        uint32_t t2=S0+maj;
        hh=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
    }
    h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
}
static uint32_t sha256_initial[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
static uint32_t sha224_initial[8]={0xc1059ed8,0x367cd507,0x3070dd17,0xf70e5939,0xffc00b31,0x68581511,0x64f98fa7,0xbefa4fa4};
static void sha256_init_ctx(CC_SHA256_CTX *c, const uint32_t iv[8]) {
    c->count[0]=c->count[1]=0; memcpy(c->hash,iv,8*sizeof(uint32_t)); memset(c->wbuf,0,64);
}
static void sha256_update_ctx(CC_SHA256_CTX *c, const void *v, CC_LONG len) {
    const unsigned char *p=v;
    /* count is total bits; partial length lives in low 6 bits of byte count */
    unsigned int num = (c->count[0] >> 3) & 0x3f;
    uint64_t bits = ((uint64_t)c->count[1]<<32)|c->count[0];
    bits += (uint64_t)len*8;
    c->count[0]=(uint32_t)bits; c->count[1]=(uint32_t)(bits>>32);
    if(num){
        unsigned int n=64-num; if(n>len)n=len;
        memcpy((unsigned char*)c->wbuf+num,p,n);num+=n;p+=n;len-=n;
        if(num==64){sha256_compress(c->hash,(const unsigned char*)c->wbuf);num=0;}
    }
    while(len>=64){sha256_compress(c->hash,p);p+=64;len-=64;}
    if(len)memcpy(c->wbuf,p,len);
}
static void sha256_final_ctx(unsigned char *md, CC_SHA256_CTX *c, size_t outlen) {
    unsigned char tail[128];
    unsigned int num = (c->count[0] >> 3) & 0x3f;
    uint64_t bits = ((uint64_t)c->count[1]<<32)|c->count[0];
    memcpy(tail,c->wbuf,num); tail[num++]=0x80;
    if(num>56){memset(tail+num,0,64-num);num=64;sha256_compress(c->hash,tail);num=0;}
    memset(tail+num,0,56-num);
    stbe64(tail+56,bits);
    sha256_compress(c->hash,tail);
    { int i; for(i=0;i<(int)outlen/4;i++)stbe32(md+4*i,c->hash[i]); }
    memset(c,0,sizeof(*c));
}
int CC_SHA256_Init(CC_SHA256_CTX *c){sha256_init_ctx(c,sha256_initial);return 1;}
int CC_SHA224_Init(CC_SHA256_CTX *c){sha256_init_ctx(c,sha224_initial);return 1;}
int CC_SHA256_Update(CC_SHA256_CTX *c,const void*d,CC_LONG n){sha256_update_ctx(c,d,n);return 1;}
int CC_SHA224_Update(CC_SHA256_CTX *c,const void*d,CC_LONG n){sha256_update_ctx(c,d,n);return 1;}
int CC_SHA256_Final(unsigned char *md,CC_SHA256_CTX *c){sha256_final_ctx(md,c,32);return 1;}
int CC_SHA224_Final(unsigned char *md,CC_SHA256_CTX *c){sha256_final_ctx(md,c,28);return 1;}
unsigned char *CC_SHA256(const void*d,CC_LONG n,unsigned char*md){if(!md)return NULL;CC_SHA256_CTX c;CC_SHA256_Init(&c);CC_SHA256_Update(&c,d,n);CC_SHA256_Final(md,&c);return md;}
unsigned char *CC_SHA224(const void*d,CC_LONG n,unsigned char*md){if(!md)return NULL;CC_SHA256_CTX c;CC_SHA224_Init(&c);CC_SHA224_Update(&c,d,n);CC_SHA224_Final(md,&c);return md;}

/* ================= SHA-384 / SHA-512 (FIPS 180-4) ================= */
static const uint64_t k512[80]={
 0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
 0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
 0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
 0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
 0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
 0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
 0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
 0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
 0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
 0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
 0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
 0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
 0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
 0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
 0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
 0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
 0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
 0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
 0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
 0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL
};
static void sha512_compress(uint64_t h[8], const unsigned char *p) {
    uint64_t w[80]; int i;
    for(i=0;i<16;i++)w[i]=be64(p+8*i);
    for(i=16;i<80;i++){
        uint64_t s0=ror64(w[i-15],1)^ror64(w[i-15],8)^(w[i-15]>>7);
        uint64_t s1=ror64(w[i-2],19)^ror64(w[i-2],61)^(w[i-2]>>6);
        w[i]=w[i-16]+s0+w[i-7]+s1;
    }
    uint64_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
    for(i=0;i<80;i++){
        uint64_t S1=ror64(e,14)^ror64(e,18)^ror64(e,41);
        uint64_t ch=(e&f)^((~e)&g);
        uint64_t t1=hh+S1+ch+k512[i]+w[i];
        uint64_t S0=ror64(a,28)^ror64(a,34)^ror64(a,39);
        uint64_t maj=(a&b)^(a&c)^(b&c);
        uint64_t t2=S0+maj;
        hh=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
    }
    h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
}
static uint64_t sha512_initial[8]={0x6a09e667f3bcc908ULL,0xbb67ae8584caa73bULL,0x3c6ef372fe94f82bULL,0xa54ff53a5f1d36f1ULL,0x510e527fade682d1ULL,0x9b05688c2b3e6c1fULL,0x1f83d9abfb41bd6bULL,0x5be0cd19137e2179ULL};
static uint64_t sha384_initial[8]={0xcbbb9d5dc1059ed8ULL,0x629a292a367cd507ULL,0x9159015a3070dd17ULL,0x152fecd8f70e5939ULL,0x67332667ffc00b31ULL,0x8eb44a8768581511ULL,0xdb0c2e0d64f98fa7ULL,0x47b5481dbefa4fa4ULL};
static void sha512_init_ctx(CC_SHA512_CTX *c,const uint64_t iv[8]){c->count[0]=c->count[1]=0;memcpy(c->hash,iv,8*sizeof(uint64_t));memset(c->wbuf,0,128);}
static void sha512_update_ctx(CC_SHA512_CTX *c,const void *v,CC_LONG len){
    const unsigned char *p=v;
    unsigned int num=(unsigned int)((c->count[0]>>3)&0x7f);
    c->count[0]+= (uint64_t)len*8; if(c->count[0]<(uint64_t)len*8)c->count[1]++;
    if(num){
        unsigned int n=128-num; if(n>len)n=len;
        memcpy((unsigned char*)c->wbuf+num,p,n);num+=n;p+=n;len-=n;
        if(num==128){sha512_compress(c->hash,(const unsigned char*)c->wbuf);num=0;}
    }
    while(len>=128){sha512_compress(c->hash,p);p+=128;len-=128;}
    if(len)memcpy(c->wbuf,p,len);
}
static void sha512_final_ctx(unsigned char *md,CC_SHA512_CTX *c,size_t outlen){
    unsigned char tail[256]; unsigned int num=(unsigned int)((c->count[0]>>3)&0x7f);
    memcpy(tail,c->wbuf,num); tail[num++]=0x80;
    if(num>112){memset(tail+num,0,128-num);num=128;sha512_compress(c->hash,tail);num=0;}
    memset(tail+num,0,112-num);
    stbe64(tail+112,c->count[1]); stbe64(tail+120,c->count[0]);
    sha512_compress(c->hash,tail);
    { int i; for(i=0;i<(int)outlen/8;i++)stbe64(md+8*i,c->hash[i]); }
    memset(c,0,sizeof(*c));
}
int CC_SHA512_Init(CC_SHA512_CTX *c){sha512_init_ctx(c,sha512_initial);return 1;}
int CC_SHA384_Init(CC_SHA512_CTX *c){sha512_init_ctx(c,sha384_initial);return 1;}
int CC_SHA512_Update(CC_SHA512_CTX *c,const void*d,CC_LONG n){sha512_update_ctx(c,d,n);return 1;}
int CC_SHA384_Update(CC_SHA512_CTX *c,const void*d,CC_LONG n){sha512_update_ctx(c,d,n);return 1;}
int CC_SHA512_Final(unsigned char *md,CC_SHA512_CTX *c){sha512_final_ctx(md,c,64);return 1;}
int CC_SHA384_Final(unsigned char *md,CC_SHA512_CTX *c){sha512_final_ctx(md,c,48);return 1;}
unsigned char *CC_SHA512(const void*d,CC_LONG n,unsigned char*md){if(!md)return NULL;CC_SHA512_CTX c;CC_SHA512_Init(&c);CC_SHA512_Update(&c,d,n);CC_SHA512_Final(md,&c);return md;}
unsigned char *CC_SHA384(const void*d,CC_LONG n,unsigned char*md){if(!md)return NULL;CC_SHA512_CTX c;CC_SHA384_Init(&c);CC_SHA384_Update(&c,d,n);CC_SHA384_Final(md,&c);return md;}

/* Preserve the existing ravyn libcommonCrypto stub so replacing this dylib
 * does not regress libsystem_c's arc4_init (undefined _ccrng from libdyld).
 * Apple: real libcommonCrypto/corecrypto supplies ccrng(); ravyn keeps the
 * historical stub behavior (return 0) until corecrypto supplies a real RNG. */
int ccrng(void) { return 0; }

/* Y7: Apple corecrypto cc_cmp_safe() - constant-time byte comparison.
 * Returns 0 only when num > 0 and all num bytes compare equal; a zero length
 * is treated as unequal.  libSystem.B re-exports libcommonCrypto, so this
 * closes the _cc_cmp_safe umbrella gap without touching libSystem.B itself.
 * host probe: 0 for equal non-empty, 1 for a difference and for num == 0.
 * Apple: corecrypto cc_cmp_safe.c; SDK libSystem.B.tbd exports _cc_cmp_safe. */
int cc_cmp_safe(size_t num, const void *a, const void *b) {
    const volatile unsigned char *x = (const volatile unsigned char *)a;
    const volatile unsigned char *y = (const volatile unsigned char *)b;
    unsigned int diff = 0;
    size_t i;
    for (i = 0; i < num; i++) diff |= (unsigned int)(x[i] ^ y[i]);
    return (num == 0) || (diff != 0);
}
